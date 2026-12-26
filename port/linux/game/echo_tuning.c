/*
ECHO_TUNING.C

Echo Ops' tuning: a mod's tags\echo_ops\tuning.toml changes numbers of the
map's tags, by the tag's name, and of Echo Ops' own features. Every map's
tags are loaded with their own numbers, which are kept, so that the file can
change, or go, while the game runs. The numbers of each map loaded are written
for the editor (tools/echo_ops/tuning_editor) as echo_ops_values\<map>.json,
with a description of each, so that the editor knows only what is here.
*/

/* ---------- headers */

#include "cseries.h"
#include "cache/cache_files.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "game/game_globals.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "objects/damage_effect_definitions.h"
#include "physics/collision_model_definitions.h"
#include "units/biped_definitions.h"
#include "ai/actor_definitions.h"
#include "mods.h"
#include "../src/echo_tuning_file.h"
#include "echo_tuning.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *tag_get_name(long tag_index);
char const *cache_file_loaded_map_name(void);
void platform_log(char const *format, ...);
double config_real(char const *name);
unsigned long system_milliseconds(void);

/* ---------- constants */

enum
{
	_kind_weapon = 0,
	_kind_projectile,
	_kind_damage_effect,
	_kind_biped,
	_kind_model_collision_geometry,
	_kind_vehicle,
	_kind_actor_variant,
	_kind_globals,
	NUMBER_OF_KINDS,

	_block_none = 0,
	_block_trigger,
	_block_magazine,
	_block_player,

	_type_real = 0,
	_type_short,

	/* a weapon's two triggers and magazines */
	MAXIMUM_ELEMENTS = 2,
	CHECK_INTERVAL_MS = 500
};

/* ---------- structures */

struct tuning_field
{
	short kind, block;
	char const *section, *key, *label, *unit;
	short type;
	real scale, low, high, step;
	char const *help;
	long offset;
};

/* (actor_moving.c's) */
struct vehicle_layout
{
	byte __unknown0[0x2F8];
	real maximum_forward_speed;
	real maximum_reverse_speed;
	real speed_acceleration;
	real speed_deceleration;
};

#include "echo_tuning_fields.inl"

/* a number of a tag, and what it was */
struct tuned_value
{
	long tag_index;
	short field, element;
	void *address;
	real original;
};

/* ---------- globals */

static struct
{
	long group;
	char const *name;
} const kinds[NUMBER_OF_KINDS] =
{
	{ WEAPON_DEFINITION_TAG, "weapon" }, { PROJECTILE_DEFINITION_TAG, "projectile" }, { 'jpt!', "damage_effect" },
	{ 'bipd', "biped" }, { 'coll', "model_collision_geometry" }, { 'vehi', "vehicle" },
	{ 'actv', "actor_variant" }, { 'matg', "globals" }
};

