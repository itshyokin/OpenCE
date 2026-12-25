/*
SPRINT.C

Echo Ops' sprint: a local player who holds controls.sprint, or its
controller's crouch button with the stick all the way forward, runs forward
faster (game.sprint, game.sprint_speed). Using a weapon, crouching or
zooming stops it.

Local games only (campaign, split screen): in a network game every machine
must work out the same movement, and a player's input there has no room for
the sprint.
*/

/* ---------- headers */

#include "cseries.h"
#include "sprint.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "input/input.h"
#include "units/units.h"
#include "halo_keyboard.h"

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

/* ---------- globals */

/* the unit each local player asks to sprint, NONE for none */
static long sprint_unit_indices[MAXIMUM_GAMEPADS] = { NONE, NONE, NONE, NONE };

/* ---------- public code */

void sprint_control_update(
	short controller_index,
	long unit_index,
	boolean crouch_button_held)
{
	boolean wanted;

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return;
	wanted = crouch_button_held ||
		TEST_FLAG(halo_keyboard_actions(controller_index), HALO_KEYBOARD_SPRINT);
	sprint_unit_indices[controller_index] = wanted ? unit_index : NONE;
	return;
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
		unit->unit.current_zoom_level != NONE ||
		unit->unit.throttle.i < SPRINT_MINIMUM_THROTTLE)
	{
		return 1.f;
	}
	speed = (real)config_real("game.sprint_speed");
	/* (a setting that is no number runs) */
	return speed >= SPRINT_MINIMUM_SPEED ? MIN(speed, SPRINT_MAXIMUM_SPEED) : 1.f;
}
