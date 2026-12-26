/*
CRATES.C

Crates, barrels and what else can be knocked around. Halo has no such objects:
its scenery stands still. Scenery whose tag has an acceleration scale (Halo's
own have none, 0) is a rigid body here (rigid.h), with the shape of its
collision model: players push it, vehicles knock it out of their way, shots and
explosions throw it, and it falls. The scale is how easily: 1 for a common
crate, less for a heavy one.

An object's position is the game's state, so a saved game has the crates where
they were, and how fast they were going. The bodies are made again from it.

Local games only, as the ragdolls are: elsewhere they stand still.
*/

/* ---------- headers */

#include "cseries.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "items/item_definitions.h"
#include "items/items.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_bsp.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "../src/rigid.h"
#include "crates.h"
#include "echo_tuning.h"
#include "ragdoll.h"

#include <math.h>
#include <string.h>

int config_boolean(char const *name);
boolean network_game_is_active(void);
boolean network_game_is_splitscreen_local(void);

/* ---------- constants */

enum
{
	/* (damage.c) */
	_damage_category_melee = 6,

	MAXIMUM_CRATES = 128,
	MAXIMUM_PUSHERS = 32,
	MAXIMUM_FALLS = 8,
	LOOK_INTERVAL = 5
};

#define TICK (1.f / TICKS_PER_SECOND)
/* light, beside a body: what is in it is mostly air */
#define DENSITY 7000.f
#define FRICTION .6f
/* how much wider than what stops it a biped is to a crate: so far does it push
one in a tick */
#define PUSHER_MARGIN .035f
#define THROW_MOST 9.f

/* ---------- structures */

struct crate
{
	long object_index;
	long definition_index;
	unsigned body;
	short falls;
	/* the object in its first node */
	real_matrix4x3 local;
	/* where it was left */
	real_point3d placed;
	real_point3d inside;
	real size;
};

struct pusher
{
	long object_index;
	unsigned body;
	boolean seen;
	real height, radius;
};

/* ---------- globals */

static struct crate crates[MAXIMUM_CRATES];
static struct pusher pushers[MAXIMUM_PUSHERS];
static short crate_count;
static boolean yielding;

/* ---------- private code */

static void object_matrix(struct object_datum const *object, real_matrix4x3 *matrix)
{
	matrix4x3_from_point_and_vectors(matrix, &object->object.position, &object->object.forward, &object->object.up);
}

static struct crate *crate_get(long object_index)
{
	short index;

	for (index = 0; index < crate_count; index++)
	{
		if (crates[index].object_index == object_index)
			return &crates[index];
	}
	return NULL;
}

static void crate_free(short index)
{
	rigid_body_free(crates[index].body);
	crates[index] = crates[--crate_count];
}

static void crate_new(long object_index)
{
	struct object_datum *object = object_get(object_index);
	struct collision_model const *collision = rigid_object_collision(object->definition_index);
	struct collision_bsp const *bsp = collision ? rigid_node_bsp(collision, 0) : NULL;
	real_matrix4x3 const *nodes = object_get_node_matrices(object_index);
	real_matrix4x3 matrix, inverse;
	struct rigid_pose pose, still;
	struct crate *crate;
	real_vector3d velocity, spin;
	void *shape;

	if (crate_count == MAXIMUM_CRATES || !bsp || !nodes || !(shape = rigid_node_shape(bsp, FALSE)) ||
		!rigid_in_the_level(&object->object.bounding_sphere_center))
		return;
	crate = &crates[crate_count];
	memset(crate, 0, sizeof(*crate));
	object_matrix(object, &matrix);
	matrix4x3_inverse(&nodes[0], &inverse);
	matrix4x3_multiply(&inverse, &matrix, &crate->local);
	rigid_pose_from_matrix(&nodes[0], &pose);
	rigid_pose_from_matrix(global_identity4x3, &still);
	if (!(crate->body = rigid_body_new(_rigid_crate, &pose, 0)))
		return;
	rigid_body_add_hull(crate->body, shape, &still, DENSITY, FRICTION);
	rigid_body_damping(crate->body, .05f, .3f);
	rigid_body_bullet(crate->body);
	crate->object_index = object_index;
	crate->definition_index = object->definition_index;
	crate->inside = object->object.bounding_sphere_center;
	crate->placed = object->object.position;
	crate->size = rigid_body_mass(crate->body) / DENSITY;
	scale_vector3d(&object->object.translational_velocity, TICKS_PER_SECOND, &velocity);
	scale_vector3d(&object->object.angular_velocity, TICKS_PER_SECOND, &spin);
	rigid_body_set_velocity(crate->body, &velocity.i, &spin.i);
	crate_count++;
}