static struct
{
	char const *section, *key, *label, *unit;
	real original, low, high, step;
	char const *help;
} const tunes[NUMBER_OF_ECHO_TUNES] =
{
	{ "Sprint", "sprint_speed", "Sprint", "x", 0.f, 1.f, 2.f, .01f, "Times the run." },
	{ "Melee lunge", "lunge_reach", "Lunges from up to", "units", 2.6f, 0.f, 8.f, .05f, "0 has no lunge." },
	{ "Melee lunge", "lunge_speed", "Speed", "units/tick", .30f, .05f, 1.f, .01f, "There are 30 ticks a second." },
	{ "Melee lunge", "lunge_angle", "Enemy within", "deg", 21.6f, 1.f, 60.f, .5f, "Of where you aim." },
	{ "Smart scope", "scope_zoom", "Zoom", "x", 1.3f, 1.f, 4.f, .05f, "For weapons without a scope." },
	{ "Ragdolls", "ragdoll_push", "Push of a hit", "x", 1.f, 0.f, 5.f, .05f, "How far shots and explosions throw a body." },
	{ "Ragdolls", "ragdoll_stiffness", "Stiffness", "", .06f, 0.f, .5f, .005f, "0 is limp." },
	{ "Crates", "crate_push", "Push of a hit", "x", 1.f, 0.f, 5.f, .05f, "How far shots, melees and explosions throw a crate." },
	{ "Flood", "flood_reach", "Sees bodies from up to", "units", 9.f, 0.f, 40.f, .5f, "How far an infection form goes for a body." },
	{ "Flood", "flood_split", "Go for bodies in a fight", "%", 40.f, 0.f, 100.f, 5.f, "How many of the forms leave the fight for a body. The others take one when there is no one to attack." },
	{ "Flood", "flood_dig", "Digs in for", "s", 1.8f, 0.f, 15.f, .1f, "Until then it can be shot off." },
	{ "Flood", "flood_shake", "Body shakes for", "s", 2.4f, 0.f, 15.f, .1f, "" },
	{ "Flood", "flood_swell", "Carrier swells for", "s", 4.f, 0.f, 20.f, .1f, "Grunts and Jackals." },
	{ "Flood", "flood_most", "Risen at once", "", 8.f, 0.f, 32.f, 1.f, "The most of them alive." },
	{ "Flood", "flood_health", "Health of a fresh one", "x", 1.f, .05f, 5.f, .05f, "Of a combat form's." },
	{ "Flood", "flood_again", "Health when raised again", "x", .5f, .05f, 5.f, .05f, "For a combat form that rises a second time." },
	{ "HUD colors", "hud_main", "Lines and shield", "color", (real)0x86BEF6, 0.f, 0.f, 0.f, "" },
	{ "HUD colors", "hud_pale", "Numbers and weapons", "color", (real)0xC4E0FF, 0.f, 0.f, 0.f, "" },
	{ "HUD colors", "hud_health", "Health", "color", (real)0x5C93F2, 0.f, 0.f, 0.f, "" },
	{ "HUD colors", "hud_overshield", "Overshield", "color", (real)0xFFD27A, 0.f, 0.f, 0.f, "" },
	{ "HUD colors", "hud_warning", "Warnings", "color", (real)0xFF5430, 0.f, 0.f, 0.f, "" },
	{ "HUD colors", "hud_amber", "Running low", "color", (real)0xFFB547, 0.f, 0.f, 0.f, "" }
};
typedef char verify_tunes[NUMBEROF(tunes) == NUMBER_OF_ECHO_TUNES ? 1 : -1];

static struct
{
	struct tuned_value *values;
	long count, room;
	unsigned long checked;
	boolean loaded;
	long unknown;
	real tuned[NUMBER_OF_ECHO_TUNES];
	boolean set[NUMBER_OF_ECHO_TUNES];
} tuning;

/* ---------- private code */

static char const *map_name(void)
{
	char const *name = cache_file_loaded_map_name(), *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "";
}

static struct tag_block const *field_block(byte const *definition, struct tuning_field const *field, long *size)
{
	switch (field->block)
	{
	case _block_trigger:
		*size = sizeof(struct weapon_trigger_definition);
		return &((struct weapon_definition const *)definition)->weapon.triggers;
	case _block_magazine:
		*size = sizeof(struct weapon_magazine_definition);
		return &((struct weapon_definition const *)definition)->weapon.magazines;
	case _block_player:
		*size = sizeof(struct game_globals_player_information);
		return &((struct game_globals const *)definition)->player_information;
	}
	return NULL;
}

/* the key with its block's element: "trigger2.rate_of_fire" */
static void field_key(struct tuning_field const *field, short element, char *key, long size)
{
	static char const *const blocks[] = { "", "trigger", "magazine", "" };

	if (blocks[field->block][0])
		snprintf(key, size, "%s%d.%s", blocks[field->block], element + 1, field->key);
	else
		snprintf(key, size, "%s", field->key);
}

