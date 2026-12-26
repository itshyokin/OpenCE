/*
RAGDOLL.C

A biped that dies falls as a body does. Its parts are the shapes that its
collision model has for its nodes, joined where the nodes are, so that every
biped of a map that is built as Halo's are (a pelvis, a chest, a head, and
limbs) falls, and none needs a tag of its own. The bodies' poses are the
biped's node matrices from then on, which is what draws it and what shots at
it are tested against.

The physics is not part of the game's state. When a saved game comes back, the
bodies that had come to rest stay as they lie, and the others fall again from
where they are.

Local games only (campaign, split screen), as the sprint is: in a network game
a body lies where its host says.
*/

/* ---------- headers */

#include "cseries.h"
#include "game/game.h"
#include "math/real_math.h"
#include "models/model_definitions.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_bsp.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "physics/physics.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "../src/rigid.h"
#include "crates.h"
#include "echo_tuning.h"
#include "flood.h"
#include "ragdoll.h"

#include <math.h>
#include <string.h>

int config_boolean(char const *name);
void platform_log(char const *format, ...);
boolean network_game_is_active(void);
boolean network_game_is_splitscreen_local(void);

/* ---------- constants */

enum
{
	_part_pelvis = 0,
	_part_chest,
	_part_head,
	_part_thigh,
	_part_calf,
	_part_horselink,
	_part_foot,
	_part_upperarm,
	_part_forearm,
	NUMBER_OF_PARTS,

	MAXIMUM_RAGDOLLS = 24,
	MAXIMUM_BODIES = 18,
	MAXIMUM_RAGDOLL_NODES = 64,
	MAXIMUM_HITS = 16,
	MAXIMUM_OBSTACLES = 96,
	MAXIMUM_OBSTACLE_NODES = 12,
	MAXIMUM_HULLS = 512,
	MINIMUM_BODIES = 5,
	MAXIMUM_FALLS = 8,
	/* a hit is one that killed for as many ticks */
	HIT_TICKS = 3,
	OBSTACLE_INTERVAL = 5,
	/* asleep this long, its bodies are given back */
	ASLEEP_TICKS = 90,

	_surface_invisible_bit = 1,
	_surface_breakable_bit = 3
};

#define TICK (1.f / TICKS_PER_SECOND)
/* a kilogram's room, for a man of a hundred */
#define DENSITY 40000.f
#define FRICTION .75f
/* units a second */
#define THROW_MOST 5.5f
#define DEGREES(x) ((x) * (_pi / 180.f))

/* ---------- structures */

struct hull
{
	void const *bsp;
	/* a hull for what moves, a mesh for what stands */
	void *shape;
	boolean mesh;
};

struct ragdoll
{
	long object_index;
	long definition_index;
	short body_count;
	short node_count;
	short asleep_ticks;
	/* where it last was in the level, and how often it was out of it */
	short falls;
	real_point3d inside;
	/* how much bigger it is drawn (flood.c) */
	real swell;
	unsigned bodies[MAXIMUM_BODIES];
	short body_nodes[MAXIMUM_BODIES];
	/* each node's body, and the node in it */
	short node_bodies[MAXIMUM_RAGDOLL_NODES];
	real_matrix4x3 node_locals[MAXIMUM_RAGDOLL_NODES];
};

struct hit
{
	long object_index;
	long time;
	real_point3d point;
	real_vector3d direction;
	real speed;
};

struct obstacle
{
	long object_index;
	long definition_index;
	boolean seen, moves;
	short count;
	unsigned bodies[MAXIMUM_OBSTACLE_NODES];
	short nodes[MAXIMUM_OBSTACLE_NODES];
	real_matrix4x3 matrix;
};

/* ---------- globals */

static struct ragdoll ragdolls[MAXIMUM_RAGDOLLS];
static struct hit hits[MAXIMUM_HITS];
static struct obstacle obstacles[MAXIMUM_OBSTACLES];
static struct hull hulls[MAXIMUM_HULLS];
static short next_hit;
static long hull_count;
static int group_count;
static struct collision_bsp const *level_bsp;
static void *level_mesh;
static unsigned level_body;

/* ---------- poses */

void rigid_pose_from_matrix(real_matrix4x3 const *matrix, struct rigid_pose *pose)
{
	memcpy(pose->position, &matrix->position, sizeof(pose->position));
	memcpy(pose->forward, &matrix->forward, sizeof(pose->forward));
	memcpy(pose->left, &matrix->left, sizeof(pose->left));
	memcpy(pose->up, &matrix->up, sizeof(pose->up));
}

void rigid_matrix_from_pose(struct rigid_pose const *pose, real_matrix4x3 *matrix)
{
	matrix->scale = 1.f;
	memcpy(&matrix->position, pose->position, sizeof(pose->position));
	memcpy(&matrix->forward, pose->forward, sizeof(pose->forward));
	memcpy(&matrix->left, pose->left, sizeof(pose->left));
	memcpy(&matrix->up, pose->up, sizeof(pose->up));
}

/* b as a has it */
static void matrix_relative(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *out)
{
	real_matrix4x3 inverse;

	matrix4x3_inverse(a, &inverse);
	matrix4x3_multiply(&inverse, b, out);
}

/* ---------- shapes */

