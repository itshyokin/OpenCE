/*
FLOOD.C

Infection forms that raise the dead, as in Halo 3: one that comes to a body
digs into it, the body shakes, and it gets up as a Flood. In Halo 1 a form is
only after the living, and only a combat form gets up again, by itself.

- Marines and crewmen rise as human combat forms, and Elites as Elite ones.
- Grunts and Jackals swell and rise as carrier forms.
- Combat forms rise once more, with less health.
- Not Hunters, and not Spartans.

What a body rises as has to be in the map: the actor variants that the map has
of combat and carrier forms are what is chosen from, by the weapon that lies
beside the body. A level without them has none of this.

A risen one is in no encounter, so a mission's script that waits for an
encounter's dead does not wait for it.

What is under way is not part of the game's state: when a saved game comes
back, a body that shook is a body again. What was ruined, or rose before, is
kept (damage_flags). Local games only, as the ragdolls are.
*/

/* ---------- headers */

#include "cseries.h"
#include "ai/actor_definitions.h"
#include "ai/actors.h"
#include "ai/actor_types.h"
#include "cache/cache_files.h"
#include "effects/effects.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "items/weapons.h"
#include "math/real_math.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "echo_tuning.h"
#include "flood.h"
#include "ragdoll.h"

#include <math.h>
#include <string.h>

int config_boolean(char const *name);
void platform_log(char const *format, ...);
boolean network_game_is_active(void);
boolean network_game_is_splitscreen_local(void);
void unit_detach_from_parent(long unit_index);
void actor_verify_activation(long actor_index);
void actor_customize_unit(long actor_variant_definition_index, long unit_index);
void unit_port_rise(long unit_index, boolean on_front);

/* ---------- constants */

enum
{
	/* (actor_types.c) */
	_type_elite = 0,
	_type_jackal,
	_type_grunt,
	_type_assassin = 5,
	_type_marine = 7,
	_type_crew,
	_type_combat_form,
	_type_infection_form,
	_type_carrier_form,

	/* (damage.c) */
	_category_grenade = 3,
	_category_high_explosive = 4,
	_category_melee = 6,
	_category_flame = 7,

	/* (actors.c) */
	actor_default_state_none = 0,
	actor_default_state_alert = 2,

	/* what a body rises as */
	_rises_not = 0,
	_rises_human,
	_rises_elite,
	_rises_carrier,

	_stage_digging = 0,
	_stage_shaking,

	/* damage_flags of the dead (objects.h has 14) */
	_body_ruined_bit = 14,
	_body_rose_bit,

	MAXIMUM_KINDS = 96,
	MAXIMUM_VARIANTS = 48,
	MAXIMUM_CLAIMS = 24,
	MAXIMUM_RISEN = 32,
	MAXIMUM_WOUNDS = 16,
	LOOK_INTERVAL = 12,
	/* a body is let lie for so long first */
	REST_TICKS = 45,
	/* and a form that does not get to one gives up */
	WALK_TICKS = 270
};

#define SEEK_REACH echo_tuning(_echo_tune_flood_reach)
#define DIG_REACH .42f
#define WEAPON_REACH 1.8f

/* ---------- structures */

struct kind
{
	long definition_index;
	char rises, was_flood;
};

struct variant
{
	long definition_index, weapon_index;
	char rises;
};

/* a body that a form goes to, or is in */
struct claim
{
	long body_index, form_index;
	short stage;
	boolean there, quick;
	long since;
	real_point3d at;
};

/* ---------- globals */

static struct kind kinds[MAXIMUM_KINDS];
static struct variant variants[MAXIMUM_VARIANTS];
static struct claim claims[MAXIMUM_CLAIMS];
static long risen[MAXIMUM_RISEN];
static struct { long object_index; real amount; } wounds[MAXIMUM_WOUNDS];
static short kind_count, variant_count, claim_count, risen_count, next_wound;
static boolean looked;

/* ---------- the map's */

static boolean named(char const *name, char const *part)
{
	return strstr(name, part) != NULL;
}