/* how fast a push of one unit a second makes it: small things fly, and a crate
of a meter goes as it is */
static real crate_lightness(struct crate const *crate)
{
	real scale = object_definition_get(crate->definition_index)->object.acceleration_scale;

	return scale * PIN((real)sqrt(.06f / MAX(crate->size, .0001f)), .2f, 2.5f) * echo_tuning(_echo_tune_crate_push);
}

static void crate_push(struct crate *crate, real_vector3d const *direction, real speed, real_point3d const *point)
{
	struct rigid_pose pose;
	real_vector3d impulse, velocity, spin;
	struct object_datum *object = object_get(crate->object_index);
	real most;

	rigid_body_velocity(crate->body, &velocity.i, &spin.i);
	most = THROW_MOST - dot_product3d(&velocity, direction);
	speed = MIN(speed, MAX(most, 0.f));
	if (speed <= 0.f)
		return;
	scale_vector3d(direction, speed * rigid_body_mass(crate->body), &impulse);
	rigid_body_pose(crate->body, &pose);
	/* (an explosion has no point on it) */
	if (!point || distance_squared3d(point, &object->object.bounding_sphere_center) >
		object->object.bounding_sphere_radius * object->object.bounding_sphere_radius * 1.2f)
		point = &object->object.bounding_sphere_center;
	rigid_body_push(crate->body, &impulse.i, &point->x);
}

static boolean crates_allowed(void)
{
	return config_boolean("game.crates") && rigid_world_there() &&
		(!network_game_is_active() || network_game_is_splitscreen_local());
}

/* what stands on it or beside it falls if it goes */
static void crate_wake_items(struct crate const *crate)
{
	struct object_datum *object = object_get(crate->object_index);
	struct object_iterator iterator;
	struct object_datum *item;

	object_iterator_new(&iterator, FLAG(_object_type_weapon) | FLAG(_object_type_equipment) | FLAG(_object_type_garbage), 0);
	while ((item = object_iterator_next(&iterator)) != NULL)
	{
		real reach = object->object.bounding_sphere_radius + item->object.bounding_sphere_radius;

		if (item->object.parent_object_index == NONE && TEST_FLAG(item->object.flags, _object_at_rest_bit) &&
			distance_squared3d(&object->object.bounding_sphere_center, &item->object.bounding_sphere_center) < reach * reach)
			SET_FLAG(item->object.flags, _object_at_rest_bit, FALSE);
	}
}

/* ---------- pushers: what walks */

