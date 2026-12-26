/*
SPRINT.C

Echo Ops' sprint: a local player who holds controls.sprint runs forward faster
(game.sprint, game.sprint_multiplier). On a controller, a tap of the crouch
button with the stick all the way forward starts it, and it goes on until the
stick is let go; held longer, the button crouches as ever. A layout that does
not use the left stick's button (MCC's, of Halo 4's kind) sprints with that.
Using a weapon, crouching or zooming stops it.

A model whose animation graph has "sprint rifle move-front" (or pistol, or
missile, for what the hands hold) runs with it. In first person the weapon
and the hands turn across the view as one piece, so that every weapon has a
sprint, whatever its own animations are.

Local games only (campaign, split screen): in a network game every machine
must work out the same movement, and a player's input there has no room for
the sprint.
*/

/* ---------- headers */

#include "cseries.h"
#include "math/real_math.h"
#include "sprint.h"
#include "echo_tuning.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "input/input.h"
#include "models/model_animation_definitions.h"
#include "render/render_cameras.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "halo_keyboard.h"
#include "controller_remap.h"
#include <math.h>
#include <string.h>

int config_boolean(const char *name);
double config_real(const char *name);

/* ---------- constants */

#define SPRINT_MINIMUM_SPEED 1.f
#define SPRINT_MAXIMUM_SPEED 2.f
/* how far forward the player moves to sprint: the keys' diagonal does */
#define SPRINT_MINIMUM_THROTTLE 0.7f

enum
{
	/* what a player cannot do and sprint */
	SPRINT_STOPPING_CONTROLS =
		FLAG(_unit_control_crouch_modifier_bit) |
		FLAG(_unit_control_use_equipment_bit) |
		FLAG(_unit_control_weapon_reload_bit) |
		FLAG(_unit_control_weapon_primary_trigger_bit) |
		FLAG(_unit_control_weapon_secondary_trigger_bit) |
		FLAG(_unit_control_throw_grenade_bit),
};

/* the first-person pose, in a player's own axes. Angles in radians, distances
in world units: how the weapon is held, and how far each step swings it */
#define SPRINT_POSE_YAW 0.87f
#define SPRINT_POSE_YAW_SWING 0.12f
#define SPRINT_POSE_PITCH (-0.05f)
#define SPRINT_POSE_PITCH_SWING 0.04f
#define SPRINT_POSE_ROLL (-0.45f)
#define SPRINT_POSE_ROLL_SWING 0.06f
/* (where the right wrist is, from the eyes: weapons idle with it anywhere) */
#define SPRINT_POSE_FORWARD 0.15f
#define SPRINT_POSE_LEFT (-0.065f)
#define SPRINT_POSE_UP (-0.084f)
/* (how much lower what is carried on the shoulder is) */
#define SPRINT_POSE_LAUNCHER_DROP 0.06f
#define SPRINT_POSE_SIDE_SWING 0.015f
#define SPRINT_POSE_STEP_BOB 0.006f
/* the weapon dips on its way in and out */
#define SPRINT_POSE_DIP 0.02f
/* two steps, in ticks */
#define SPRINT_POSE_PERIOD 18
#define SPRINT_POSE_TICKS_IN 6
#define SPRINT_POSE_TICKS_OUT 7
/* when the weapon is wanted at once */
#define SPRINT_POSE_TICKS_CUT 3

/* how long a crouch button is held, in ticks, to be crouching and no tap */
#define SPRINT_TAP_TICKS 5
/* the stick is all the way over (player_control.c's) */
#define SPRINT_FULL_THROTTLE 0.98f

/* how long a weapon that sprinted takes to come up and fire */
#define SPRINT_FIRE_TICKS 4

/* ---------- structures */

struct sprint_fire
{
	long unit_index;
	long sprint_time; /* when the unit last sprinted */
	boolean waiting; /* a pull of the trigger has not fired */
	long due_time; /* when it came due, NONE before */
};

struct sprint_pose
{
	long weapon_index;
	long time;
	real blend;
	real phase; /* 0 to 1, both steps */
};

/* ---------- globals */

static struct sprint_pose sprint_poses[MAXIMUM_GAMEPADS];
static struct sprint_fire sprint_fires[MAXIMUM_GAMEPADS] = { { NONE }, { NONE }, { NONE }, { NONE } };

/* the unit each local player asks to sprint, NONE for none */
static long sprint_unit_indices[MAXIMUM_GAMEPADS] = { NONE, NONE, NONE, NONE };