static char rises_by_name(char const *name, char *was_flood)
{
	*was_flood = FALSE;
	/* (Keyes, and the forms that are no one's body) */
	if (named(name, "captain") || named(name, "keyes") || named(name, "infection") || named(name, "carrier"))
		return _rises_not;
	if (named(name, "floodcombat"))
	{
		*was_flood = TRUE;
		return named(name, "elite") ? _rises_elite : _rises_human;
	}
	if (named(name, "marine") || named(name, "crewman"))
		return _rises_human;
	if (named(name, "elite"))
		return _rises_elite;
	if (named(name, "grunt") || named(name, "jackal"))
		return _rises_carrier;
	return _rises_not;
}

static void look_at_the_map(void)
{
	struct tag_iterator iterator;
	long index;

	if (looked)
		return;
	looked = TRUE;
	kind_count = variant_count = 0;
	tag_iterator_new(&iterator, 'actv');
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		struct actor_variant_definition const *definition = actor_variant_definition_get(index);
		char const *biped_name;
		short type;
		struct variant *variant;

		if (definition->actor_reference.index == NONE || definition->unit_reference.index == NONE)
			continue;
		type = actor_definition_get(definition->actor_reference.index)->type;
		if (type != _type_combat_form && type != _type_carrier_form || variant_count == MAXIMUM_VARIANTS)
			continue;
		biped_name = tag_get_name(definition->unit_reference.index);
		if (named(biped_name, "captain"))
			continue;
		variant = &variants[variant_count++];
		variant->definition_index = index;
		variant->weapon_index = definition->ranged_combat.reference.index;
		variant->rises = type == _type_carrier_form ? _rises_carrier : named(biped_name, "elite") ? _rises_elite : _rises_human;
	}
	if (variant_count)
		platform_log("flood: %d forms for the dead of this map to rise as", variant_count);
}

/* what a biped is, by who plays it in the map, or by its name */
static struct kind const *biped_kind(long definition_index)
{
	struct tag_iterator iterator;
	struct kind *kind;
	struct tag_block const *players = &scenario_get_game_globals()->player_information;
	long index;
	short player;

	for (index = 0; index < kind_count; index++)
	{
		if (kinds[index].definition_index == definition_index)
			return &kinds[index];
	}
	kind = &kinds[kind_count < MAXIMUM_KINDS ? kind_count++ : 0];
	kind->definition_index = definition_index;
	kind->rises = rises_by_name(tag_get_name(definition_index), &kind->was_flood);
	tag_iterator_new(&iterator, 'actv');
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		struct actor_variant_definition const *definition = actor_variant_definition_get(index);

		if (definition->unit_reference.index != definition_index || definition->actor_reference.index == NONE)
			continue;
		switch (actor_definition_get(definition->actor_reference.index)->type)
		{
		case _type_marine:
		case _type_crew:
			if (!named(tag_get_name(definition_index), "captain"))
				kind->rises = _rises_human;
			break;
		case _type_elite:
		case _type_assassin:
			kind->rises = _rises_elite;
			break;
		case _type_grunt:
		case _type_jackal:
			kind->rises = _rises_carrier;
			break;
		}
	}
	/* no Spartan */
	for (player = 0; player < players->count; player++)
	{
		if (TAG_BLOCK_GET_ELEMENT(players, player, struct game_globals_player_information)->player_unit.index == definition_index)
			kind->rises = _rises_not;
	}
	return kind;
}

/* the one for what it rises as that has the weapon, or an unarmed one, or any */
static struct variant const *variant_for(char rises, long weapon_definition_index)
{
	struct variant const *best = NULL;
	short index;

	for (index = 0; index < variant_count; index++)
	{
		if (variants[index].rises != rises)
			continue;
		if (variants[index].weapon_index == weapon_definition_index)
			return &variants[index];
		if (!best || variants[index].weapon_index == NONE)
			best = &variants[index];
	}
	return best;
}

/* ---------- bodies */