static void pushers_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short index;

	for (index = 0; index < MAXIMUM_PUSHERS; index++)
		pushers[index].seen = FALSE;
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct pusher *pusher = NULL;
		struct rigid_pose pose, now;
		real_point3d base, bottom, top;
		real height, radius, moved;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.parent_object_index != NONE ||
			TEST_FLAG(object->object.flags, _object_no_collisions_bit) ||
			!crates_near(&object->object.bounding_sphere_center, object->object.bounding_sphere_radius + .3f))
			continue;
		biped_get_physics_pill(iterator.index, &base, &height, &radius);
		for (index = 0; index < MAXIMUM_PUSHERS; index++)
		{
			if (pushers[index].body && pushers[index].object_index == iterator.index)
			{
				pusher = &pushers[index];
				break;
			}
			if (!pushers[index].body && !pusher)
				pusher = &pushers[index];
		}
		if (!pusher)
			break;
		rigid_pose_from_matrix(global_identity4x3, &pose);
		memcpy(pose.position, &base, sizeof(pose.position));
		if (pusher->body && (fabs(pusher->height - height) > .01f || fabs(pusher->radius - radius) > .01f))
		{
			rigid_body_free(pusher->body);
			pusher->body = 0;
		}
		if (!pusher->body)
		{
			real reach = radius + PUSHER_MARGIN;

			/* (not what it stands on) */
			set_real_point3d(&bottom, 0.f, 0.f, reach + .06f);
			set_real_point3d(&top, 0.f, 0.f, MAX(height + radius * 2.f - reach, reach + .07f));
			if (!(pusher->body = rigid_body_new(_rigid_kinematic, &pose, 0)))
				break;
			rigid_body_add_capsule(pusher->body, &bottom.x, &top.x, reach, .2f);
			pusher->object_index = iterator.index;
			pusher->height = height;
			pusher->radius = radius;
		}
		pusher->seen = TRUE;
		rigid_body_pose(pusher->body, &now);
		moved = (real)(fabs(now.position[0] - pose.position[0]) + fabs(now.position[1] - pose.position[1]) +
			fabs(now.position[2] - pose.position[2]));
		if (moved > 1.5f)
			rigid_body_place(pusher->body, &pose);
		else
			rigid_body_move(pusher->body, &pose, TICK);
	}
	for (index = 0; index < MAXIMUM_PUSHERS; index++)
	{
		if (pushers[index].body && !pushers[index].seen)
		{
			rigid_body_free(pushers[index].body);
			pushers[index].body = 0;
		}
	}
}

/* what a biped or a vehicle comes to is awake */
static void crates_wake(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short index;

	object_iterator_new(&iterator, FLAG(_object_type_biped) | FLAG(_object_type_vehicle), 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		if (magnitude_squared3d(&object->object.translational_velocity) < .003f * .003f &&
			!(object->object.type == _object_type_biped &&
			magnitude_squared3d(&((struct unit_datum *)object)->unit.throttle) > .01f))
			continue;
		for (index = 0; index < crate_count; index++)
		{
			struct object_datum *crate = object_get(crates[index].object_index);
			real reach = object->object.bounding_sphere_radius + crate->object.bounding_sphere_radius + .15f;

			if (!rigid_body_awake(crates[index].body) &&
				distance_squared3d(&object->object.bounding_sphere_center, &crate->object.bounding_sphere_center) < reach * reach)
				rigid_body_wake(crates[index].body);
		}
	}
}

/* ---------- public code */

boolean crate_is(long object_index)
{
	struct object_datum *object = object_get(object_index);

	return object->object.type == _object_type_scenery &&
		object_definition_get(object->definition_index)->object.acceleration_scale > 0.f &&
		object_definition_get(object->definition_index)->object.collision_model.index != NONE;
}

boolean crates_near(real_point3d const *center, real radius)
{
	short index;

	for (index = 0; index < crate_count; index++)
	{
		struct object_datum *object = object_try_and_get(crates[index].object_index);

		if (object)
		{
			/* (as far as either goes until the next look) */
			real reach = radius + object->object.bounding_sphere_radius + 1.5f;

			if (distance_squared3d(center, &object->object.bounding_sphere_center) < reach * reach)
				return TRUE;
		}
	}
	return FALSE;
}

boolean crates_update(void)
{
	short index;

	if (!crates_allowed())
	{
		crates_forget();
		return FALSE;
	}
	for (index = crate_count - 1; index >= 0; index--)
	{
		struct object_datum *object = object_try_and_get(crates[index].object_index);

		/* (one that a script or a saved game has moved is made again there) */
		if (!object || object->definition_index != crates[index].definition_index ||
			distance_squared3d(&object->object.position, &crates[index].placed) > .0001f)
			crate_free(index);
	}
	if (game_time_get() % LOOK_INTERVAL == 0)
	{
		struct object_iterator iterator;

		object_iterator_new(&iterator, FLAG(_object_type_scenery), 0);
		while (object_iterator_next(&iterator) != NULL)
		{
			if (crate_is(iterator.index) && !crate_get(iterator.index))
				crate_new(iterator.index);
		}
	}
	if (!crate_count)
		return FALSE;
	crates_wake();
	pushers_update();
	return TRUE;
}