static real value_get(struct tuned_value const *value)
{
	return fields[value->field].type == _type_short ? (real)*(short *)value->address : *(real *)value->address;
}

static void value_set(struct tuned_value const *value, real number)
{
	if (fields[value->field].type == _type_short)
		*(short *)value->address = (short)PIN(number + (number < 0.f ? -.5f : .5f), -32768.f, 32767.f);
	else
		*(real *)value->address = number;
}

static void value_add(long tag_index, short field, short element, void *address)
{
	struct tuned_value *value;

	if (tuning.count == tuning.room)
	{
		long room = tuning.room ? tuning.room * 2 : 4096;
		struct tuned_value *values = malloc(room * sizeof(*values));

		if (!values)
			return;
		if (tuning.values)
		{
			memcpy(values, tuning.values, tuning.count * sizeof(*values));
			free(tuning.values);
		}
		tuning.values = values;
		tuning.room = room;
	}
	value = &tuning.values[tuning.count++];
	value->tag_index = tag_index;
	value->field = field;
	value->element = element;
	value->address = address;
	value->original = value_get(value);
}

static void values_find(void)
{
	struct tag_iterator iterator;
	short kind, field, element;
	long tag_index;

	tuning.count = 0;
	for (kind = 0; kind < NUMBER_OF_KINDS; kind++)
	{
		tag_iterator_new(&iterator, kinds[kind].group);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			byte *definition = tag_get(kinds[kind].group, tag_index);

			for (field = 0; definition && field < NUMBEROF(fields); field++)
			{
				struct tag_block const *block;
				long size = 0;

				if (fields[field].kind != kind)
					continue;
				block = field_block(definition, &fields[field], &size);
				if (!block)
				{
					value_add(tag_index, field, 0, definition + fields[field].offset);
					continue;
				}
				for (element = 0; element < block->count && element < MAXIMUM_ELEMENTS; element++)
					value_add(tag_index, field, element, (byte *)block->address + element * size + fields[field].offset);
			}
		}
	}
}

/* the numbers that follow from others, as the tool makes them */
static void derive(struct tuned_value const *changed)
{
	byte *definition = tag_get(kinds[fields[changed->field].kind].group, changed->tag_index);
	char const *key = fields[changed->field].key;

	if (!strcmp(key, "shield_recharge"))
	{
		struct damage_resistance *resistance = &((struct collision_model *)definition)->resistance;

		resistance->runtime_shield_recharge_velocity =
			1.f / (MAX(resistance->shield_recharge_time, .05f) * TICKS_PER_SECOND);
	}
	else if (!strcmp(key, "spread_time"))
	{
		struct weapon_trigger_definition *trigger = TAG_BLOCK_GET_ELEMENT(
			&((struct weapon_definition *)definition)->weapon.triggers, changed->element, struct weapon_trigger_definition);

		trigger->runtime_error_acceleration_time = trigger->error_acceleration_time > 0.f ?
			1.f / (trigger->error_acceleration_time * TICKS_PER_SECOND) : 1.f;
	}
}

static void number_apply(char const *table, char const *key, double number)
{
	long index;

	if (!strcmp(table, "echo_ops"))
	{
		for (index = 0; index < NUMBER_OF_ECHO_TUNES; index++)
		{
			if (!strcmp(tunes[index].key, key))
			{
				tuning.tuned[index] = tunes[index].high > 0.f ?
					(real)PIN(number, tunes[index].low, tunes[index].high) : (real)PIN(number, 0., 16777215.);
				tuning.set[index] = TRUE;
				return;
			}
		}
		platform_log("tuning: there is no %s in echo_ops", key);
		return;
	}
	for (index = 0; index < tuning.count; index++)
	{
		struct tuned_value const *value = &tuning.values[index];
		struct tuning_field const *field = &fields[value->field];
		char const *name;
		size_t length;
		char full[64];

		if (!field->key)
			continue;
		name = tag_get_name(value->tag_index);
		length = strlen(name);
		if (strncmp(table, name, length) || table[length] != '.' || strcmp(table + length + 1, kinds[field->kind].name))
			continue;
		field_key(field, value->element, full, sizeof(full));
		if (strcmp(full, key))
			continue;
		value_set(value, (real)number / field->scale);
		derive(value);
		return;
	}
	/* (another map's, most often) */
	tuning.unknown++;
}