static boolean allowed(void)
{
	if (!config_boolean("game.flood_infection") || network_game_is_active() && !network_game_is_splitscreen_local())
		return FALSE;
	look_at_the_map();
	return variant_count > 0;
}

static void body_point(long body_index, real_point3d *point)
{
	real_matrix4x3 const *nodes = object_get_node_matrices(body_index);

	*point = nodes[0].position;
}

/* (whether anything else could still use it is not asked) */
static boolean body_can_rise(long body_index)
{
	struct unit_datum *unit;
	struct object_datum *object = object_try_and_get(body_index);
	struct kind const *kind;

	if (!object || object->object.type != _object_type_biped)
		return FALSE;
	unit = (struct unit_datum *)object;
	if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) || TEST_FLAG(object->object.damage_flags, _body_ruined_bit) ||
		object->object.parent_object_index != NONE || TEST_FLAG(object->object.flags, _object_invisible_bit) ||
		unit->unit.feign_death_timer > 0 || unit->unit.player_index != NONE || unit->unit.swarm_actor_index != NONE)
		return FALSE;
	kind = biped_kind(object->definition_index);
	if (kind->rises == _rises_not || kind->was_flood && TEST_FLAG(object->object.damage_flags, _body_rose_bit))
		return FALSE;
	return variant_for(kind->rises, NONE) != NULL;
}

static struct claim *claim_of(long body_index)
{
	short index;

	for (index = 0; index < claim_count; index++)
	{
		if (claims[index].body_index == body_index)
			return &claims[index];
	}
	return NULL;
}

static struct claim *claim_by(long form_index)
{
	short index;

	for (index = 0; index < claim_count; index++)
	{
		if (claims[index].form_index == form_index)
			return &claims[index];
	}
	return NULL;
}

static struct claim *claim_new(long body_index, long form_index)
{
	struct claim *claim;

	if (claim_count == MAXIMUM_CLAIMS)
		return NULL;
	claim = &claims[claim_count++];
	memset(claim, 0, sizeof(*claim));
	claim->body_index = body_index;
	claim->form_index = form_index;
	claim->since = game_time_get();
	return claim;
}

static void claim_free(short index)
{
	claims[index] = claims[--claim_count];
}

/* room for one more: those that rose and live, and those on their way */
static boolean room_for_one(void)
{
	short index;

	for (index = risen_count - 1; index >= 0; index--)
	{
		struct object_datum *object = object_try_and_get(risen[index]);

		if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			risen[index] = risen[--risen_count];
	}
	return risen_count + claim_count < MIN((short)echo_tuning(_echo_tune_flood_most), MAXIMUM_RISEN);
}

static void effect_at(long object_index, char const *name, real_point3d const *point)
{
	long effect = tag_loaded('effe', name);
	real_point3d points[1];
	real_vector3d forwards[1];
	char const *names[1];

	if (effect == NONE)
		return;
	points[0] = *point;
	forwards[0] = *global_up3d;
	names[0] = "";
	effect_new_unattached_from_markers(effect, object_index, global_zero_vector3d, 1, names, points, forwards, 1.f, 1.f, NULL, NULL, FALSE);
}

/* ---------- getting up */

/* the ground beneath a point */
static void on_the_ground(real_point3d *point)
{
	struct collision_result collision;
	real_vector3d down;
	real_point3d from = *point;

	from.z += .15f;
	set_real_vector3d(&down, 0.f, 0.f, -6.f);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
		&from, &down, NONE, &collision))
		*point = collision.point;
	point->z += .01f;
}

static long weapon_beside(real_point3d const *point, char rises)
{
	struct object_iterator iterator;
	struct object_datum *object;
	real best = WEAPON_REACH * WEAPON_REACH;
	long found = NONE;
	short index;

	object_iterator_new(&iterator, FLAG(_object_type_weapon), 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real distance = distance_squared3d(point, &object->object.position);

		if (object->object.parent_object_index != NONE || distance > best || TEST_FLAG(object->object.flags, _object_invisible_bit))
			continue;
		for (index = 0; index < variant_count; index++)
		{
			if (variants[index].rises == rises && variants[index].weapon_index == object->definition_index)
			{
				best = distance;
				found = iterator.index;
				break;
			}
		}
	}
	return found;
}