/* the shape of a collision model's node, kept until the map goes */
void *rigid_node_shape(struct collision_bsp const *bsp, boolean mesh)
{
	long index;
	struct hull *hull;

	for (index = 0; index < hull_count; index++)
	{
		if (hulls[index].bsp == bsp && hulls[index].mesh == mesh)
			return hulls[index].shape;
	}
	if (hull_count == MAXIMUM_HULLS || bsp->vertices.count < 4)
		return NULL;
	hull = &hulls[hull_count++];
	hull->bsp = bsp;
	hull->mesh = mesh;
	hull->shape = NULL;
	if (!mesh)
	{
		real_point3d *points = malloc(bsp->vertices.count * sizeof(*points));

		if (points)
		{
			for (index = 0; index < bsp->vertices.count; index++)
				points[index] = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, index, struct collision_vertex)->point;
			hull->shape = rigid_hull_new((float const *)points, (int)index);
			free(points);
		}
	}
	else
	{
		/* (every surface has up to 8 points, so up to 6 triangles) */
		long room = bsp->surfaces.count, points_used = 0, triangles_used = 0;
		real_point3d *points = malloc(room * 8 * sizeof(*points));
		int *triangles = malloc(room * 6 * 3 * sizeof(*triangles));

		for (index = 0; points && triangles && index < room; index++)
		{
			struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, index, struct collision_surface);
			real_point3d polygon[16];
			real_vector3d a, b, normal, across;
			real_plane3d plane;
			short count, corner;
			boolean turned;

			if (surface->flags & (FLAG(_surface_invisible_bit) | FLAG(_surface_breakable_bit)))
				continue;
			count = collision_surface_polygon(bsp, index, polygon);
			if (count < 3 || count > 8)
				continue;
			plane = *TAG_BLOCK_GET_ELEMENT(&bsp->bsp3d.planes, surface->plane_designator & LONG_MAX, real_plane3d);
			normal = plane.n;
			if (surface->plane_designator < 0)
				negate_vector3d(&normal, &normal);
			set_real_vector3d(&across, 0.f, 0.f, 0.f);
			for (corner = 1; corner + 1 < count; corner++)
			{
				real_vector3d part;

				vector_from_points3d(&polygon[0], &polygon[corner], &a);
				vector_from_points3d(&polygon[0], &polygon[corner + 1], &b);
				cross_product3d(&a, &b, &part);
				add_vectors3d(&across, &part, &across);
			}
			turned = dot_product3d(&across, &normal) < 0.f;
			memcpy(&points[points_used], polygon, count * sizeof(*polygon));
			for (corner = 1; corner + 1 < count; corner++)
			{
				triangles[triangles_used * 3] = (int)points_used;
				triangles[triangles_used * 3 + 1] = (int)points_used + corner + (turned ? 1 : 0);
				triangles[triangles_used * 3 + 2] = (int)points_used + corner + (turned ? 0 : 1);
				triangles_used++;
			}
			points_used += count;
		}
		if (points && triangles)
			hull->shape = rigid_mesh_new((float const *)points, (int)points_used, triangles, (int)triangles_used);
		if (points)
			free(points);
		if (triangles)
			free(triangles);
	}
	return hull->shape;
}

/* the first shape that a node has (the others are other permutations') */
struct collision_bsp const *rigid_node_bsp(struct collision_model const *collision, short node_index)
{
	struct collision_node const *node;

	if (node_index >= collision->nodes.count)
		return NULL;
	node = TAG_BLOCK_GET_ELEMENT(&collision->nodes, node_index, struct collision_node);
	return node->bsps.count > 0 ? TAG_BLOCK_GET_ELEMENT(&node->bsps, 0, struct collision_bsp) : NULL;
}

struct collision_model const *rigid_object_collision(long definition_index)
{
	struct object_definition const *definition = object_definition_get(definition_index);

	return definition->object.collision_model.index == NONE ? NULL :
		collision_model_definition_get(definition->object.collision_model.index);
}

/* ---------- the level, and what stands or moves in it */

static void level_update(void)
{
	struct collision_bsp const *bsp = global_structure_bsp_index_get() == NONE ? NULL : global_collision_bsp;

	if (bsp == level_bsp)
		return;
	rigid_body_free(level_body);
	level_body = 0;
	level_bsp = bsp;
	if (bsp)
	{
		struct rigid_pose pose;
		void *mesh = rigid_node_shape(bsp, TRUE);

		rigid_pose_from_matrix(global_identity4x3, &pose);
		level_body = rigid_body_new(_rigid_static, &pose, 0);
		rigid_body_add_mesh(level_body, mesh);
		platform_log("physics: the level has %d surfaces%s", (int)bsp->surfaces.count, mesh ? "" : ", and no shape");
	}
}

static void obstacle_free(struct obstacle *obstacle)
{
	short index;

	for (index = 0; index < obstacle->count; index++)
		rigid_body_free(obstacle->bodies[index]);
	memset(obstacle, 0, sizeof(*obstacle));
	obstacle->object_index = NONE;
}

