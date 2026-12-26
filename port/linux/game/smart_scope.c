/*
SMART_SCOPE.C

Echo Ops' smart scope, as Halo 5's weapons have: the zoom button brings the
view of a weapon without a scope a little nearer (1.3 times), with the weapon
still in view, moved to the side, and lines around the reticle (echo_hud.c).
game.smart_scope turns it off. The weapon's zoom level is 0 with it, as with
a scope's first, so whatever ends one ends the other.
*/

#include "cseries.h"
#include "real_math.h"
#include "math/real_math.h"
#include "game/game.h"
#include "game/players.h"
#include "input/input.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "render/render_cameras.h"
#include "units/units.h"
#include "smart_scope.h"

#include <string.h>

int config_boolean(char const *name);

/* how the weapon moves: to the right, down and away, in world units */
#define SCOPE_RIGHT .020f
#define SCOPE_DOWN .010f
#define SCOPE_AWAY .012f
#define SCOPE_TICKS_IN 5
#define SCOPE_TICKS_OUT 4

static struct
{
	long unit_index, time;
	real amount;
} scopes[MAXIMUM_GAMEPADS];

boolean smart_scope_weapon(
	long weapon_index)
{
	struct weapon_definition const *definition;

	if (weapon_index == NONE || !config_boolean("game.smart_scope"))
		return FALSE;
	definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	/* (nor a flag or a ball: what shoots) */
	return definition->weapon.zoom_level_count <= 0 && definition->weapon.triggers.count > 0 &&
		!TEST_FLAG(definition->weapon.flags, _weapon_must_be_readied_bit);
}

boolean smart_scope_unit(
	long unit_index)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);

	return unit && unit->unit.current_zoom_level != NONE &&
		smart_scope_weapon(unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index));
}

short smart_scope_level(
	short local_player_index)
{
	short level = player_control_get_zoom_level(local_player_index);

	if (level != NONE)
	{
		long player_index = local_player_get_player_index(local_player_index);
		long unit_index = player_index != NONE ? player_get(player_index)->unit_index : NONE;
		struct unit_datum const *unit = unit_try_and_get(unit_index);

		if (unit && smart_scope_weapon(unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index)))
			return NONE;
	}
	return level;
}

real smart_scope_amount(
	short local_player_index)
{
	return VALID_INDEX(local_player_index, MAXIMUM_GAMEPADS) ? scopes[local_player_index].amount : 0.f;
}

void smart_scope_pose(
	short local_player_index,
	long unit_index,
	struct render_camera const *camera,
	real_matrix4x3 *node_matrices,
	short node_count)
{
	long time = game_time_get(), ticks;
	real blend;
	real_vector3d left, move;
	short index;

	if (!VALID_INDEX(local_player_index, MAXIMUM_GAMEPADS))
		return;
	if (scopes[local_player_index].unit_index != unit_index || time < scopes[local_player_index].time)
	{
		scopes[local_player_index].unit_index = unit_index;
		scopes[local_player_index].time = time;
		scopes[local_player_index].amount = 0.f;
	}
	ticks = MIN(time - scopes[local_player_index].time, TICKS_PER_SECOND);
	scopes[local_player_index].time = time;
	blend = scopes[local_player_index].amount +
		(smart_scope_unit(unit_index) ? ticks * (1.f / SCOPE_TICKS_IN) : ticks * (-1.f / SCOPE_TICKS_OUT));
	scopes[local_player_index].amount = blend = PIN(blend, 0.f, 1.f);
	if (blend == 0.f)
		return;
	blend = blend * blend * (3.f - 2.f * blend);
	cross_product3d(&camera->up, &camera->forward, &left);
	move.i = blend * (camera->forward.i * SCOPE_AWAY - left.i * SCOPE_RIGHT - camera->up.i * SCOPE_DOWN);
	move.j = blend * (camera->forward.j * SCOPE_AWAY - left.j * SCOPE_RIGHT - camera->up.j * SCOPE_DOWN);
	move.k = blend * (camera->forward.k * SCOPE_AWAY - left.k * SCOPE_RIGHT - camera->up.k * SCOPE_DOWN);
	for (index = 0; index < node_count; index++)
	{
		node_matrices[index].position.x += move.i;
		node_matrices[index].position.y += move.j;
		node_matrices[index].position.z += move.k;
	}
}