/* each controller's sprint */
static struct
{
	long unit_index;
	long press_time;
	boolean crouch_held;
	boolean sprint_held;
	boolean waiting; /* the crouch button is down, and may be a tap */
	boolean sprinting; /* started, and goes on by itself */
} sprint_pads[MAXIMUM_GAMEPADS];

/* ---------- private prototypes */

static boolean sprint_unit_airborne(long unit_index);

/* ---------- public code */

boolean sprint_control_update(
	short controller_index,
	long unit_index,
	boolean crouch_button_held,
	real_vector2d const *throttle,
	boolean crouching)
{
	boolean full = throttle->i >= SPRINT_MINIMUM_THROTTLE &&
		throttle->i * throttle->i + throttle->j * throttle->j >= SPRINT_FULL_THROTTLE * SPRINT_FULL_THROTTLE;
	boolean button = controller_remap_sprint_held(controller_index) != 0;
	long time = game_time_get();
	boolean pressed;

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS || unit_index == NONE ||
		!config_boolean("game.sprint") || game_connection() != _game_connection_local)
	{
		return crouching;
	}
	if (sprint_pads[controller_index].unit_index != unit_index || time < sprint_pads[controller_index].press_time)
	{
		memset(&sprint_pads[controller_index], 0, sizeof(sprint_pads[controller_index]));
		sprint_pads[controller_index].unit_index = unit_index;
		/* (a button held since before is no tap) */
		sprint_pads[controller_index].crouch_held = crouch_button_held;
		sprint_pads[controller_index].sprint_held = button;
	}
	pressed = crouch_button_held && !sprint_pads[controller_index].crouch_held;
	/* (a layout with a button for it keeps the crouch button for crouching) */
	if (pressed && full && !controller_remap_sprint_bound(controller_index) && !sprint_pads[controller_index].sprinting && !sprint_unit_airborne(unit_index))
	{
		sprint_pads[controller_index].waiting = TRUE;
		sprint_pads[controller_index].press_time = time;
	}
	if (sprint_pads[controller_index].waiting)
	{
		if (!crouch_button_held)
			sprint_pads[controller_index].sprinting = TRUE;
		if (!crouch_button_held || time - sprint_pads[controller_index].press_time >= SPRINT_TAP_TICKS)
			sprint_pads[controller_index].waiting = FALSE;
	}
	/* (on, and off again) */
	if (button && !sprint_pads[controller_index].sprint_held)
		sprint_pads[controller_index].sprinting = !sprint_pads[controller_index].sprinting;
	/* the stick let go, a crouch, or what no one can do and sprint */
	if (throttle->i < SPRINT_MINIMUM_THROTTLE || pressed ||
		(unit_get(unit_index)->unit.control_flags & SPRINT_STOPPING_CONTROLS) ||
		unit_get(unit_index)->unit.current_zoom_level != NONE)
	{
		sprint_pads[controller_index].sprinting = FALSE;
	}
	sprint_pads[controller_index].crouch_held = crouch_button_held;
	sprint_pads[controller_index].sprint_held = button;
	sprint_unit_indices[controller_index] = sprint_pads[controller_index].sprinting ||
		TEST_FLAG(halo_keyboard_actions(controller_index), HALO_KEYBOARD_SPRINT) ? unit_index : NONE;
	return crouch_button_held && !sprint_pads[controller_index].waiting;
}

boolean sprint_fire_waits(
	short controller_index,
	long unit_index,
	boolean fire_button_held)
{
	struct sprint_fire *fire;
	long time = game_time_get();

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return FALSE;
	fire = &sprint_fires[controller_index];
	if (fire->unit_index != unit_index || time < fire->sprint_time)
	{
		fire->unit_index = unit_index;
		fire->sprint_time = time - SPRINT_FIRE_TICKS;
		fire->waiting = FALSE;
	}
	if (!fire->waiting && sprint_unit_sprinting(unit_index))
		fire->sprint_time = time;
	if (time - fire->sprint_time < SPRINT_FIRE_TICKS)
	{
		if (fire_button_held)
			fire->waiting = TRUE;
		fire->due_time = NONE;
		return fire->waiting;
	}
	/* (a pull that is still held fires by itself; a tap lasts until a tick has
	seen it) */
	if (fire->waiting && fire->due_time == NONE)
		fire->due_time = time;
	if (fire->waiting && time > fire->due_time + 1)
		fire->waiting = FALSE;
	return FALSE;
}