static void obstacle_new(long object_index)
{
	struct object_datum *object = object_get(object_index);
	struct collision_model const *collision = rigid_object_collision(object->definition_index);
	real_matrix4x3 const *matrices = object_header_block_get(object_index, &object->object.node_matrices);
	short node_count = (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3)), node, index;
	struct obstacle *obstacle = NULL;

	for (index = 0; index < MAXIMUM_OBSTACLES && !obstacle; index++)
	{
		if (obstacles[index].object_index == NONE)
			obstacle = &obstacles[index];
	}
	if (!obstacle || !collision || !matrices)
		return;
	obstacle->object_index = object_index;
	obstacle->definition_index = object->definition_index;
	obstacle->moves = object->object.type == _object_type_vehicle;
	obstacle->seen = TRUE;
	obstacle->count = 0;
	obstacle->matrix = matrices[0];
	for (node = 0; node < MIN(node_count, collision->nodes.count) && obstacle->count < MAXIMUM_OBSTACLE_NODES; node++)
	{
		struct collision_bsp const *bsp = rigid_node_bsp(collision, node);
		void *shape = bsp ? rigid_node_shape(bsp, !obstacle->moves) : NULL;
		struct rigid_pose pose, local;
		unsigned body;

		if (!shape)
			continue;
		rigid_pose_from_matrix(&matrices[node], &pose);
		body = rigid_body_new(obstacle->moves ? _rigid_kinematic : _rigid_static, &pose, 0);
		if (obstacle->moves)
		{
			rigid_pose_from_matrix(global_identity4x3, &local);
			rigid_body_add_hull(body, shape, &local, DENSITY, FRICTION);
		}
		else
			rigid_body_add_mesh(body, shape);
		obstacle->bodies[obstacle->count] = body;
		obstacle->nodes[obstacle->count++] = node;
	}
}

static boolean near_a_ragdoll(real_point3d const *center, real radius)
{
	short index;

	for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
	{
		struct object_datum *object;

		if (ragdolls[index].object_index == NONE || ragdolls[index].asleep_ticks > 0 && ragdolls[index].asleep_ticks % 15)
			continue;
		object = object_get(ragdolls[index].object_index);
		if (distance_squared3d(center, &object->object.bounding_sphere_center) < (radius + 2.5f) * (radius + 2.5f))
			return TRUE;
	}
	return FALSE;
}

static void obstacles_update(boolean look)
{
	short index, body;

	if (look)
	{
		struct object_iterator iterator;
		struct object_datum *object;

		for (index = 0; index < MAXIMUM_OBSTACLES; index++)
			obstacles[index].seen = FALSE;
		object_iterator_new(&iterator, FLAG(_object_type_vehicle) | FLAG(_object_type_scenery) |
			FLAG(_object_type_machine) | FLAG(_object_type_control) | FLAG(_object_type_light_fixture), 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			if (object_definition_get(object->definition_index)->object.collision_model.index == NONE || crate_is(iterator.index))
				continue;
			/* (a vehicle drives through the dead) */
			if (!crates_near(&object->object.bounding_sphere_center, object->object.bounding_sphere_radius) &&
				(object->object.type == _object_type_vehicle ||
				!near_a_ragdoll(&object->object.bounding_sphere_center, object->object.bounding_sphere_radius)))
				continue;
			for (index = 0; index < MAXIMUM_OBSTACLES && obstacles[index].object_index != iterator.index; index++)
			{
			}
			if (index < MAXIMUM_OBSTACLES)
				obstacles[index].seen = TRUE;
			else
				obstacle_new(iterator.index);
		}
	}
	for (index = 0; index < MAXIMUM_OBSTACLES; index++)
	{
		struct obstacle *obstacle = &obstacles[index];
		struct object_datum *object;
		real_matrix4x3 const *matrices;

		if (obstacle->object_index == NONE)
			continue;
		object = object_try_and_get(obstacle->object_index);
		if (!object || object->definition_index != obstacle->definition_index || !obstacle->seen)
		{
			obstacle_free(obstacle);
			continue;
		}
		matrices = object_header_block_get(obstacle->object_index, &object->object.node_matrices);
		if (!obstacle->moves && obstacle->count <= 1 && !memcmp(&matrices[0], &obstacle->matrix, sizeof(*matrices)))
			continue;
		obstacle->matrix = matrices[0];
		for (body = 0; body < obstacle->count; body++)
		{
			struct rigid_pose pose, now;

			rigid_pose_from_matrix(&matrices[obstacle->nodes[body]], &pose);
			rigid_body_pose(obstacle->bodies[body], &now);
			if (obstacle->moves)
			{
				if (fabs(now.position[0] - pose.position[0]) + fabs(now.position[1] - pose.position[1]) +
					fabs(now.position[2] - pose.position[2]) > 3.f)
					rigid_body_place(obstacle->bodies[body], &pose);
				else
					rigid_body_move(obstacle->bodies[body], &pose, TICK);
			}
			else if (fabs(now.position[0] - pose.position[0]) + fabs(now.position[1] - pose.position[1]) +
				fabs(now.position[2] - pose.position[2]) + fabs(now.forward[0] - pose.forward[0]) +
				fabs(now.forward[1] - pose.forward[1]) + fabs(now.up[2] - pose.up[2]) > .0005f)
				rigid_body_place(obstacle->bodies[body], &pose);
		}
	}
}

boolean rigid_in_the_level(real_point3d const *point)
{
	struct location location;

	scenario_location_from_point(&location, point);
	return location.leaf_index != NONE;
}

/* ---------- making one */