void crates_moved(void)
{
	short index;

	for (index = 0; index < crate_count; index++)
	{
		struct crate *crate = &crates[index];
		struct object_datum *object = object_get(crate->object_index);
		struct rigid_pose pose;
		real_matrix4x3 node, matrix;
		real_vector3d velocity, spin;

		if (!rigid_body_awake(crate->body))
		{
			object->object.translational_velocity = *global_zero_vector3d;
			object->object.angular_velocity = *global_zero_vector3d;
			continue;
		}
		rigid_body_pose(crate->body, &pose);
		rigid_matrix_from_pose(&pose, &node);
		matrix4x3_multiply(&node, &crate->local, &matrix);
		if (distance_squared3d(&matrix.position, &object->object.position) > .000001f ||
			dot_product3d(&matrix.forward, &object->object.forward) < .999999f ||
			dot_product3d(&matrix.up, &object->object.up) < .999999f)
		{
			object_set_position(crate->object_index, &matrix.position, &matrix.forward, &matrix.up);
			crate->placed = object->object.position;
			crate_wake_items(crate);
		}
		rigid_body_velocity(crate->body, &velocity.i, &spin.i);
		scale_vector3d(&velocity, TICK, &object->object.translational_velocity);
		scale_vector3d(&spin, TICK, &object->object.angular_velocity);
		if (rigid_in_the_level(&object->object.bounding_sphere_center))
			crate->inside = object->object.bounding_sphere_center;
		else if (crate->falls++ < MAXIMUM_FALLS)
		{
			/* out of the level: back to where it last was in it */
			real_vector3d back;

			vector_from_points3d(&object->object.bounding_sphere_center, &crate->inside, &back);
			back.k += .03f;
			point_from_line3d((real_point3d const *)pose.position, &back, 1.f, (real_point3d *)pose.position);
			rigid_body_place(crate->body, &pose);
			rigid_body_set_velocity(crate->body, &global_zero_vector3d->i, &global_zero_vector3d->i);
		}
	}
}

void crate_hit(long object_index, struct damage_data const *damage, real amount)
{
	struct crate *crate = crate_get(object_index);
	struct damage_effect_definition const *effect = damage_effect_definition_get(damage->definition_index);
	real_vector3d direction = damage->direction;
	real speed;

	if (!crate || TEST_FLAG(damage->flags, _damage_area_of_effect_bit) || normalize3d(&direction) == 0.f)
		return;
	amount = MAX(amount, effect->damage.damage_upper_bound * damage->scale);
	speed = effect->damage.category == _damage_category_melee ? 2.5f : PIN(amount * .018f, .05f, 2.f);
	crate_push(crate, &direction, speed * crate_lightness(crate), &damage->epicenter);
}

void crate_accelerate(long object_index, real_vector3d const *acceleration, real_point3d const *point)
{
	struct crate *crate = crate_get(object_index);
	real_vector3d direction = *acceleration;
	real speed;

	if (!crate || (speed = normalize3d(&direction)) == 0.f)
		return;
	/* (the tag's own scale is in it already) */
	crate_push(crate, &direction, speed * TICKS_PER_SECOND * crate_lightness(crate) /
		object_definition_get(crate->definition_index)->object.acceleration_scale, point);
}

void crates_yield(boolean yield)
{
	yielding = yield;
}

boolean crate_yields(long object_index)
{
	return yielding && crate_get(object_index) != NULL;
}

void crates_forget(void)
{
	short index;

	while (crate_count)
		crate_free(0);
	for (index = 0; index < MAXIMUM_PUSHERS; index++)
	{
		if (pushers[index].body)
			rigid_body_free(pushers[index].body);
		memset(&pushers[index], 0, sizeof(pushers[index]));
	}
	yielding = FALSE;
}
