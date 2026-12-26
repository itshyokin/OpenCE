/*
MELEE_LUNGE.C

Echo Ops' melee lunge, as later games have it: a player who strikes with an
enemy in the reticle, a few steps away, is carried to it by the time that the
blow lands (game.melee_lunge). Halo's own melee only hits what it reaches.

Local games only (campaign, split screen), as the sprint is: in a network game
every machine must work out the same movement.
*/

#include "cseries.h"
#include "real_math.h"
#include "math/real_math.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "objects/objects.h"
#include "units/units.h"
#include "physics/collisions.h"
#include "melee_lunge.h"
#include "echo_tuning.h"

#include <math.h>
#include <string.h>

int config_boolean(char const *name);

/* ---------- constants */

/* in world units: how far a lunge starts from, how near it ends, and the most
that it moves in a tick (a run is .075) */
#define LUNGE_REACH echo_tuning(_echo_tune_lunge_reach)
#define LUNGE_STOP .62f
#define LUNGE_SPEED echo_tuning(_echo_tune_lunge_speed)
/* the most ticks that the blow waits for it */
#define LUNGE_TICKS 11
/* how far beside the aim the enemy's middle may be: the cosine */
#define LUNGE_CONE ((real)cos(echo_tuning(_echo_tune_lunge_cone) * _pi / 180.f))
#define LUNGE_HEIGHT 1.1f
/* how far off an ally is told from an enemy */
#define ALLY_REACH 45.f

enum
{
	MAXIMUM_LUNGES = 4,
	LUNGE_CANDIDATES = 32
};

/* ---------- globals */

static struct
{
	long unit_index, target_index, end_time;
	boolean arrived;
} lunges[MAXIMUM_LUNGES] = { { NONE }, { NONE }, { NONE }, { NONE } };

/* ---------- private code */

static real_point3d object_middle(long object_index)
{
	real_point3d middle;
	real radius;

	object_get_bounding_sphere(object_index, &middle, &radius);
	return middle;
}