/* what a node is, by its name: "bip01 l thigh", or "b_l_thigh" */
static short node_part(char const *name)
{
	static struct { char const *name; short part; } const names[] =
	{
		{ "pelvis", _part_pelvis }, { "spine1", _part_chest }, { "head", _part_head }, { "thigh", _part_thigh },
		{ "calf", _part_calf }, { "horselink", _part_horselink }, { "foot", _part_foot },
		{ "upperarm", _part_upperarm }, { "forearm", _part_forearm }
	};
	size_t length = strlen(name), index;

	/* (Halo 4's spine has one more) */
	if (!strcmp(name, "b_spine3"))
		return _part_chest;
	if (!strcmp(name, "b_spine1"))
		return NONE;
	for (index = 0; index < NUMBEROF(names); index++)
	{
		size_t size = strlen(names[index].name);

		if (length > size && !strcmp(name + length - size, names[index].name) &&
			(name[length - size - 1] == ' ' || name[length - size - 1] == '_'))
			return names[index].part;
	}
	return NONE;
}

/* the model's own pose */
static void rest_matrices(struct model const *model, short count, real_matrix4x3 *matrices)
{
	short index;

	for (index = 0; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);

		matrix4x3_inverse(&node->runtime_default_inverse_matrix, &matrices[index]);
	}
}

/* which way a turn around the node's up takes the bone: 1 to the front */
static real bends_forward(real_matrix4x3 const *rest)
{
	real_vector3d turned;

	cross_product3d(&rest->up, &rest->forward, &turned);
	return turned.i >= 0.f ? 1.f : -1.f;
}

static void ragdoll_join(struct ragdoll *ragdoll, short parent_body, short body, short part,
	real_matrix4x3 const *rest, real_matrix4x3 const *nodes)
{
	short node = ragdoll->body_nodes[body], parent = ragdoll->body_nodes[parent_body];
	real_matrix4x3 at_rest, now, tilt, frame;
	struct rigid_pose local0, local1;
	real front = bends_forward(&rest[node]);
	real friction = rigid_body_mass(ragdoll->bodies[body]) * echo_tuning(_echo_tune_ragdoll_stiffness);
	real tilted = 0.f, cone = DEGREES(25.f), twist = DEGREES(15.f);

	matrix_relative(&rest[parent], &rest[node], &at_rest);
	matrix_relative(&nodes[parent], &nodes[node], &now);
	at_rest.position = now.position;
	at_rest.scale = 1.f;
	rigid_pose_from_matrix(global_identity4x3, &local1);
	if (part == _part_calf || part == _part_forearm || part == _part_horselink)
	{
		/* how far it is bent as it stands: a knee or an elbow does not bend
		the other way */
		real bent = arccosine(PIN(at_rest.forward.i, -1.f, 1.f)), least, most;
		real way = part == _part_forearm ? front : -front;

		least = part == _part_horselink ? DEGREES(-35.f) : -MAX(bent - DEGREES(4.f), 0.f);
		most = part == _part_horselink ? DEGREES(35.f) : MAX(DEGREES(120.f) - bent, DEGREES(20.f));
		rigid_pose_from_matrix(&at_rest, &local0);
		rigid_joint_hinge(ragdoll->bodies[parent_body], ragdoll->bodies[body], &local0, &local1,
			way > 0.f ? least : -most, way > 0.f ? most : -least, friction);
		return;
	}
	switch (part)
	{
	case _part_thigh: tilted = 28.f; cone = DEGREES(48.f); twist = DEGREES(18.f); break;
	case _part_upperarm: tilted = 25.f; cone = DEGREES(68.f); twist = DEGREES(35.f); break;
	case _part_chest: tilted = 8.f; cone = DEGREES(24.f); twist = DEGREES(18.f); break;
	case _part_head: tilted = 0.f; cone = DEGREES(38.f); twist = DEGREES(35.f); break;
	case _part_foot: tilted = 0.f; cone = DEGREES(24.f); twist = DEGREES(10.f); break;
	}
	/* the middle of its cone is to the front of how it hangs */
	tilted = DEGREES(tilted) * front;
	tilt = *global_identity4x3;
	set_real_vector3d(&tilt.forward, cosine(tilted), sine(tilted), 0.f);
	set_real_vector3d(&tilt.left, -sine(tilted), cosine(tilted), 0.f);
	matrix4x3_multiply(&at_rest, &tilt, &frame);
	rigid_pose_from_matrix(&frame, &local0);
	rigid_joint_ball(ragdoll->bodies[parent_body], ragdoll->bodies[body], &local0, &local1, cone, twist, friction);
}

static struct ragdoll *ragdoll_get(long object_index)
{
	short index;

	for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
	{
		if (ragdolls[index].object_index == object_index)
			return &ragdolls[index];
	}
	return NULL;
}

/* its bodies are given back; the biped stays as it lies */
static void ragdoll_free(struct ragdoll *ragdoll)
{
	short index;

	for (index = 0; index < ragdoll->body_count; index++)
		rigid_body_free(ragdoll->bodies[index]);
	memset(ragdoll, 0, sizeof(*ragdoll));
	ragdoll->object_index = NONE;
}

static struct ragdoll *ragdoll_slot(void)
{
	struct ragdoll *best = NULL;
	short index;

	for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
	{
		if (ragdolls[index].object_index == NONE)
			return &ragdolls[index];
		if (ragdolls[index].asleep_ticks > 0 && (!best || ragdolls[index].asleep_ticks > best->asleep_ticks))
			best = &ragdolls[index];
	}
	if (best)
		ragdoll_free(best);
	return best;
}