static boolean body_rise(struct claim const *claim)
{
	struct object_datum *body = object_get(claim->body_index);
	struct kind const *kind = biped_kind(body->definition_index);
	boolean on_front, was_flood = kind->was_flood;
	char rises = kind->rises;
	struct object_placement_data placement;
	struct variant const *variant;
	real_vector3d facing;
	real_point3d point, burst;
	long weapon_index, unit_index, actor_index, child_index;
	struct object_datum *unit;

	body_point(claim->body_index, &point);
	burst = point;
	weapon_index = rises == _rises_carrier ? NONE : weapon_beside(&point, rises);
	variant = variant_for(rises, weapon_index == NONE ? NONE : object_get(weapon_index)->definition_index);
	ragdoll_lies(claim->body_index, &facing, &on_front);
	on_the_ground(&point);
	object_placement_data_new(&placement, actor_variant_definition_get(variant->definition_index)->unit_reference.index, NONE);
	placement.position = point;
	placement.forward = facing;
	if ((unit_index = object_new(&placement)) == NONE)
		return FALSE;
	{
		/* (out of a wall, but not up into the air because others stand there) */
		real_point3d fixed = point;

		biped_fix_position(unit_index, NONE, &point, &fixed, 1.f, TRUE, FALSE, FALSE);
		if (object_get(unit_index)->object.position.z > point.z + .25f)
			object_set_position(unit_index, &point, NULL, NULL);
	}
	actor_customize_unit(variant->definition_index, unit_index);
	/* (no encounter: a mission's script does not count it) */
	actor_index = actor_create_for_unit(FALSE, unit_index, variant->definition_index, NONE, NONE, FALSE, NONE, FALSE,
		actor_default_state_alert, actor_default_state_none, NONE, 0);
	if (actor_index == NONE)
	{
		object_delete(unit_index);
		return FALSE;
	}
	unit = object_get(unit_index);
	unit->object.body_vitality *= was_flood ? echo_tuning(_echo_tune_flood_again) : echo_tuning(_echo_tune_flood_health);
	if (was_flood)
		SET_FLAG(unit->object.damage_flags, _body_rose_bit, TRUE);
	if (rises != _rises_carrier)
		unit_port_rise(unit_index, on_front);
	if (weapon_index != NONE)
		object_delete(weapon_index);
	effect_at(unit_index, "effects\\flood bit skin explode", &burst);
	effect_at(unit_index, "effects\\blood aoe flood", &burst);
	/* the forms that are on it stay in the world */
	while ((child_index = object_get(claim->body_index)->object.first_child_object_index) != NONE &&
		object_get(child_index)->object.type == _object_type_biped)
		unit_detach_from_parent(child_index);
	object_delete(claim->body_index);
	if (risen_count < MAXIMUM_RISEN)
		risen[risen_count++] = unit_index;
	platform_log("flood: a body rises as %s", tag_get_name(variant->definition_index));
	return TRUE;
}

/* ---------- digging in */

/* the form is on the chest, and goes where the body does */
static void form_dig(struct claim *claim)
{
	struct unit_datum *form = unit_get(claim->form_index);
	real_matrix4x3 const *nodes = object_get_node_matrices(claim->body_index);
	short node = ragdoll_chest(claim->body_index);
	real_point3d point = nodes[node].position;

	claim->there = TRUE;
	claim->stage = _stage_digging;
	claim->since = game_time_get();
	if (form->object.parent_object_index != NONE)
		return;
	point.z += .05f;
	form->object.translational_velocity = *global_zero_vector3d;
	form->object.angular_velocity = *global_zero_vector3d;
	object_translate(claim->form_index, &point, NULL);
	object_attach_to_node(claim->body_index, claim->form_index, node);
	SET_FLAG(form->object.flags, _object_at_rest_bit, TRUE);
	effect_at(claim->form_index, "effects\\blood collision flood", &point);
}