static boolean living(struct unit_datum const *unit)
{
	return unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

/* whether nothing of the level stands between them */
static boolean in_sight(long unit_index, real_point3d const *from, real_point3d const *to, long target_index)
{
	struct collision_result collision;
	real_vector3d ray;

	ray.i = to->x - from->x;
	ray.j = to->y - from->y;
	ray.k = to->z - from->z;
	return !collision_test_vector(_collision_test_for_projectiles_flags, from, &ray, unit_index, &collision) ||
		(collision.type == _collision_result_object && collision.object_index == target_index);
}

static real_point3d eyes(long unit_index)
{
	struct object_marker marker;

	object_get_marker_by_name(unit_index, "head", &marker, 1);
	return marker.matrix.position;
}

/* ---------- code */

void melee_lunge_begin(
	long biped_index,
	short ticks)
{
	struct unit_datum *unit = unit_get(biped_index);
	real_point3d from = eyes(biped_index);
	long found[LUNGE_CANDIDATES], best = NONE;
	struct object_datum *object;
	real best_score = 0.f;
	short count, index;
	struct location location;

	if (!config_boolean("game.melee_lunge") || game_connection() != _game_connection_local || ticks < 1)
		return;
	object = object_get(biped_index);
	location = object->object.location;
	count = objects_in_sphere(0, FLAG(_object_type_biped), &location, &from, LUNGE_REACH + 1.f, found, LUNGE_CANDIDATES);
	for (index = 0; index < count; index++)
	{
		struct unit_datum *other = found[index] != biped_index ? unit_try_and_get(found[index]) : NULL;
		real_point3d middle;
		real_vector3d away;
		real distance, along;

		if (!living(other) || other->object.parent_object_index != NONE ||
			!game_team_is_enemy(other->object.owner_team_index, unit->object.owner_team_index))
			continue;
		middle = object_middle(found[index]);
		away.i = middle.x - from.x;
		away.j = middle.y - from.y;
		away.k = middle.z - from.z;
		if (fabs(away.k + .15f) > LUNGE_HEIGHT)
			continue;
		distance = normalize3d(&away);
		along = dot_product3d(&away, &unit->unit.aiming_vector);
		/* (nearer than arm's length the aim says little) */
		if (distance > LUNGE_REACH || along < (distance < 1.f ? LUNGE_CONE - .10f : LUNGE_CONE) ||
			!in_sight(biped_index, &from, &middle, found[index]))
			continue;
		if (best == NONE || along - distance * .05f > best_score)
		{
			best = found[index];
			best_score = along - distance * .05f;
		}
	}
	if (best == NONE)
		return;
	for (index = 0; index < MAXIMUM_LUNGES - 1; index++)
	{
		if (lunges[index].unit_index == biped_index || lunges[index].unit_index == NONE ||
			lunges[index].end_time < game_time_get())
			break;
	}
	lunges[index].unit_index = biped_index;
	lunges[index].target_index = best;
	lunges[index].end_time = game_time_get() + MAX(ticks, LUNGE_TICKS);
	lunges[index].arrived = FALSE;
}

boolean melee_lunge_movement(
	long biped_index,
	real_vector3d const *forward,
	real_vector3d *movement)
{
	long now = game_time_get();
	short index;

	for (index = 0; index < MAXIMUM_LUNGES; index++)
	{
		struct unit_datum *target;
		real_point3d from, to;
		real_vector2d away, facing;
		real distance, speed, length;
		long left;

		if (lunges[index].unit_index != biped_index)
			continue;
		left = lunges[index].end_time - now;
		target = unit_try_and_get(lunges[index].target_index);
		/* (a new game's time starts again) */
		if (left < 1 || left > TICKS_PER_SECOND * 2 || !living(target))
		{
			lunges[index].unit_index = NONE;
			return FALSE;
		}
		from = object_middle(biped_index);
		to = object_middle(lunges[index].target_index);
		away.i = to.x - from.x;
		away.j = to.y - from.y;
		distance = (real)sqrt(away.i * away.i + away.j * away.j);
		length = (real)sqrt(forward->i * forward->i + forward->j * forward->j);
		if (distance < .01f || length < .01f)
			return FALSE;
		away.i /= distance;
		away.j /= distance;
		facing.i = forward->i / length;
		facing.j = forward->j / length;
		speed = PIN(distance - LUNGE_STOP, 0.f, LUNGE_SPEED);
		lunges[index].arrived = distance < LUNGE_STOP + .15f;
		movement->i = (away.i * facing.i + away.j * facing.j) * speed;
		movement->j = (away.j * facing.i - away.i * facing.j) * speed;
		movement->k = 0.f;
		return TRUE;
	}
	return FALSE;
}

boolean melee_lunge_waits(
	long biped_index)
{
	short index;

	for (index = 0; index < MAXIMUM_LUNGES; index++)
	{
		if (lunges[index].unit_index == biped_index)
		{
			if (!lunges[index].arrived && lunges[index].end_time - game_time_get() > 1)
				return TRUE;
			/* (the blow: it is over) */
			lunges[index].unit_index = NONE;
		}
	}
	return FALSE;
}

boolean player_aims_at_ally(
	long unit_index)
{
	static long time = NONE, asked = NONE;
	static boolean ally;
	struct unit_datum *unit = unit_try_and_get(unit_index), *other;
	struct collision_result collision;
	real_point3d from;
	real_vector3d ray;
	long hit;

	if (!unit)
		return FALSE;
	/* (asked by every part of a reticle) */
	if (time == game_time_get() && asked == unit_index)
		return ally;
	time = game_time_get();
	asked = unit_index;
	ally = FALSE;
	from = eyes(unit_index);
	ray = unit->unit.aiming_vector;
	scale_vector3d(&ray, ALLY_REACH, &ray);
	if (!collision_test_vector(_collision_test_for_projectiles_flags, &from, &ray, unit_index, &collision) ||
		collision.type != _collision_result_object)
		return FALSE;
	hit = collision.object_index;
	/* (what someone holds or wears is theirs) */
	while (!unit_try_and_get(hit) && object_get(hit)->object.parent_object_index != NONE)
		hit = object_get(hit)->object.parent_object_index;
	other = unit_try_and_get(hit);
	if (!other || !living(other) || hit == unit_index)
		return FALSE;
	/* (a vehicle is its driver's, and an empty one nobody's) */
	if (other->object.type == _object_type_vehicle)
	{
		if (other->unit.driver_object_index == NONE)
			return FALSE;
		other = unit_get(other->unit.driver_object_index);
	}
	ally = !game_team_is_enemy(other->object.owner_team_index, unit->object.owner_team_index);
	return ally;
}