/* all of it gets as much speed, and goes head over heels, each part a little
in its own way */
static void ragdoll_throw(struct ragdoll *ragdoll, real_vector3d const *push)
{
	real_vector3d spin, linear, angular, arm, turned, most;
	struct rigid_pose center, pose;
	real speed = magnitude3d(push);
	short index;

	set_real_vector3d(&spin, -push->j, push->i, 0.f);
	if (normalize3d(&spin) == 0.f)
		set_real_vector3d(&spin, 0.f, 1.f, 0.f);
	scale_vector3d(&spin, MIN(speed * .9f, 7.f), &spin);
	rigid_body_pose(ragdoll->bodies[0], &center);
	/* however many grenades it is, it flies only so fast */
	rigid_body_velocity(ragdoll->bodies[0], &linear.i, &angular.i);
	add_vectors3d(&linear, push, &linear);
	if (magnitude3d(&linear) > THROW_MOST)
		scale_vector3d(push, THROW_MOST / magnitude3d(&linear), &most);
	else
		most = *push;
	for (index = 0; index < ragdoll->body_count; index++)
	{
		rigid_body_pose(ragdoll->bodies[index], &pose);
		vector_from_points3d((real_point3d const *)center.position, (real_point3d const *)pose.position, &arm);
		cross_product3d(&spin, &arm, &turned);
		rigid_body_velocity(ragdoll->bodies[index], &linear.i, &angular.i);
		add_vectors3d(&linear, &most, &linear);
		add_vectors3d(&linear, &turned, &linear);
		add_vectors3d(&angular, &spin, &angular);
		/* (not the game's random numbers, which its own state follows) */
		angular.i += MIN(speed, 6.f) * .5f * (real)sin(index * 2.4 + game_time_get());
		angular.k += MIN(speed, 6.f) * .5f * (real)cos(index * 1.7 + game_time_get());
		rigid_body_set_velocity(ragdoll->bodies[index], &linear.i, &angular.i);
		rigid_body_wake(ragdoll->bodies[index]);
	}
}

static struct ragdoll *ragdoll_new(long biped_index)
{
	struct biped_datum *biped = biped_get(biped_index);
	struct biped_definition *definition = biped_definition_get(biped->definition_index);
	struct collision_model const *collision = rigid_object_collision(biped->definition_index);
	real_matrix4x3 *nodes = object_header_block_get(biped_index, &biped->object.node_matrices);
	real_matrix4x3 rest[MAXIMUM_RAGDOLL_NODES];
	short parts[MAXIMUM_RAGDOLL_NODES], bodies[MAXIMUM_RAGDOLL_NODES];
	struct model const *model;
	struct ragdoll *ragdoll;
	short count, index, body_count = 0;
	real_vector3d velocity;
	int group;

	if (!collision || definition->object.model.index == NONE || !nodes ||
		TEST_FLAG(definition->unit.flags, _unit_is_destroyed_after_dying_bit))
		return NULL;
	/* (one that is in the ground would fall out of the level) */
	if (!rigid_in_the_level(&nodes[0].position))
		return NULL;
	model = model_definition_get(definition->object.model.index);
	count = (short)model->nodes.count;
	if (count > MAXIMUM_RAGDOLL_NODES || count != collision->nodes.count ||
		biped->object.node_matrices.size != count * (short)sizeof(real_matrix4x3))
		return NULL;
	for (index = 0; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);

		parts[index] = node_part(node->name);
		/* (a part with no shape goes with the one before it, but the first) */
		if (parts[index] != NONE && parts[index] != _part_pelvis && !rigid_node_bsp(collision, index))
			parts[index] = NONE;
		if (index == 0 && parts[index] != _part_pelvis || index && (node->parent_node_index < 0 || node->parent_node_index >= index))
			return NULL;
		if (parts[index] != NONE)
			body_count++;
	}
	if (body_count < MINIMUM_BODIES || body_count > MAXIMUM_BODIES || !(ragdoll = ragdoll_slot()))
		return NULL;

	rest_matrices(model, count, rest);
	memset(ragdoll, 0, sizeof(*ragdoll));
	ragdoll->object_index = biped_index;
	ragdoll->definition_index = biped->definition_index;
	ragdoll->node_count = count;
	ragdoll->inside = nodes[0].position;
	ragdoll->swell = 1.f;
	group = ++group_count;
	for (index = 0; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);
		struct collision_bsp const *bsp = rigid_node_bsp(collision, index);
		struct rigid_pose local;

		if (parts[index] == NONE)
			bodies[index] = bodies[node->parent_node_index];
		else
		{
			struct rigid_pose pose;

			bodies[index] = ragdoll->body_count++;
			ragdoll->body_nodes[bodies[index]] = index;
			rigid_pose_from_matrix(&nodes[index], &pose);
			ragdoll->bodies[bodies[index]] = rigid_body_new(_rigid_dynamic, &pose, group);
			rigid_body_damping(ragdoll->bodies[bodies[index]], .05f, .6f);
		}
		ragdoll->node_bodies[index] = bodies[index];
		matrix_relative(&nodes[ragdoll->body_nodes[bodies[index]]], &nodes[index], &ragdoll->node_locals[index]);
		rigid_pose_from_matrix(&ragdoll->node_locals[index], &local);
		if (bsp)
			rigid_body_add_hull(ragdoll->bodies[bodies[index]], rigid_node_shape(bsp, FALSE), &local, DENSITY, FRICTION);
		else if (index == 0)
			rigid_body_add_sphere(ragdoll->bodies[0], local.position, .06f, DENSITY, FRICTION);
	}
	for (index = 1; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);

		if (parts[index] != NONE)
			ragdoll_join(ragdoll, bodies[node->parent_node_index], bodies[index], parts[index], rest, nodes);
	}
	scale_vector3d(&biped->object.translational_velocity, TICKS_PER_SECOND, &velocity);
	if (magnitude3d(&velocity) > 30.f)
	{
		normalize3d(&velocity);
		scale_vector3d(&velocity, 30.f, &velocity);
	}
	ragdoll_throw(ragdoll, &velocity);
	SET_FLAG(biped->object.flags, _object_do_not_recompute_node_matrices_bit, TRUE);
	SET_FLAG(biped->object.flags, _object_at_rest_bit, FALSE);
	SET_FLAG(biped->unit.animation.flags, _unit_animation_ignore_translation_bit, TRUE);
	return ragdoll;
}