static void form_gone(long form_index)
{
	struct unit_datum *form = unit_get(form_index);

	if (form->object.parent_object_index != NONE)
		unit_detach_from_parent(form_index);
	if (form->unit.swarm_actor_index != NONE)
	{
		actor_swarm_unit_died(form->unit.swarm_actor_index, form_index);
		form->unit.swarm_actor_index = NONE;
	}
	object_delete(form_index);
}

/* ---------- public code */

boolean flood_form_steers(long form_index, real_point3d const *target, real_point3d *point)
{
	struct claim *claim = claim_by(form_index);
	struct object_datum *form = object_get(form_index);
	struct object_iterator iterator;
	struct object_datum *object;
	real best = SEEK_REACH * SEEK_REACH, away;
	long found = NONE;

	if (claim)
	{
		body_point(claim->body_index, point);
		return !claim->there;
	}
	if ((game_time_get() + DATUM_INDEX_TO_ABSOLUTE_INDEX(form_index)) % LOOK_INTERVAL || !allowed() || !room_for_one())
		return FALSE;
	/* with someone to attack, only some go for the bodies, or one that is much
	nearer */
	if (target)
	{
		boolean splits = (short)((unsigned long)form_index * 2654435761u >> 20 & 127) < (short)(echo_tuning(_echo_tune_flood_split) * 1.28f);

		away = distance_squared3d(target, &form->object.position);
		best = MIN(best, splits ? best : away * .1f);
		if (away < 1.2f * 1.2f)
			return FALSE;
	}
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)object;
		real_point3d at;
		real distance;

		if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			unit->unit.time_of_death != NONE && game_time_get() - unit->unit.time_of_death < REST_TICKS)
			continue;
		distance = distance_squared3d(&form->object.position, &object->object.bounding_sphere_center);
		if (distance >= best || !body_can_rise(iterator.index) || claim_of(iterator.index))
			continue;
		body_point(iterator.index, &at);
		/* one that it can get to in a line */
		{
			struct collision_result collision;
			real_point3d from = form->object.position;
			real_vector3d there;

			from.z += .2f;
			at.z += .15f;
			vector_from_points3d(&from, &at, &there);
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &there,
				form_index, &collision))
				continue;
		}
		best = distance;
		found = iterator.index;
	}
	if (found == NONE || !claim_new(found, form_index))
		return FALSE;
	body_point(found, point);
	return TRUE;
}

boolean flood_form_digs(long form_index, long killed)
{
	struct claim *claim = claim_by(form_index);

	if (claim && claim->there)
		return TRUE;
	/* on what it has just killed: it turns at once */
	if (killed != NONE && allowed() && !claim_of(killed) && body_can_rise(killed) && room_for_one())
	{
		if (claim)
			claim_free((short)(claim - claims));
		if ((claim = claim_new(killed, form_index)) != NULL)
		{
			form_dig(claim);
			claim->quick = TRUE;
			return TRUE;
		}
	}
	return FALSE;
}

void flood_body_hit(long object_index, struct damage_data const *damage, real amount)
{
	struct object_datum *object = object_get(object_index);
	struct unit_datum *unit = (struct unit_datum *)object;
	struct damage_effect_definition const *effect;
	real wound;
	short index;

	if (TEST_FLAG(object->object.damage_flags, _body_ruined_bit) || unit->unit.feign_death_timer > 0 ||
		/* (not what killed it) */
		unit->unit.time_of_death == NONE || game_time_get() - unit->unit.time_of_death < 6)
		return;
	effect = damage_effect_definition_get(damage->definition_index);
	switch (effect->damage.category)
	{
	case _category_grenade:
	case _category_high_explosive:
		wound = damage->scale;
		break;
	case _category_melee:
		wound = .5f;
		break;
	case _category_flame:
		wound = .06f;
		break;
	default:
		return;
	}
	for (index = 0; index < MAXIMUM_WOUNDS && wounds[index].object_index != object_index; index++)
	{
	}
	if (index == MAXIMUM_WOUNDS)
	{
		index = next_wound++ % MAXIMUM_WOUNDS;
		next_wound %= MAXIMUM_WOUNDS;
		wounds[index].object_index = object_index;
		wounds[index].amount = 0.f;
	}
	wounds[index].amount += wound;
	if (wounds[index].amount >= .95f)
	{
		real_point3d point;

		SET_FLAG(object->object.damage_flags, _body_ruined_bit, TRUE);
		wounds[index].object_index = NONE;
		body_point(object_index, &point);
		if (allowed() && biped_kind(object->definition_index)->was_flood)
			effect_at(object_index, "effects\\flood bit skin explode", &point);
	}
}