boolean sprint_fire_waited(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS &&
		sprint_fires[controller_index].waiting && sprint_fires[controller_index].due_time != NONE;
}

/* whether the player has pulled the trigger to end the sprint */
static boolean sprint_fire_ends(
	long unit_index)
{
	long index;

	for (index = 0; index < MAXIMUM_GAMEPADS; index++)
	{
		if (sprint_fires[index].unit_index == unit_index && sprint_fires[index].waiting)
			return TRUE;
	}
	return FALSE;
}

real sprint_movement_scale(
	long biped_index)
{
	struct unit_datum *unit;
	real speed;
	long index;

	for (index = 0; index < MAXIMUM_GAMEPADS; index++)
	{
		if (biped_index != NONE && sprint_unit_indices[index] == biped_index)
			break;
	}
	if (index == MAXIMUM_GAMEPADS ||
		game_connection() != _game_connection_local ||
		cinematic_in_progress() ||
		!config_boolean("game.sprint"))
	{
		return 1.f;
	}
	unit = unit_get(biped_index);
	if (unit->unit.player_index == NONE ||
		unit->object.parent_object_index != NONE ||
		(unit->unit.control_flags & SPRINT_STOPPING_CONTROLS) ||
		sprint_fire_ends(biped_index) ||
		unit->unit.current_zoom_level != NONE ||
		unit->unit.throttle.i < SPRINT_MINIMUM_THROTTLE)
	{
		return 1.f;
	}
	speed = echo_tuning(_echo_tune_sprint_speed);
	/* (a setting that is no number runs) */
	return speed >= SPRINT_MINIMUM_SPEED ? MIN(speed, SPRINT_MAXIMUM_SPEED) : 1.f;
}

static boolean sprint_unit_airborne(
	long unit_index)
{
	return unit_index != NONE &&
		object_get_type(unit_index) == _object_type_biped &&
		TEST_FLAG(biped_get(unit_index)->biped.flags, _biped_airborne_bit);
}

boolean sprint_unit_sprinting(
	long unit_index)
{
	/* (only a biped asks for the movement's scale) */
	return unit_index != NONE &&
		object_get_type(unit_index) == _object_type_biped &&
		sprint_movement_scale(unit_index) > 1.f;
}

static short sprint_graph_animation(
	struct animation_graph *graph,
	char const *weapon_class)
{
	char name[TAG_STRING_LENGTH + 1];
	short index;

	if (!strcmp(weapon_class, "plasmacannon"))
		weapon_class = "missile";
	else if (strcmp(weapon_class, "pistol") && strcmp(weapon_class, "missile"))
		weapon_class = "rifle";
	csprintf(name, "sprint %s move-front", weapon_class);
	for (index = 0; index < graph->animations.count; index++)
	{
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation)->name, name))
			return index;
	}
	return NONE;
}

short sprint_animation_index(
	long unit_index,
	long animation_graph_index,
	char const *weapon_class,
	short animation_index)
{
	short sprint_index = NONE;

	if (sprint_unit_sprinting(unit_index))
		sprint_index = sprint_graph_animation(animation_graph_definition_get(animation_graph_index), weapon_class);
	return sprint_index != NONE ? sprint_index : animation_index;
}

boolean sprint_animation_outdated(
	long unit_index,
	long animation_graph_index,
	char const *weapon_class)
{
	struct unit_datum *unit = unit_get(unit_index);
	short playing = unit->object.animation.state.index;
	short sprint_index;

	/* (nobody but a player sprints: the rest of the units are not looked at) */
	if (unit->unit.player_index == NONE || playing == NONE ||
		unit->object.animation.animation_graph_index != animation_graph_index)
	{
		return FALSE;
	}
	sprint_index = sprint_graph_animation(animation_graph_definition_get(animation_graph_index), weapon_class);
	return sprint_index != NONE && (playing == sprint_index) != sprint_unit_sprinting(unit_index);
}