static void apply(void)
{
	long index;
	int count;

	for (index = 0; index < tuning.count; index++)
		value_set(&tuning.values[index], tuning.values[index].original);
	memset(tuning.set, 0, sizeof(tuning.set));
	tuning.unknown = 0;
	count = echo_tuning_file_read(map_name(), number_apply);
	if (count > 0)
		platform_log("tuning: %d numbers, %d of them not for this map", count, (int)tuning.unknown);
}

/* ---------- for the editor */

static struct
{
	char *text;
	long size, room;
} json;

static void put(char const *format, ...)
{
	va_list arguments;
	int length;

	if (json.size + 2048 > json.room)
	{
		long room = json.room ? json.room * 2 : 256 * 1024;
		char *text = malloc(room);

		if (!text)
			return;
		if (json.text)
		{
			memcpy(text, json.text, json.size);
			free(json.text);
		}
		json.text = text;
		json.room = room;
	}
	va_start(arguments, format);
	length = vsnprintf(json.text + json.size, json.room - json.size, format, arguments);
	va_end(arguments);
	if (length > 0 && length < json.room - json.size)
		json.size += length;
}

static void put_name(char const *name)
{
	char out[600];
	size_t size = 0;

	for (; *name && size + 3 < sizeof(out); name++)
	{
		if (*name == '\\' || *name == '"')
			out[size++] = '\\';
		if ((unsigned char)*name >= ' ')
			out[size++] = *name;
	}
	out[size] = 0;
	put("\"%s\"", out);
}

static void put_link(char const *link, struct tag_reference const *reference, char const *kind, boolean *first)
{
	char name[600];

	if (reference->index == NONE)
		return;
	snprintf(name, sizeof(name), "%s.%s", tag_get_name(reference->index), kind);
	put("%s[\"%s\",", *first ? "" : ",", link);
	put_name(name);
	put("]");
	*first = FALSE;
}

/* the tags that make up what the editor shows as one */
static void put_links(short kind, long tag_index)
{
	byte const *definition = tag_get(kinds[kind].group, tag_index);
	boolean first = TRUE;
	long index;

	put(",\"links\":[");
	if (kind == _kind_weapon)
	{
		struct weapon_definition const *weapon = (struct weapon_definition const *)definition;

		for (index = 0; index < weapon->weapon.triggers.count && index < MAXIMUM_ELEMENTS; index++)
		{
			put_link("projectile", &TAG_BLOCK_GET_ELEMENT(&weapon->weapon.triggers, index,
				struct weapon_trigger_definition)->projectile, "projectile", &first);
		}
		put_link("melee", &weapon->weapon.melee_attack_damage, "damage_effect", &first);
	}
	else if (kind == _kind_projectile)
	{
		struct projectile_definition const *projectile = (struct projectile_definition const *)definition;

		put_link("impact", &projectile->projectile.impact_damage, "damage_effect", &first);
		put_link("attached", &projectile->projectile.attached_detonation_damage, "damage_effect", &first);
	}
	else if (kind == _kind_biped || kind == _kind_vehicle)
		put_link("body", &((struct _object_definition const *)definition)->collision_model, "model_collision_geometry", &first);
	else if (kind == _kind_actor_variant)
		put_link("unit", &((struct actor_variant_definition const *)definition)->unit_reference, "biped", &first);
	put("]");
}