/* out of the level: all of it goes to where it last was in it, and stops */
static void ragdoll_put_back(struct ragdoll *ragdoll, struct rigid_pose const *root)
{
	real_vector3d back;
	short index;

	vector_from_points3d((real_point3d const *)root->position, &ragdoll->inside, &back);
	back.k += .02f;
	for (index = 0; index < ragdoll->body_count; index++)
	{
		struct rigid_pose pose;

		rigid_body_pose(ragdoll->bodies[index], &pose);
		point_from_line3d((real_point3d const *)pose.position, &back, 1.f, (real_point3d *)pose.position);
		rigid_body_place(ragdoll->bodies[index], &pose);
		rigid_body_set_velocity(ragdoll->bodies[index], &global_zero_vector3d->i, &global_zero_vector3d->i);
	}
}

/* ---------- hits */

static void ragdoll_push(struct ragdoll *ragdoll, struct hit const *hit)
{
	real best = 1000.f, chest_mass = 0.f;
	short index, nearest = 0;

	for (index = 0; index < ragdoll->body_count; index++)
	{
		struct rigid_pose pose;
		real distance;

		rigid_body_pose(ragdoll->bodies[index], &pose);
		distance = distance_squared3d((real_point3d const *)pose.position, &hit->point);
		if (distance < best)
		{
			best = distance;
			nearest = index;
		}
		chest_mass = MAX(chest_mass, rigid_body_mass(ragdoll->bodies[index]));
	}
	for (index = 0; index < ragdoll->body_count; index++)
	{
		struct rigid_pose pose;
		real_vector3d impulse;
		real mass = rigid_body_mass(ragdoll->bodies[index]);

		/* all of it goes along, and where it was hit goes most; a hand no
		faster than it can */
		rigid_body_pose(ragdoll->bodies[index], &pose);
		scale_vector3d(&hit->direction, hit->speed * mass * .35f, &impulse);
		rigid_body_push(ragdoll->bodies[index], &impulse.i, pose.position);
		if (index == nearest)
		{
			scale_vector3d(&hit->direction, hit->speed * MIN(chest_mass, mass * 2.5f), &impulse);
			/* (a hit from far away has no point on it) */
			rigid_body_push(ragdoll->bodies[index], &impulse.i, best < .25f * .25f ? &hit->point.x : pose.position);
		}
	}
	ragdoll->asleep_ticks = 0;
}

/* ---------- public code */