void sprint_first_person_pose(
	short local_player_index,
	long unit_index,
	long weapon_index,
	boolean weapon_idle,
	struct render_camera const *camera,
	real_point3d const *pivot,
	real_matrix4x3 *node_matrices,
	short node_count)
{
	struct sprint_pose *pose;
	long time = game_time_get();
	long ticks;
	boolean sprinting;
	real blend;
	real swing;
	real sway;
	real low;
	real yaw, pitch, roll;
	real_point3d position;
	real_vector3d wrist;
	real_vector3d forward, left, up;
	real_matrix4x3 local, held, held_inverse, turned, move;
	short index;

	if (local_player_index < 0 || local_player_index >= MAXIMUM_GAMEPADS)
		return;
	pose = &sprint_poses[local_player_index];
	/* another weapon, or another game */
	if (pose->weapon_index != weapon_index || time < pose->time || time - pose->time > TICKS_PER_SECOND)
	{
		pose->weapon_index = weapon_index;
		pose->time = time;
		pose->blend = 0.f;
		pose->phase = 0.f;
	}
	ticks = time - pose->time;
	pose->time = time;
	sprinting = weapon_idle && sprint_unit_sprinting(unit_index);
	if (sprinting)
		pose->blend += ticks * (1.f / SPRINT_POSE_TICKS_IN);
	else
		pose->blend -= ticks * (weapon_idle && !sprint_fire_ends(unit_index) ? 1.f / SPRINT_POSE_TICKS_OUT : 1.f / SPRINT_POSE_TICKS_CUT);
	pose->blend = PIN(pose->blend, 0.f, 1.f);
	if (pose->blend == 0.f)
	{
		pose->phase = 0.f;
		return;
	}
	/* (in the air the arms hold still) */
	if (!sprint_unit_airborne(unit_index))
		pose->phase += ticks * (1.f / SPRINT_POSE_PERIOD);
	pose->phase -= (real)(long)pose->phase;

	blend = pose->blend * pose->blend * (3.f - 2.f * pose->blend);
	swing = (real)cos(pose->phase * (2.f * _pi));
	sway = (real)sin(pose->phase * (2.f * _pi));
	yaw = blend * (SPRINT_POSE_YAW + SPRINT_POSE_YAW_SWING * swing);
	pitch = blend * (SPRINT_POSE_PITCH + SPRINT_POSE_PITCH_SWING * swing) -
		0.15f * (real)sin(blend * _pi);
	roll = blend * (SPRINT_POSE_ROLL + SPRINT_POSE_ROLL_SWING * swing);
	low = SPRINT_POSE_UP;
	{
		char const *label = weapon_get_label(weapon_index);

		if (!strcmp(label, "rl") || !strcmp(label, "pc"))
			low -= SPRINT_POSE_LAUNCHER_DROP;
	}
	/* from where the weapon holds the wrist to where the sprint does */
	wrist.i = pivot->x - camera->position.x;
	wrist.j = pivot->y - camera->position.y;
	wrist.k = pivot->z - camera->position.z;
	cross_product3d(&camera->up, &camera->forward, &left);
	position.x = blend * (SPRINT_POSE_FORWARD - dot_product3d(&wrist, &camera->forward) + SPRINT_POSE_SIDE_SWING * 0.7f * swing);
	position.y = blend * (SPRINT_POSE_LEFT - dot_product3d(&wrist, &left) + SPRINT_POSE_SIDE_SWING * sway);
	/* (a bob for each step) */
	position.z = blend * (low - dot_product3d(&wrist, &camera->up) +
		SPRINT_POSE_STEP_BOB * (2.f * swing * swing - 1.f)) -
		SPRINT_POSE_DIP * (real)sin(blend * _pi);

	forward.i = (real)(cos(yaw) * cos(pitch));
	forward.j = (real)(sin(yaw) * cos(pitch));
	forward.k = (real)sin(pitch);
	left.i = (real)-sin(yaw);
	left.j = (real)cos(yaw);
	left.k = 0.f;
	cross_product3d(&forward, &left, &up);
	up.i = up.i * (real)cos(roll) - left.i * (real)sin(roll);
	up.j = up.j * (real)cos(roll) - left.j * (real)sin(roll);
	up.k = up.k * (real)cos(roll) - left.k * (real)sin(roll);

	/* the player's axes, standing at the wrist */
	matrix4x3_from_point_and_vectors(&held, pivot, &camera->forward, &camera->up);
	matrix4x3_from_point_and_vectors(&local, &position, &forward, &up);
	matrix4x3_inverse(&held, &held_inverse);
	matrix4x3_multiply(&held, &local, &turned);
	matrix4x3_multiply(&turned, &held_inverse, &move);
	for (index = 0; index < node_count; index++)
	{
		real_matrix4x3 node = node_matrices[index];

		matrix4x3_multiply(&move, &node, &node_matrices[index]);
	}
	return;
}