static void values_write(void)
{
	long index, tag_index = NONE;
	short kind;

	json.size = 0;
	put("{\"version\":1,\"map\":");
	put_name(map_name());
	put(",\"fields\":{");
	for (kind = 0; kind < NUMBER_OF_KINDS; kind++)
	{
		boolean first = TRUE;

		put("%s\"%s\":[", kind ? "," : "", kinds[kind].name);
		for (index = 0; index < NUMBEROF(fields); index++)
		{
			struct tuning_field const *field = &fields[index];

			if (field->kind != kind || !field->key)
				continue;
			put("%s[\"%s\",\"%s\",\"%s\",\"%s\",%g,%g,%g,\"%s\"]", first ? "" : ",\n", field->section, field->key,
				field->label, field->unit, field->low, field->high, field->step, field->help);
			first = FALSE;
		}
		put("]");
	}
	put(",\"echo_ops\":[");
	for (index = 0; index < NUMBER_OF_ECHO_TUNES; index++)
	{
		put("%s[\"%s\",\"%s\",\"%s\",\"%s\",%g,%g,%g,\"%s\"]", index ? ",\n" : "", tunes[index].section, tunes[index].key,
			tunes[index].label, tunes[index].unit, tunes[index].low, tunes[index].high, tunes[index].step, tunes[index].help);
	}
	put("]},\n\"tags\":{\"echo_ops\":{\"kind\":\"echo_ops\",\"values\":{");
	for (index = 0; index < NUMBER_OF_ECHO_TUNES; index++)
	{
		put("%s\"%s\":%.8g", index ? "," : "", tunes[index].key,
			index == _echo_tune_sprint_speed ? config_real("game.sprint_multiplier") : tunes[index].original);
	}
	put("}}");
	for (index = 0; index < tuning.count; index++)
	{
		struct tuned_value const *value = &tuning.values[index];
		struct tuning_field const *field = &fields[value->field];
		boolean first = value->tag_index != tag_index;
		char key[64];

		if (!field->key)
			continue;
		if (first)
		{
			char name[600];

			snprintf(name, sizeof(name), "%s.%s", tag_get_name(value->tag_index), kinds[field->kind].name);
			put("%s,\n", tag_index == NONE ? "" : "}}");
			put_name(name);
			put(":{\"kind\":\"%s\"", kinds[field->kind].name);
			put_links(field->kind, value->tag_index);
			put(",\"values\":{");
			tag_index = value->tag_index;
		}
		field_key(field, value->element, key, sizeof(key));
		put("%s\"%s\":%.6g", first ? "" : ",", key, value->original == value->original && fabs(value->original) < 1e9 ? value->original * field->scale : 0.f);
	}
	put("%s}}\n", tag_index == NONE ? "" : "}}");
	if (json.text)
	{
		echo_tuning_values_write(map_name(), json.text, json.size);
		free(json.text);
	}
	memset(&json, 0, sizeof(json));
}

/* ---------- public code */

real echo_tuning(short tune)
{
	return tuning.set[tune] ? tuning.tuned[tune] :
		tune == _echo_tune_sprint_speed ? (real)config_real("game.sprint_multiplier") : tunes[tune].original;
}

void echo_tuning_tags_loaded(void)
{
	tuning.loaded = FALSE;
	if (!port_mods_played())
	{
		memset(tuning.set, 0, sizeof(tuning.set));
		return;
	}
	values_find();
	tuning.loaded = TRUE;
	/* (the menus' map has next to nothing) */
	if (tag_loaded('matg', "globals\\globals") != NONE)
		values_write();
	apply();
}

void echo_tuning_tags_unloaded(void)
{
	/* (the tags may be gone) */
	tuning.loaded = FALSE;
	tuning.count = 0;
}

void echo_tuning_update(void)
{
	unsigned long now = system_milliseconds();

	if (!tuning.loaded || now - tuning.checked < CHECK_INTERVAL_MS)
		return;
	tuning.checked = now;
	if (echo_tuning_file_changed(map_name()))
		apply();
}