void flood_update(void)
{
	static long last_time;
	short index;

	/* (a level that starts again reads no saved game) */
	if (game_time_get() < last_time)
		flood_forget();
	last_time = game_time_get();
	if (claim_count && !allowed())
		claim_count = 0;
	for (index = claim_count - 1; index >= 0; index--)
	{
		struct claim *claim = &claims[index];
		struct object_datum *form = claim->form_index == NONE ? NULL : object_try_and_get(claim->form_index);
		long ticks = game_time_get() - claim->since;
		real_point3d point;

		if (claim->form_index != NONE && (!form || TEST_FLAG(form->object.damage_flags, _object_dead_bit)) || !body_can_rise(claim->body_index))
		{
			/* the form was shot, or the body is not there to be had */
			if (form && claim->there && !TEST_FLAG(form->object.damage_flags, _object_dead_bit) && form->object.parent_object_index != NONE)
				unit_detach_from_parent(claim->form_index);
			claim_free(index);
			continue;
		}
		body_point(claim->body_index, &point);
		if (!claim->there)
		{
			if (distance_squared3d(&point, &form->object.position) < DIG_REACH * DIG_REACH)
				form_dig(claim);
			else if (ticks > WALK_TICKS || form->object.parent_object_index != NONE)
				claim_free(index);
			continue;
		}
		if (claim->stage == _stage_digging)
		{
			if (ticks % 9 == 4)
				ragdoll_twitch(claim->body_index, .5f);
			if (ticks >= (claim->quick ? 12 : (long)(echo_tuning(_echo_tune_flood_dig) * TICKS_PER_SECOND)))
			{
				effect_at(claim->form_index, "characters\\flood_infection\\body depleted", &point);
				form_gone(claim->form_index);
				claim->form_index = NONE;
				claim->stage = _stage_shaking;
				claim->since = game_time_get();
			}
			continue;
		}
		{
			boolean swells = biped_kind(object_get(claim->body_index)->definition_index)->rises == _rises_carrier;
			real seconds = echo_tuning(swells ? _echo_tune_flood_swell : _echo_tune_flood_shake) * (claim->quick ? .6f : 1.f);
			real done = PIN(ticks / MAX(seconds * TICKS_PER_SECOND, 1.f), 0.f, 1.f);

			if (ticks % 5 == 1)
				ragdoll_twitch(claim->body_index, .6f + done * .9f);
			if (swells)
				ragdoll_swell(claim->body_index, 1.f + done * done * .7f);
			if (ticks % 15 == 7)
				effect_at(claim->body_index, "effects\\blood collision flood", &point);
			if (done >= 1.f)
			{
				if (!body_rise(claim))
					SET_FLAG(object_get(claim->body_index)->object.damage_flags, _body_ruined_bit, TRUE);
				claim_free(index);
			}
		}
	}
}

void flood_forget(void)
{
	short index;

	claim_count = risen_count = 0;
	for (index = 0; index < MAXIMUM_WOUNDS; index++)
		wounds[index].object_index = NONE;
}

void flood_dispose(void)
{
	flood_forget();
	kind_count = variant_count = 0;
	looked = FALSE;
}