void ragdoll_hit(long object_index, struct damage_data const *damage, real amount)
{
	struct object_datum *object = object_get(object_index);
	struct ragdoll *ragdoll;
	struct hit *hit;

	if (crate_is(object_index))
		crate_hit(object_index, damage, amount);
	if (object->object.type == _object_type_biped && TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		flood_body_hit(object_index, damage, amount);
	if (object->object.type != _object_type_biped || amount <= 0.f)
		return;
	hit = &hits[next_hit++ % MAXIMUM_HITS];
	next_hit %= MAXIMUM_HITS;
	hit->object_index = object_index;
	hit->time = game_time_get();
	hit->point = damage->epicenter;
	hit->direction = damage->direction;
	/* (what is a push already comes as one: ragdoll_accelerate) */
	hit->speed = (.45f + PIN(amount * .02f, 0.f, 2.6f)) * echo_tuning(_echo_tune_ragdoll_push);
	if (damage_effect_definition_get(damage->definition_index)->damage.instantaneous_acceleration > 0.f)
		hit->speed *= .3f;
	if (normalize3d(&hit->direction) == 0.f)
		hit->speed = 0.f;
	ragdoll = ragdoll_get(object_index);
	if (!ragdoll && TEST_FLAG(object->object.damage_flags, _object_dead_bit) && ragdoll_holds_nodes(object_index))
		ragdoll = ragdoll_new(object_index);
	if (ragdoll)
	{
		ragdoll_push(ragdoll, hit);
		hit->object_index = NONE;
	}
}

boolean ragdoll_accelerate(long biped_index, real_vector3d const *acceleration)
{
	struct ragdoll *ragdoll = ragdoll_get(biped_index);
	real_vector3d push;

	if (!ragdoll && ragdoll_holds_nodes(biped_index))
		ragdoll = ragdoll_new(biped_index);
	if (!ragdoll)
		return FALSE;
	scale_vector3d(acceleration, TICKS_PER_SECOND * echo_tuning(_echo_tune_ragdoll_push), &push);
	ragdoll_throw(ragdoll, &push);
	ragdoll->asleep_ticks = 0;
	return TRUE;
}

/* (only a ragdoll leaves a dead biped with the flag and no limp body) */
boolean ragdoll_holds_nodes(long object_index)
{
	struct object_datum *object = object_get(object_index);

	return object->object.type == _object_type_biped &&
		TEST_FLAG(object->object.flags, _object_do_not_recompute_node_matrices_bit) &&
		TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
		!TEST_FLAG(((struct biped_datum *)object)->biped.flags, _biped_limp_body_physics_active_bit);
}

boolean ragdoll_update_biped(long biped_index)
{
	struct biped_datum *biped = biped_get(biped_index);
	struct ragdoll *ragdoll = ragdoll_get(biped_index);
	boolean held = ragdoll_holds_nodes(biped_index), awake = FALSE;
	real_matrix4x3 *nodes, matrix;
	struct rigid_pose pose;
	short index;

	if (!TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
	{
		/* (back from the dead) */
		if (ragdoll)
		{
			ragdoll_free(ragdoll);
			SET_FLAG(biped->object.flags, _object_do_not_recompute_node_matrices_bit, FALSE);
		}
		return FALSE;
	}
	if (!ragdoll)
	{
		if (held && TEST_FLAG(biped->object.flags, _object_at_rest_bit))
			return TRUE;
		if (!held && (!config_boolean("game.ragdolls") || network_game_is_active() && !network_game_is_splitscreen_local() || !rigid_world_there() ||
			biped->unit.feign_death_timer > 0 || TEST_FLAG(biped->unit.flags, _unit_placed_here_dead_bit) ||
			TEST_FLAG(biped->object.flags, _object_do_not_recompute_node_matrices_bit) ||
			TEST_FLAG(biped->object.flags, _object_at_rest_bit)))
			return FALSE;
		if (!(ragdoll = ragdoll_new(biped_index)))
		{
			if (held)
				SET_FLAG(biped->object.flags, _object_at_rest_bit, TRUE);
			return held;
		}
		for (index = 0; index < MAXIMUM_HITS; index++)
		{
			if (hits[index].object_index == biped_index && game_time_get() - hits[index].time <= HIT_TICKS)
				ragdoll_push(ragdoll, &hits[index]);
			if (hits[index].object_index == biped_index)
				hits[index].object_index = NONE;
		}
		return TRUE;
	}

	for (index = 0; index < ragdoll->body_count && !awake; index++)
		awake = rigid_body_awake(ragdoll->bodies[index]);
	if (!awake)
	{
		if (ragdoll->asleep_ticks++ == 0)
			SET_FLAG(biped->object.flags, _object_at_rest_bit, TRUE);
		if (ragdoll->asleep_ticks > ASLEEP_TICKS)
			ragdoll_free(ragdoll);
		return TRUE;
	}
	ragdoll->asleep_ticks = 0;
	rigid_body_pose(ragdoll->bodies[0], &pose);
	if (rigid_in_the_level((real_point3d const *)pose.position))
		ragdoll->inside = *(real_point3d *)pose.position;
	else if (++ragdoll->falls > MAXIMUM_FALLS)
	{
		SET_FLAG(biped->object.flags, _object_at_rest_bit, TRUE);
		ragdoll_free(ragdoll);
		return TRUE;
	}
	else
		ragdoll_put_back(ragdoll, &pose);
	SET_FLAG(biped->object.flags, _object_at_rest_bit, FALSE);
	nodes = object_header_block_get(biped_index, &biped->object.node_matrices);
	for (index = 0; index < ragdoll->node_count; index++)
	{
		rigid_body_pose(ragdoll->bodies[ragdoll->node_bodies[index]], &pose);
		rigid_matrix_from_pose(&pose, &matrix);
		matrix4x3_multiply(&matrix, &ragdoll->node_locals[index], &nodes[index]);
		nodes[index].scale *= ragdoll->swell;
	}
	object_disconnect_from_map(biped_index);
	biped->object.position = nodes[0].position;
	biped->object.bounding_sphere_center = nodes[0].position;
	biped->object.translational_velocity = *global_zero_vector3d;
	biped->object.angular_velocity = *global_zero_vector3d;
	object_reconnect_to_map(biped_index, NULL);
	return TRUE;
}

static struct ragdoll *ragdoll_wake(long biped_index)
{
	struct ragdoll *ragdoll = ragdoll_get(biped_index);

	if (!ragdoll && ragdoll_holds_nodes(biped_index) && rigid_world_there())
		ragdoll = ragdoll_new(biped_index);
	if (ragdoll)
		ragdoll->asleep_ticks = 0;
	return ragdoll;
}

void ragdoll_twitch(long biped_index, real strength)
{
	struct ragdoll *ragdoll = ragdoll_wake(biped_index);
	short index;

	for (index = 0; ragdoll && index < ragdoll->body_count; index++)
	{
		real_vector3d linear, angular;
		/* (not the game's random numbers) */
		real turn = index * 2.4f + game_time_get() * 1.3f, up = (real)sin(index * 1.9f + game_time_get() * .7f);

		rigid_body_velocity(ragdoll->bodies[index], &linear.i, &angular.i);
		/* (it shakes where it lies: a part that is on its way up gets no more) */
		if (linear.k < .1f)
			linear.k = MIN(linear.k + strength * .8f * MAX(up, 0.f), strength * .7f);
		linear.i = linear.i * .5f + strength * .3f * (real)cos(turn);
		linear.j = linear.j * .5f + strength * .3f * (real)sin(turn);
		angular.i += strength * 6.f * (real)sin(turn * 1.7f);
		angular.j += strength * 6.f * (real)cos(turn * 1.1f);
		angular.k += strength * 4.f * up;
		rigid_body_set_velocity(ragdoll->bodies[index], &linear.i, &angular.i);
		rigid_body_wake(ragdoll->bodies[index]);
	}
}

void ragdoll_swell(long biped_index, real size)
{
	struct ragdoll *ragdoll = ragdoll_wake(biped_index);

	if (ragdoll)
		ragdoll->swell = size;
}

/* the node of a part of a biped's model, or its first */
static short biped_part_node(long biped_index, short part)
{
	struct object_definition const *definition = object_definition_get(object_get(biped_index)->definition_index);
	struct model const *model;
	short index;

	if (definition->object.model.index == NONE)
		return 0;
	model = model_definition_get(definition->object.model.index);
	for (index = 0; index < model->nodes.count && index < MAXIMUM_RAGDOLL_NODES; index++)
	{
		if (node_part(TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name) == part)
			return index;
	}
	return 0;
}

short ragdoll_chest(long biped_index)
{
	return biped_part_node(biped_index, _part_chest);
}

void ragdoll_lies(long biped_index, real_vector3d *facing, boolean *on_front)
{
	struct object_datum *object = object_get(biped_index);
	real_matrix4x3 const *nodes = object_get_node_matrices(biped_index);
	real_matrix4x3 rest[MAXIMUM_RAGDOLL_NODES], inverse, turned;
	struct model const *model = model_definition_get(object_definition_get(object->definition_index)->object.model.index);
	short chest = ragdoll_chest(biped_index), head = biped_part_node(biped_index, _part_head);
	real_vector3d along;

	rest_matrices(model, (short)MIN(model->nodes.count, MAXIMUM_RAGDOLL_NODES), rest);
	/* what its chest has done since it stood facing x */
	matrix4x3_inverse(&rest[chest], &inverse);
	matrix4x3_multiply(&nodes[chest], &inverse, &turned);
	*on_front = turned.forward.k < 0.f;
	/* it fell on its back away from its head's side, or on its front to it */
	vector_from_points3d(&nodes[0].position, &nodes[head].position, &along);
	if (!*on_front)
		negate_vector3d(&along, &along);
	along.k = 0.f;
	if (normalize3d(&along) == 0.f)
	{
		along = object->object.forward;
		along.k = 0.f;
		if (normalize3d(&along) == 0.f)
			along = *global_forward3d;
	}
	*facing = along;
}

void ragdolls_forget(void)
{
	short index;

	for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
	{
		if (ragdolls[index].object_index != NONE)
			ragdoll_free(&ragdolls[index]);
	}
	for (index = 0; index < MAXIMUM_OBSTACLES; index++)
		obstacle_free(&obstacles[index]);
	for (index = 0; index < MAXIMUM_HITS; index++)
		hits[index].object_index = NONE;
	crates_forget();
}

void ragdolls_dispose(void)
{
	long index;

	ragdolls_forget();
	rigid_world_free();
	for (index = 0; index < hull_count; index++)
	{
		if (hulls[index].mesh)
			rigid_mesh_free(hulls[index].shape);
		else
			rigid_hull_free(hulls[index].shape);
	}
	hull_count = 0;
	level_bsp = NULL;
	level_body = 0;
}

void ragdolls_update(void)
{
	static long last_time;
	boolean any = FALSE;
	short index;

	/* (a level that starts again reads no saved game: its objects have the
	same places in the tables, and its bodies would be the last try's) */
	if (rigid_world_there() && game_time_get() < last_time)
		ragdolls_forget();
	last_time = game_time_get();
	if (!config_boolean("game.ragdolls") && !config_boolean("game.crates"))
	{
		if (rigid_world_there())
			ragdolls_dispose();
		return;
	}
	if (!rigid_world_there())
	{
		/* (the first time: the tables are of no object yet) */
		for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
			ragdolls[index].object_index = NONE;
		for (index = 0; index < MAXIMUM_OBSTACLES; index++)
			obstacles[index].object_index = NONE;
		for (index = 0; index < MAXIMUM_HITS; index++)
			hits[index].object_index = NONE;
		if (!rigid_world_new(global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND))
			return;
	}
	level_update();
	for (index = 0; index < MAXIMUM_RAGDOLLS; index++)
	{
		struct ragdoll *ragdoll = &ragdolls[index];
		struct object_datum *object;

		if (ragdoll->object_index == NONE)
			continue;
		object = object_try_and_get(ragdoll->object_index);
		if (!object || object->definition_index != ragdoll->definition_index)
			ragdoll_free(ragdoll);
		else
			any = TRUE;
	}
	if (crates_update() || any)
	{
		obstacles_update(game_time_get() % OBSTACLE_INTERVAL == 0);
		rigid_step(TICK);
		crates_moved();
	}
}
