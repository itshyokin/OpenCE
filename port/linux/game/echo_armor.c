/*
ECHO_ARMOR.C

Echo Ops' armor. A mod holds the pieces: a .gbxmodel each, in
tags\characters\echo_ops\armor\<slot>\<set>.gbxmodel, on the bones of the
player's own model, and the first-person ones in ...\armor\hands\<slot>. The
pieces chosen (config.toml's [armor]) are made into one model
(mod_models_assemble), which is a tag of its own added to the map's, as are
the shaders that the pieces name: each a copy of one of the map's, with its
look from its material (echo_materials.c). Units that local players are, and
have been, are drawn with it instead of the model that the map gives them.

Only what is drawn changes. The nodes, hit volumes, markers and animations are
the map's, so a level's player needs the bones that the pieces are for;
others' keep their look. Halo's own Spartan, the campaign's and its
cinematics' Chief, has other bones: the armor's nodes are put on them as it is
drawn (echo_armor_nodes).

Other models, the weapons above all, are simpler: a file in
tags\echo_ops\models, by the path of the map's model, is drawn instead of it.
It has the same bones, and its shaders are the map's, or materials.

The menu's preview is a view of its own, drawn over the finished frame.
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "cache/cache_files.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "objects/objects.h"
#include "units/units.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "model_geometry_types.h"
#include "mods.h"
#include "shaders/shader_texture_animation.h"
#include "echo_armor.h"
#include "echo_materials.h"
#include "echo_material.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

char *tag_get_name(long tag_index);
char const *cache_file_loaded_map_name(void);
void *cache_files_tag_instances(long *count);
void cache_files_set_tag_instances(void *instances, long count);
const char *config_string(const char *name);
int config_write(const char *name, const char *value);
long halo_screen_width(void);
long halo_screen_ui_offset_current(void);
void platform_log(const char *format, ...);
void rasterizer_window_clear_depth(void);

/* ---------- constants */

#define SHADER_GROUP_TAG 'soso'
#define ARMOR_FOLDER "characters\\echo_ops\\armor\\"
#define MODELS_FOLDER "echo_ops\\models\\"
#define UNDERSUIT "undersuit\\techsuit"
#define DEFAULT_SET "mjolnir"
/* a woman's pieces are in a folder of their own; the helmets are for all */
#define FEMALE_FOLDER "female\\"
#define BODY_SETTING "armor.body"
/* the Chief's helmet in his hand, at the campaign's end */
#define HELMET_PROP "scenery\\cyborg_helmet\\cyborg_helmet"
/* the suit under the armor: the Chief's own look, and the one that the
player's colors paint, which goes with any other chest */
#define CHIEF_SUIT_SHADER "characters\\echo_ops\\chief\\shaders\\techsuit"
#define PAINTED_SUIT_SHADER "characters\\echo_ops\\armor\\spartan_techsuit"

enum
{
	_slot_helmet = 0,
	_slot_shoulder_left,
	_slot_shoulder_right,
	_slot_chest,
	_slot_arms,
	_slot_legs,
	NUMBER_OF_SLOTS,

	MAXIMUM_SETS = 128,
	MAXIMUM_SET_NAME = 40,
	/* (every piece's that the menu shows pictures of) */
	MAXIMUM_ARMOR_SHADERS = 320,
	/* the menu's pictures of pieces: a screen of them, and the next rows */
	NUMBER_OF_PICTURES = 20,
	PICTURES_MADE_PER_FRAME = 2,
	/* the shaders, the body, the hands and the pictures' */
	NUMBER_OF_ARMOR_TAGS = MAXIMUM_ARMOR_SHADERS + 3 + NUMBER_OF_PICTURES,
	/* (after the shaders) */
	OWN_BODY_TAG = MAXIMUM_ARMOR_SHADERS + 2 + NUMBER_OF_PICTURES,
	/* (those that a model is drawn with: the lights' is off) */
	NUMBER_OF_COLORS = 4,
	_color_lights = 3,
	_color_techsuit,
	NUMBER_OF_COLOR_CHOICES,
	/* models made before, that a frame may still draw from */
	NUMBER_OF_OLD_MODELS = 2 * NUMBER_OF_PICTURES,
	/* the units that local players are and were last, whose bodies lie about */
	NUMBER_OF_LOOKS = 16,

	_body_male = 0,
	_body_female,
	NUMBER_OF_BODIES,

	/* a model shader's flag, as rasterizer_xbox_shadows.c has it */
	_shader_model_not_alpha_tested_bit = 2,

	/* poses made for this frame and the last few */
	_stance_armed = 0,
	_stance_armor,
	NUMBER_OF_STANCES,

	NUMBER_OF_POSES = 64,
	NUMBER_OF_ARMOR_NODES = 59,
	NUMBER_OF_CAMPAIGN_NODES = 19
};

/* the sets that the menu offers, in its order, by their files' names (the
Chief's own, "chief", is to be unlocked one day) */
static struct
{
	char const *name, *shown;
} const offered_sets[] =
{
	{ DEFAULT_SET, "MARK VI" }, { "mark_v", "MARK V" }, { "spartan_iv", "RECRUIT" }, { "air_assault", "AIR ASSAULT" },
	{ "eva", "EVA" }, { "odst", "ODST" }, { "scout", "SCOUT" }
};

static char const *const slot_names[NUMBER_OF_SLOTS] =
{
	"helmet", "shoulder_left", "shoulder_right", "chest", "arms", "legs"
};
static char const *const slot_settings[NUMBER_OF_SLOTS] =
{
	/* (the forearms and the legs are the default's, for now) */
	"armor.helmet", "armor.shoulder_left", "armor.shoulder_right", "armor.chest", NULL, NULL
};
static char const *const color_settings[NUMBER_OF_COLOR_CHOICES] =
{
	"armor.primary_color", "armor.secondary_color", "armor.visor_color", NULL, "armor.techsuit_color"
};
static char const *const row_labels[NUMBER_OF_ECHO_ARMOR_ROWS] =
{
	"BODY", "HELMET", "LEFT SHOULDER", "RIGHT SHOULDER", "CHEST", "PRIMARY COLOR", "SECONDARY COLOR",
	"VISOR COLOR", "TECHSUIT COLOR"
};

struct armor_color
{
	char const *name;
	unsigned long rgb;
};

/* (the first of each is what config.toml starts with) */
static struct armor_color const paints[] =
{
	{ "MJOLNIR GREEN", 0x5E6B45 }, { "STEEL", 0x6E7564 }, { "SILVER", 0xA3A8AC }, { "WHITE", 0xE4E4DE },
	{ "GREY", 0x4D4D4D }, { "BLACK", 0x1E1F21 }, { "RED", 0x8E1B16 }, { "CRIMSON", 0x5A0F14 },
	{ "RUST", 0x7B3A1B }, { "ORANGE", 0xC2601A }, { "GOLD", 0xB98A1E }, { "YELLOW", 0xD9C130 },
	{ "SAND", 0xA79469 }, { "TAN", 0x7E6A48 }, { "BROWN", 0x4C3524 }, { "OLIVE", 0x55561F },
	{ "GREEN", 0x2F6B2B }, { "FOREST", 0x213D22 }, { "MINT", 0x7FB899 }, { "TEAL", 0x1C6A6B },
	{ "CYAN", 0x37A6BE }, { "ICE", 0xA9C9DB }, { "BLUE", 0x1F4C96 }, { "COBALT", 0x24365F },
	{ "NAVY", 0x131D3A }, { "VIOLET", 0x5B3A8C }, { "PURPLE", 0x3A1E54 }, { "MAGENTA", 0x96286F },
	{ "PINK", 0xCF7FA0 }
};
static struct armor_color const visors[] =
{
	{ "GOLD", 0xF0A438 }, { "ORANGE", 0xF06A1E }, { "RED", 0xD9281C }, { "PINK", 0xE86FB0 },
	{ "VIOLET", 0x8A4FE0 }, { "BLUE", 0x2F78E8 }, { "CYAN", 0x35C8E0 }, { "GREEN", 0x3FBF4A },
	{ "SILVER", 0xD8DCE0 }, { "BLACK", 0x3A3C40 }
};
/* the techsuit's own black, which its panels are without a color */
static struct armor_color const no_color = { "NONE", 0x17181A };

/* ---------- structures */

/* an entry of the map's table of tags (menu_tags.c) */
struct cache_file_tag_instance
{
	long group_tag;
	long parent_group_tags[2];
	long tag_index;
	char *name;
	void *base_address;
	unsigned long unused[2];
};

/* a model shader's tag, as rasterizer_xbox_models.c has it, up to what is
changed in a copy */
struct armor_shader
{
	byte shader[0x28];
	word flags;
	byte reserved2A[0x42];
	word self_illumination_flags;
	short pad46;
	short self_illumination_color_source;
	short self_illumination_animation_function;
	real self_illumination_animation_period;
	real_rgb_color self_illumination_lower_bound;
	real_rgb_color self_illumination_upper_bound;
	byte reserved68[0xC];
	real map_u_scale;
	real map_v_scale;
	struct tag_reference base_map;
	byte reserved8C[8];
	struct tag_reference multipurpose_map;
	byte reservedA4[8];
	short detail_function;
	short detail_mask;
	real detail_map_scale;
	struct tag_reference detail_map;
	real detail_map_v_scale;
	byte reservedC8[0xC];
	struct shader_texture_animation texture_animation;
	byte reserved10C[0x100 - 0xC - 0x38];
};
typedef char verify_armor_shader_base_map[
	offsetof(struct armor_shader, base_map) == 0x28 + 0x7C ? 1 : -1];

struct armor_set
{
	char name[MAXIMUM_SET_NAME];
	/* each slot's file, and the first-person one (NONE: it has none) */
	long files[NUMBER_OF_BODIES][NUMBER_OF_SLOTS];
	long hands[NUMBER_OF_SLOTS];
};

/* a node of the armor's on the bones of Halo's own Spartan */
struct armor_bone
{
	char const *name;
	short first, second; /* (NONE: the first alone) */
	real weight; /* the first's */
	real places[2][12];
};
#include "echo_armor_bones.inl"
typedef char verify_armor_bones[NUMBEROF(armor_bones) == NUMBER_OF_ARMOR_NODES ? 1 : -1];

/* (the bones that armor_bones counts) */
static char const *const campaign_nodes[NUMBER_OF_CAMPAIGN_NODES] =
{
	"bip01 pelvis", "bip01 l thigh", "bip01 r thigh", "bip01 spine", "bip01 l calf", "bip01 r calf",
	"bip01 spine1", "bip01 l clavicle", "bip01 l foot", "bip01 neck", "bip01 r clavicle", "bip01 r foot",
	"bip01 head", "bip01 l upperarm", "bip01 r upperarm", "bip01 l forearm", "bip01 r forearm",
	"bip01 l hand", "bip01 r hand"
};

/* ---------- globals */

static struct
{
	struct armor_set sets[MAXIMUM_SETS];
	short set_count;
	unsigned long scans;
	long undersuits[NUMBER_OF_BODIES], hands_undersuit, pose;
	/* how the menus' Spartan stands: holding the rifle, and showing the armor */
	long rifle, stances[NUMBER_OF_STANCES];

	/* the map's table of tags, and the one with ours after it */
	struct cache_file_tag_instance *original, *table;
	long original_count;
	long first_tag; /* the shaders', then the body's and the hands' */
	struct armor_shader shaders[MAXIMUM_ARMOR_SHADERS];
	char shader_names[MAXIMUM_ARMOR_SHADERS][128];
	short shader_count;
	struct model body_tag, hands_tag, own_body_tag, picture_tags[NUMBER_OF_PICTURES];
	/* a piece's model of its own each, and the nodes that they share */
	struct
	{
		long file;
		struct model *model;
		unsigned long used;
	} pictures[NUMBER_OF_PICTURES];
	struct model *skeleton;

	long base_model; /* the map's own of these bones, NONE for none */
	long base_hands; /* and its first-person hands, once drawn */
	/* Halo's own Spartan of this map, whose bones the armor is put on */
	long campaign_model;
	long helmet_model; /* and the helmet that he takes off */
	real_matrix4x3 poses[NUMBER_OF_POSES][NUMBER_OF_ARMOR_NODES];
	short poses_next;
	struct model *body, *hands;
	/* what a player sees of its own body: the suit, the chest and the legs */
	struct model *own_body;
	struct model *old[NUMBER_OF_OLD_MODELS];
	short old_next;
	boolean stale; /* chosen again since they were made */

	long units[NUMBER_OF_LOOKS];
	short units_next;
	real_rgb_color colors[NUMBER_OF_COLORS];
	real_rgb_color team_colors[NUMBER_OF_COLORS];

	/* what the menu tries on, a row's choice (the row + 1: 0 for none) */
	short tried_row, tried_choice;

	struct
	{
		boolean wanted;
		short row, x, y, width, height;
		/* what is looked at: how high, and how much of it is seen */
		real height_seen, extent;
		unsigned long time;
		real turn;
		/* the player's own, over the row's */
		real turned, closer, raised;
		short row_seen;
		boolean armed;
	} preview;
	/* the pictures that the menu wants drawn in this frame */
	struct
	{
		long file;
		short slot;
		boolean focused;
		rectangle2d bounds;
	} wanted[NUMBER_OF_PICTURES];
	short wanted_count;
} armor = { { { { 0 } } } };

/* ---------- the pieces that there are */

static short offered_order(
	char const *name)
{
	short index;

	for (index = 0; index < NUMBEROF(offered_sets); index++)
	{
		if (!csstrcasecmp(offered_sets[index].name, name))
			return index;
	}
	return NONE;
}

static struct armor_set *set_named(
	char const *name,
	boolean add)
{
	struct armor_set *set;
	short index, order;

	for (index = 0; index < armor.set_count; index++)
	{
		if (!csstrcasecmp(armor.sets[index].name, name))
			return &armor.sets[index];
	}
	if (!add || armor.set_count == MAXIMUM_SETS || strlen(name) >= MAXIMUM_SET_NAME)
		return NULL;
	order = offered_order(name);
	if (order == NONE)
		return NULL;
	for (index = armor.set_count; index > 0 && offered_order(armor.sets[index - 1].name) > order; index--)
		armor.sets[index] = armor.sets[index - 1];
	set = &armor.sets[index];
	memset(set, 0xFF, sizeof(*set)); /* (every file NONE) */
	strcpy(set->name, name);
	armor.set_count++;
	return set;
}

static void model_retire(
	struct model *model)
{
	if (!model)
		return;
	if (armor.old[armor.old_next])
		mod_models_assembled_free(armor.old[armor.old_next]);
	armor.old[armor.old_next] = model;
	armor.old_next = (short)((armor.old_next + 1) % NUMBER_OF_OLD_MODELS);
}

/* the file's slot and set, from its path in the armor's folder */
static boolean piece_path(
	char const *path,
	short *slot,
	char *name)
{
	char const *slash = strchr(path, '\\'), *dot = strrchr(path, '.');
	short index;

	if (!slash || !dot || strcmp(dot, ".gbxmodel") || strchr(slash + 1, '\\') || dot - slash - 1 >= MAXIMUM_SET_NAME)
		return FALSE;
	for (index = 0; index < NUMBER_OF_SLOTS; index++)
	{
		if (strlen(slot_names[index]) == (size_t)(slash - path) && !strncmp(slot_names[index], path, slash - path))
		{
			memcpy(name, slash + 1, dot - slash - 1);
			name[dot - slash - 1] = 0;
			*slot = index;
			return TRUE;
		}
	}
	return FALSE;
}

static void pieces_find(
	void)
{
	char const *map = cache_file_loaded_map_name();
	size_t skip = strlen(ARMOR_FOLDER);
	long file = NONE;
	short index;

	if (armor.scans == port_mods_scans() && armor.set_count)
		return;
	armor.scans = port_mods_scans();
	armor.set_count = 0;
	/* (a file's index is another's now) */
	for (index = 0; index < NUMBER_OF_PICTURES; index++)
	{
		model_retire(armor.pictures[index].model);
		armor.pictures[index].model = NULL;
	}
	map = map && strrchr(map, '\\') ? strrchr(map, '\\') + 1 : map ? map : "";
	while ((file = port_mods_file_next(ARMOR_FOLDER, file, map)) >= 0)
	{
		char const *path = port_mods_file_key(file) + skip;
		boolean hands = !strncmp(path, "hands\\", 6);
		size_t female = !strncmp(path, FEMALE_FOLDER, strlen(FEMALE_FOLDER)) ? strlen(FEMALE_FOLDER) : 0;
		char name[MAXIMUM_SET_NAME];
		short slot;

		if (piece_path(hands ? path + 6 : path + female, &slot, name))
		{
			struct armor_set *set = set_named(name, TRUE);

			if (set)
			{
				if (hands)
					set->hands[slot] = file;
				else
					set->files[female ? _body_female : _body_male][slot] = file;
			}
		}
	}
	armor.undersuits[_body_male] = port_mods_file_find(ARMOR_FOLDER UNDERSUIT ".gbxmodel", map);
	armor.undersuits[_body_female] = port_mods_file_find(ARMOR_FOLDER FEMALE_FOLDER UNDERSUIT ".gbxmodel", map);
	armor.hands_undersuit = port_mods_file_find(ARMOR_FOLDER "hands\\" UNDERSUIT ".gbxmodel", map);
	armor.pose = port_mods_file_find(ARMOR_FOLDER "pose.gbxmodel", map);
	armor.rifle = port_mods_file_find(ARMOR_FOLDER "rifle\\assault_rifle.gbxmodel", map);
	armor.stances[_stance_armed] = port_mods_file_find(ARMOR_FOLDER "menu.pose", map);
	armor.stances[_stance_armor] = port_mods_file_find(ARMOR_FOLDER "spartan.pose", map);
	if (armor.undersuits[_body_male] < 0)
		armor.set_count = 0;
}

static short body_chosen(
	void)
{
	return armor.undersuits[_body_female] >= 0 && !csstrcasecmp(config_string(BODY_SETTING), "female") ?
		_body_female : _body_male;
}

/* a set's piece for the body chosen, NONE for none */
static long set_piece(
	struct armor_set const *set,
	short slot)
{
	return set->files[slot == _slot_helmet ? _body_male : body_chosen()][slot];
}

static short slot_row(
	short slot)
{
	return slot <= _slot_chest ? (short)(_echo_armor_row_helmet + slot) : NONE;
}

/* the sets that have a piece for the slot, in their order */
static struct armor_set *slot_choice(
	short slot,
	short choice)
{
	short index;

	for (index = 0; index < armor.set_count; index++)
	{
		if (set_piece(&armor.sets[index], slot) != NONE && !choice--)
			return &armor.sets[index];
	}
	return NULL;
}

/* the set chosen for a slot: one that has the piece, the default else */
static struct armor_set *slot_set(
	short slot)
{
	struct armor_set *set = NULL;
	short index;

	if (armor.tried_row && slot_row(slot) == armor.tried_row - 1)
		set = slot_choice(slot, armor.tried_choice);
	if (!set)
		set = set_named(slot_settings[slot] ? config_string(slot_settings[slot]) : DEFAULT_SET, FALSE);

	if (set && set_piece(set, slot) != NONE)
		return set;
	for (index = 0; index < armor.set_count; index++)
	{
		if (set_piece(&armor.sets[index], slot) != NONE)
			return &armor.sets[index];
	}
	return NULL;
}

/* ---------- colors */

static short color_count(
	short color)
{
	return color == _color_techsuit ? NUMBEROF(paints) + 1 : color == 2 ? NUMBEROF(visors) : NUMBEROF(paints);
}

static struct armor_color const *color_choice(
	short color,
	short choice)
{
	if (color == _color_techsuit)
		return choice ? &paints[choice - 1] : &no_color;
	return color == 2 ? &visors[choice] : &paints[choice];
}

static unsigned long color_chosen(
	short color)
{
	char const *text;
	char *end;
	unsigned long rgb;

	if (!color_settings[color])
		return 0;
	if (armor.tried_row == _echo_armor_row_primary + (color == _color_techsuit ? 3 : color) + 1)
		return color_choice(color, armor.tried_choice)->rgb;
	text = config_string(color_settings[color]);
	if (*text == '#')
		text++;
	rgb = strtoul(text, &end, 16);
	return end - text == 6 && !*end ? rgb : color_choice(color, 0)->rgb;
}

static void colors_read(
	void)
{
	real_rgb_color colors[NUMBER_OF_COLOR_CHOICES];
	short index;

	for (index = 0; index < NUMBER_OF_COLOR_CHOICES; index++)
	{
		unsigned long rgb = color_chosen(index);

		colors[index].red = (rgb >> 16 & 255) / 255.f;
		colors[index].green = (rgb >> 8 & 255) / 255.f;
		colors[index].blue = (rgb & 255) / 255.f;
	}
	memcpy(armor.colors, colors, sizeof(armor.colors));
	echo_material_suit_color(&colors[_color_techsuit].red);
}

/* ---------- the models */

/* the tag of the shader of a name, made the first time */
static long shader_tag(
	char const *name)
{
	struct armor_shader *shader;
	short index;

	if (!strcmp(name, CHIEF_SUIT_SHADER) && port_mods_file_find(PAINTED_SUIT_SHADER ".material.toml", "") >= 0)
		name = PAINTED_SUIT_SHADER;
	for (index = 0; index < armor.shader_count; index++)
	{
		if (!strcmp(armor.shader_names[index], name))
			return armor.table[armor.first_tag + index].tag_index;
	}
	if (armor.shader_count == MAXIMUM_ARMOR_SHADERS || strlen(name) >= sizeof(armor.shader_names[0]))
		return NONE;
	index = armor.shader_count++;
	strcpy(armor.shader_names[index], name);
	/* (it drew with another material, if the tag was another's) */
	shader = &armor.shaders[index];
	echo_materials_shader_changed(shader);
	return armor.table[armor.first_tag + index].tag_index;
}

static void models_make(
	void)
{
	struct model const *base = armor.base_model != NONE ? model_definition_get(armor.base_model) : NULL;
	long body[NUMBER_OF_SLOTS + 1], hands[NUMBER_OF_SLOTS + 1];
	long body_count = 0, hands_count = 0;
	char const *reason = NULL;
	short slot;
	struct model *made;

	armor.stale = FALSE;
	pieces_find();
	if (!armor.table || !armor.set_count)
		return;
	colors_read();
	body[body_count++] = armor.undersuits[body_chosen()];
	if (armor.hands_undersuit >= 0)
		hands[hands_count++] = armor.hands_undersuit;
	for (slot = 0; slot < NUMBER_OF_SLOTS; slot++)
	{
		struct armor_set const *set = slot_set(slot);

		if (set)
			body[body_count++] = set_piece(set, slot);
		/* (a shoulder's would stand before the eye) */
		if (set && slot == _slot_arms && hands_count && set->hands[slot] != NONE)
			hands[hands_count++] = set->hands[slot];
	}
	/* (every shader has a tag of its own from its first use on) */
	if (!armor.skeleton)
		armor.skeleton = mod_models_assemble(base, &armor.undersuits[_body_male], 1, shader_tag, &reason);
	made = mod_models_assemble(base, body, body_count, shader_tag, &reason);
	if (!made)
	{
		platform_log("armor: the pieces chosen could not be put together: %s", reason);
		return;
	}
	model_retire(armor.body);
	armor.body = made;
	armor.body_tag = *made;
	{
		long own[3], own_count = 0;

		own[own_count++] = body[0];
		if (slot_set(_slot_chest))
			own[own_count++] = set_piece(slot_set(_slot_chest), _slot_chest);
		if (slot_set(_slot_legs))
			own[own_count++] = set_piece(slot_set(_slot_legs), _slot_legs);
		made = mod_models_assemble(base, own, own_count, shader_tag, &reason);
		if (made)
		{
			model_retire(armor.own_body);
			armor.own_body = made;
			armor.own_body_tag = *made;
		}
	}
	/* (the hands are the map's own, by their nodes, once they are seen) */
	if (hands_count && armor.base_hands != NONE)
	{
		made = mod_models_assemble(model_definition_get(armor.base_hands), hands, hands_count, shader_tag, &reason);
		if (!made)
			platform_log("armor: the first-person pieces could not be put together: %s", reason);
		else
		{
			model_retire(armor.hands);
			armor.hands = made;
			armor.hands_tag = *made;
		}
	}
}

/* a map's own shader of the name, else a material's */
static long other_shader_tag(
	char const *name)
{
	static long const groups[] = { SHADER_GROUP_TAG, 'schi', 'scex', 'sotr', 'sgla', 'smet', 'senv', 'spla', 'swat' };
	size_t index;

	for (index = 0; index < NUMBEROF(groups); index++)
	{
		long tag_index = tag_loaded(groups[index], name);

		if (tag_index != NONE)
			return tag_index;
	}
	return strncmp(name, "characters\\echo_ops\\", 20) ? NONE : shader_tag(name);
}

/* the models of the map that a mod has others for: the entry in our copy of
the table has the other, for all that draws it */
static void others_make(
	void)
{
	char const *map = cache_file_loaded_map_name();
	long index;

	map = map && strrchr(map, '\\') ? strrchr(map, '\\') + 1 : map ? map : "";
	if (port_mods_file_next(MODELS_FOLDER, NONE, map) < 0)
		return;
	for (index = 0; index < armor.original_count; index++)
	{
		struct cache_file_tag_instance *instance = &armor.table[index];
		char path[256];
		char const *reason = NULL;
		struct model *made;
		long file;

		if (instance->group_tag != MODELS_GROUP_TAG || !instance->name || !instance->base_address ||
			strlen(instance->name) + sizeof(MODELS_FOLDER ".gbxmodel") > sizeof(path))
			continue;
		sprintf(path, MODELS_FOLDER "%s.gbxmodel", instance->name);
		if ((file = port_mods_file_find(path, map)) < 0)
			continue;
		made = mod_models_assemble(instance->base_address, &file, 1, other_shader_tag, &reason);
		if (made)
			instance->base_address = made;
		platform_log("models: %s %s%s", instance->name, made ? "is the mod's" : "stays the map's: ",
			made ? "" : reason);
	}
}

/* ---------- the map's tags */

static void tag_set(
	long index,
	long group_tag,
	char *name,
	void *definition)
{
	struct cache_file_tag_instance *instance = &armor.table[index];
	long salt = 0, other;

	for (other = 0; other < armor.original_count; other++)
		salt = MAX(salt, (long)((unsigned long)armor.table[other].tag_index >> 16));
	memset(instance, 0, sizeof(*instance));
	instance->group_tag = group_tag;
	instance->parent_group_tags[0] = group_tag == SHADER_GROUP_TAG ? 'shdr' : NONE;
	instance->parent_group_tags[1] = NONE;
	instance->tag_index = (salt + 1 + index - armor.original_count) << 16 | index;
	instance->name = name;
	instance->base_address = definition;
}

/* Halo's own Spartan, which the campaign's levels and their cinematics have
(others, like the marines, have the same bones' names) */
static boolean campaign_model_is(
	long model_index)
{
	struct model const *model = model_definition_get(model_index);
	long index;

	if (model->nodes.count != NUMBER_OF_CAMPAIGN_NODES ||
		strncmp(tag_get_name(model_index), "characters\\cyborg", 17))
		return FALSE;
	for (index = 0; index < NUMBER_OF_CAMPAIGN_NODES; index++)
	{
		if (csstrcasecmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name, campaign_nodes[index]))
			return FALSE;
	}
	return TRUE;
}

void echo_armor_tags_loaded(
	void)
{
	struct tag_iterator iterator;
	struct armor_shader const *template_shader = NULL;
	long index;

	armor.body = armor.own_body = armor.hands = armor.skeleton = NULL;
	memset(armor.old, 0, sizeof(armor.old));
	memset(armor.pictures, 0, sizeof(armor.pictures));
	armor.table = NULL;
	armor.shader_count = 0;
	armor.base_model = armor.base_hands = armor.campaign_model = armor.helmet_model = NONE;
	for (index = 0; index < NUMBER_OF_LOOKS; index++)
		armor.units[index] = NONE;
	armor.scans = (unsigned long)-1;
	if (!port_mods_played())
		return;
	pieces_find();
	if (!armor.set_count)
		return;
	/* the map's model of these bones, and the look that the shaders start
	from (its reflection above all): that model's, else any of the map's */
	tag_iterator_new(&iterator, MODELS_GROUP_TAG);
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		if (armor.base_model == NONE && mod_models_nodes_are(model_definition_get(index), armor.undersuits[_body_male]))
			armor.base_model = index;
		if (armor.campaign_model == NONE && campaign_model_is(index))
			armor.campaign_model = index;
		if (!strcmp(tag_get_name(index), HELMET_PROP) && model_definition_get(index)->nodes.count == 1)
			armor.helmet_model = index;
	}
	if (armor.base_model != NONE || armor.campaign_model != NONE)
	{
		struct model const *model =
			model_definition_get(armor.base_model != NONE ? armor.base_model : armor.campaign_model);

		for (index = 0; !template_shader && index < model->shaders.count; index++)
		{
			struct model_shader_reference const *reference = TAG_BLOCK_GET_ELEMENT(&model->shaders, index,
				struct model_shader_reference);

			if (reference->shader.index != NONE && reference->shader.group_tag == SHADER_GROUP_TAG)
				template_shader = tag_get(SHADER_GROUP_TAG, reference->shader.index);
		}
	}
	if (!template_shader)
	{
		tag_iterator_new(&iterator, SHADER_GROUP_TAG);
		if ((index = tag_iterator_next(&iterator)) != NONE)
			template_shader = tag_get(SHADER_GROUP_TAG, index);
	}
	if (!template_shader)
	{
		platform_log("armor: this map has no model shader to start from");
		return;
	}
	armor.original = cache_files_tag_instances(&armor.original_count);
	if (!armor.original || armor.original_count > UNSIGNED_SHORT_MAX - NUMBER_OF_ARMOR_TAGS ||
		!(armor.table = malloc((armor.original_count + NUMBER_OF_ARMOR_TAGS) * sizeof(*armor.table))))
		return;
	memcpy(armor.table, armor.original, armor.original_count * sizeof(*armor.table));
	armor.first_tag = armor.original_count;
	for (index = 0; index < MAXIMUM_ARMOR_SHADERS; index++)
	{
		struct armor_shader *shader = &armor.shaders[index];

		/* (the size of the group's tag: what follows stays 0) */
		memset(shader, 0, sizeof(*shader));
		memcpy(shader, template_shader, 0x1B8);
		/* (no pictures of its own, and no glow: the material's) */
		shader->base_map.index = shader->multipurpose_map.index = shader->detail_map.index = NONE;
		memset(&shader->self_illumination_lower_bound, 0, sizeof(real_rgb_color));
		memset(&shader->self_illumination_upper_bound, 0, sizeof(real_rgb_color));
		shader->self_illumination_color_source = 0;
		shader->map_u_scale = shader->map_v_scale = 1.f;
		/* (nor the way its texture moves: the menus' first shader is the
		ring's, which slides around once in four minutes) */
		memset(&shader->texture_animation, 0, sizeof(shader->texture_animation));
		/* (a shadow would find no picture's alpha, and be empty) */
		shader->flags |= FLAG(_shader_model_not_alpha_tested_bit);
		strcpy(armor.shader_names[index], "echo_armor");
		tag_set(armor.first_tag + index, SHADER_GROUP_TAG, armor.shader_names[index], shader);
	}
	/* (a model of no parts until the pieces are together) */
	memset(&armor.body_tag, 0, sizeof(armor.body_tag));
	memset(&armor.hands_tag, 0, sizeof(armor.hands_tag));
	tag_set(armor.first_tag + MAXIMUM_ARMOR_SHADERS, MODELS_GROUP_TAG, "echo_ops\\armor", &armor.body_tag);
	tag_set(armor.first_tag + MAXIMUM_ARMOR_SHADERS + 1, MODELS_GROUP_TAG, "echo_ops\\armor hands", &armor.hands_tag);
	memset(&armor.own_body_tag, 0, sizeof(armor.own_body_tag));
	tag_set(armor.first_tag + OWN_BODY_TAG, MODELS_GROUP_TAG, "echo_ops\\armor own body", &armor.own_body_tag);
	memset(armor.picture_tags, 0, sizeof(armor.picture_tags));
	for (index = 0; index < NUMBER_OF_PICTURES; index++)
	{
		tag_set(armor.first_tag + MAXIMUM_ARMOR_SHADERS + 2 + index, MODELS_GROUP_TAG, "echo_ops\\armor picture",
			&armor.picture_tags[index]);
	}
	cache_files_set_tag_instances(armor.table, armor.original_count + NUMBER_OF_ARMOR_TAGS);
	models_make();
	others_make();
	platform_log("armor: %d sets; this map's player %s", (int)armor.set_count,
		armor.base_model != NONE ? tag_get_name(armor.base_model) :
		armor.campaign_model != NONE ? tag_get_name(armor.campaign_model) : "has other bones");
}

/* (after mod_models_tags_unloaded, which frees every model) */
void echo_armor_tags_unloaded(
	void)
{
	if (armor.table)
	{
		long count;

		if (cache_files_tag_instances(&count) == armor.table)
			cache_files_set_tag_instances(armor.original, armor.original_count);
		free(armor.table);
	}
	armor.table = armor.original = NULL;
	armor.body = armor.own_body = armor.hands = armor.skeleton = NULL;
	memset(armor.old, 0, sizeof(armor.old));
	memset(armor.pictures, 0, sizeof(armor.pictures));
	armor.base_model = armor.campaign_model = armor.helmet_model = NONE;
}

/* ---------- who wears it */

/* (a body keeps its armor when its player has another. In the campaign,
Halo's own Spartan is always the Chief, in its cinematics too, where he is no
player's unit) */
static boolean worn(
	long object_index)
{
	short index;

	if (!armor.body || (armor.base_model == NONE && armor.campaign_model == NONE) || object_index == NONE)
		return FALSE;
	if (armor.stale)
		models_make();
	for (index = 0; index < NUMBER_OF_LOOKS; index++)
	{
		if (armor.units[index] == object_index)
			return TRUE;
	}
	for (index = 0; index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; index++)
	{
		long player_index = local_player_get_player_index(index);

		if (player_index != NONE && player_get(player_index)->unit_index == object_index)
		{
			armor.units[armor.units_next] = object_index;
			armor.units_next = (short)((armor.units_next + 1) % NUMBER_OF_LOOKS);
			return TRUE;
		}
	}
	return FALSE;
}

long echo_armor_model(
	long object_index,
	long model_index)
{
	if (!armor.body || model_index == NONE)
		return model_index;
	if ((model_index == armor.campaign_model || model_index == armor.helmet_model) && !game_engine_running())
	{
		if (armor.stale)
			models_make();
	}
	else if ((model_index != armor.base_model && model_index != armor.campaign_model) || !worn(object_index))
		return model_index;
	return armor.table[armor.first_tag + MAXIMUM_ARMOR_SHADERS].tag_index;
}

/* (for the player that it is, in first person: first_person_legs.c) */
long echo_armor_own_body(
	long armor_model_index)
{
	return armor.own_body && armor_model_index == armor.table[armor.first_tag + MAXIMUM_ARMOR_SHADERS].tag_index ?
		armor.table[armor.first_tag + OWN_BODY_TAG].tag_index : armor_model_index;
}

/* a place in a node's space (forward, left, up and position) in the world's */
static void node_place(
	real_matrix4x3 const *node,
	real const *local,
	real *place)
{
	short axis;

	for (axis = 0; axis < 4; axis++)
	{
		real const *v = &local[axis * 3];
		real *out = &place[axis * 3];

		out[0] = (node->forward.i * v[0] + node->left.i * v[1] + node->up.i * v[2]) * node->scale;
		out[1] = (node->forward.j * v[0] + node->left.j * v[1] + node->up.j * v[2]) * node->scale;
		out[2] = (node->forward.k * v[0] + node->left.k * v[1] + node->up.k * v[2]) * node->scale;
	}
	place[9] += node->position.x;
	place[10] += node->position.y;
	place[11] += node->position.z;
}

static void pose_node(
	real_matrix4x3 *node,
	real const *place)
{
	node->scale = 1.f;
	set_real_vector3d(&node->forward, place[0], place[1], place[2]);
	set_real_vector3d(&node->left, place[3], place[4], place[5]);
	set_real_vector3d(&node->up, place[6], place[7], place[8]);
	node->position.x = place[9];
	node->position.y = place[10];
	node->position.z = place[11];
}

/* the nodes that its armor is drawn with: the object's own, or for Halo's own
Spartan the armor's, put on them */
real_matrix4x3 const *echo_armor_nodes(
	long object_index,
	long model_index,
	real_matrix4x3 const *nodes)
{
	real_matrix4x3 *pose;
	long index;

	if (!nodes || (model_index != armor.campaign_model && model_index != armor.helmet_model) ||
		echo_armor_model(object_index, model_index) == model_index)
		return nodes;
	pose = armor.poses[armor.poses_next];
	armor.poses_next = (short)((armor.poses_next + 1) % NUMBER_OF_POSES);
	if (model_index == armor.helmet_model)
	{
		/* the helmet alone: the rest is drawn in to a point inside it */
		static real const nothing[12] = { 0.f };
		real place[12];

		node_place(nodes, nothing, place);
		for (index = 0; index < NUMBER_OF_ARMOR_NODES; index++)
			pose_node(&pose[index], place);
		node_place(nodes, armor_helmet_place, place);
		pose_node(&pose[ARMOR_HEAD_NODE], place);
		return pose;
	}
	for (index = 0; index < NUMBER_OF_ARMOR_NODES; index++)
	{
		struct armor_bone const *bone = &armor_bones[index];
		real place[2][12];
		short carrier, axis;

		for (carrier = 0; carrier < (bone->second == NONE ? 1 : 2); carrier++)
		{
			real_matrix4x3 const *node = &nodes[carrier ? bone->second : bone->first];
			node_place(node, bone->places[carrier], place[carrier]);
		}
		if (bone->second != NONE)
		{
			/* between the two, each axis as long as it was */
			for (axis = 0; axis < 4; axis++)
			{
				real *a = &place[0][axis * 3], *b = &place[1][axis * 3];
				real length = (real)sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), mixed;

				a[0] = a[0] * bone->weight + b[0] * (1.f - bone->weight);
				a[1] = a[1] * bone->weight + b[1] * (1.f - bone->weight);
				a[2] = a[2] * bone->weight + b[2] * (1.f - bone->weight);
				mixed = (real)sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
				if (axis < 3 && mixed > .0001f)
				{
					a[0] *= length / mixed;
					a[1] *= length / mixed;
					a[2] *= length / mixed;
				}
			}
		}
		pose_node(&pose[index], place[0]);
	}
	return pose;
}

long echo_armor_hands(
	long unit_index,
	long model_index)
{
	if (model_index == NONE || armor.hands_undersuit < 0 || !worn(unit_index))
		return model_index;
	if (armor.base_hands != model_index)
	{
		armor.base_hands = model_index;
		model_retire(armor.hands);
		armor.hands = NULL;
		models_make();
	}
	return armor.hands ? armor.table[armor.first_tag + MAXIMUM_ARMOR_SHADERS + 1].tag_index : model_index;
}

real_rgb_color const *echo_armor_colors(
	long object_index,
	real_rgb_color const *colors)
{
	long model_index;

	if (!armor.body || object_index == NONE)
		return colors;
	model_index = object_definition_get(object_get(object_index)->definition_index)->object.model.index;
	if (echo_armor_model(object_index, model_index) == model_index)
		return colors;
	/* (a team's color is its players') */
	if (game_engine_running() && game_engine_has_teams() && colors)
	{
		memcpy(armor.team_colors, armor.colors, sizeof(armor.team_colors));
		armor.team_colors[0] = colors[0];
		return armor.team_colors;
	}
	return armor.colors;
}

/* ---------- the menu */

boolean echo_armor_available(
	void)
{
	return armor.table && armor.body && armor.set_count;
}

static short row_slot(
	short row)
{
	return row >= _echo_armor_row_helmet && row <= _echo_armor_row_chest ? (short)(row - _echo_armor_row_helmet) : NONE;
}

static short row_color(
	short row)
{
	return row == _echo_armor_row_techsuit ? _color_techsuit :
		row >= _echo_armor_row_primary && row <= _echo_armor_row_visor ? (short)(row - _echo_armor_row_primary) : NONE;
}

short echo_armor_choice_count(
	short row)
{
	short slot = row_slot(row), count = 0;

	if (!echo_armor_available())
		return 0;
	if (row == _echo_armor_row_body)
		return armor.undersuits[_body_female] >= 0 ? NUMBER_OF_BODIES : 1;
	if (slot == NONE)
		return color_count(row_color(row));
	while (slot_choice(slot, count))
		count++;
	return count;
}

void echo_armor_choice_text(
	short row,
	short choice,
	char *text,
	long size)
{
	short slot = row_slot(row);
	struct armor_set const *set = slot != NONE ? slot_choice(slot, choice) : NULL;

	csstrncpy(text, row == _echo_armor_row_body ? choice == _body_female ? "FEMALE" : "MALE" : slot != NONE ?
		set ? offered_sets[offered_order(set->name)].shown : "" : color_choice(row_color(row), choice)->name, size);
	text[size - 1] = 0;
}

boolean echo_armor_choice_color(
	short row,
	short choice,
	unsigned long *rgb)
{
	short color = row_color(row);

	if (color == NONE || choice < 0 || choice >= color_count(color))
		return FALSE;
	*rgb = color_choice(color, choice)->rgb;
	return TRUE;
}

/* (NONE: a color of config.toml's that is not in the list) */
short echo_armor_choice_current(
	short row)
{
	short slot = row_slot(row), count = echo_armor_choice_count(row), index;
	struct armor_set const *set = slot != NONE ? slot_set(slot) : NULL;

	if (row == _echo_armor_row_body)
		return body_chosen();
	for (index = 0; index < count; index++)
	{
		if (slot != NONE ? slot_choice(slot, index) == set :
			color_choice(row_color(row), index)->rgb == color_chosen(row_color(row)))
			return index;
	}
	return NONE;
}

void echo_armor_try(
	short row,
	short choice)
{
	short tried = row == NONE || row == _echo_armor_row_body ? 0 : (short)(row + 1);

	if (armor.tried_row == tried && (!tried || armor.tried_choice == choice))
		return;
	/* (a color changes no model) */
	if (row_slot(tried ? row : (short)(armor.tried_row - 1)) != NONE)
		armor.stale = TRUE;
	armor.tried_row = tried;
	armor.tried_choice = choice;
	colors_read();
}

boolean echo_armor_choose(
	short row,
	short choice)
{
	short slot = row_slot(row), color = row_color(row);

	if (choice < 0 || choice >= echo_armor_choice_count(row))
		return FALSE;
	if (row == _echo_armor_row_body)
	{
		/* (each piece stays as chosen, for the body that has it) */
		config_write(BODY_SETTING, choice == _body_female ? "female" : "male");
		armor.stale = TRUE;
	}
	else if (slot != NONE)
	{
		config_write(slot_settings[slot], slot_choice(slot, choice)->name);
		armor.stale = TRUE;
	}
	else
	{
		char text[16];

		sprintf(text, "#%06lX", color_choice(color, choice)->rgb);
		config_write(color_settings[color], color == _color_techsuit && !choice ? "none" : text);
	}
	echo_armor_try(NONE, 0);
	colors_read();
	return TRUE;
}

void echo_armor_row_text(
	short row,
	char const **label,
	char *value,
	long size)
{
	short choice = echo_armor_choice_current(row);

	*label = row >= 0 && row < NUMBER_OF_ECHO_ARMOR_ROWS ? row_labels[row] : "";
	if (choice != NONE)
		echo_armor_choice_text(row, choice, value, size);
	else
		csstrncpy(value, "CUSTOM", size);
	value[size - 1] = 0;
}

/* (from a color that is not in the list, to its start) */
boolean echo_armor_row_step(
	short row,
	short direction)
{
	short count = echo_armor_choice_count(row), choice = echo_armor_choice_current(row);

	return count > 1 && echo_armor_choose(row, choice == NONE ? 0 : (short)((choice + direction + count) % count));
}

void echo_armor_preview(
	short row,
	short x,
	short y,
	short width,
	short height)
{
	armor.preview.wanted = TRUE;
	armor.preview.row = row;
	armor.preview.x = x;
	armor.preview.y = y;
	armor.preview.width = width;
	armor.preview.height = height;
}

/* a piece's picture: the slot row's choice, in these bounds of the menus' */
void echo_armor_picture(
	short row,
	short choice,
	boolean focused,
	rectangle2d const *bounds)
{
	short slot = row_slot(row), index = armor.wanted_count;
	struct armor_set const *set = slot != NONE ? slot_choice(slot, choice) : NULL;

	if (!set || index == NUMBER_OF_PICTURES)
		return;
	armor.wanted[index].file = set_piece(set, slot);
	armor.wanted[index].slot = slot;
	armor.wanted[index].focused = focused;
	armor.wanted[index].bounds = *bounds;
	armor.wanted_count++;
}

/* the player turns the Spartan (radians), looks closer (more than 1) or
farther, and up or down it */
void echo_armor_preview_move(
	real turn,
	real closer,
	real up)
{
	armor.preview.turned += turn;
	armor.preview.closer = PIN(armor.preview.closer * closer, .45f, 5.f);
	armor.preview.raised = PIN(armor.preview.raised + up * armor.preview.extent, -.55f, .55f);
}

/* where the view looks for each row: how high on the Spartan, how much of it
is seen, and how far it is turned: its left comes forward with a positive one */
static struct
{
	real height, extent, turn;
} const row_views[NUMBER_OF_ECHO_ARMOR_ROWS] =
{
	{ .35f, .95f, .35f }, { .615f, .30f, .35f }, { .53f, .34f, .95f }, { .53f, .34f, -.95f }, { .50f, .40f, .2f },
	{ .35f, .95f, .35f }, { .35f, .95f, .35f }, { .615f, .30f, .2f }, { .42f, .60f, .35f }
};
/* and for a picture of each slot: the node, what is away from it, how much is
seen and how far it is turned */
static struct
{
	char const *node;
	real_vector3d away;
	real extent, turn;
} const picture_views[NUMBER_OF_SLOTS] =
{
	{ "b_head", { .005f, 0.f, .025f }, .19f, .5f },
	{ "b_l_upperarm", { 0.f, .022f, -.028f }, .17f, 1.0f },
	{ "b_r_upperarm", { 0.f, -.022f, -.028f }, .17f, -1.0f },
	{ "b_spine3", { 0.f, 0.f, .014f }, .33f, .45f },
	{ "b_l_forearm", { 0.f, .0f, -.075f }, .25f, .9f }
};

/* the Spartan's stance in the menu: for the pictures, and as it is now */
static real_matrix4x3 menu_pose[MAXIMUM_NODES_PER_MODEL], stance_pose[MAXIMUM_NODES_PER_MODEL];

/* a stance's file: a moving one, whose last frame is its first again */
struct stance_header
{
	char signature[4]; /* "EPOS" */
	unsigned short node_count, frame_count;
	real rate; /* frames a second */
};

/* where a node is, as real_matrix4x3 has it but for the scale */
struct stance_node
{
	real_vector3d forward, left, up;
	real_point3d position;
};

static struct
{
	unsigned long scans;
	struct stance_header header;
	struct stance_node *nodes; /* a frame's after another's */
} stances[NUMBER_OF_STANCES];

/* the stance's nodes now, in stance_pose; FALSE when it has no file */
static boolean stance_make(
	short stance,
	short node_count)
{
	struct stance_header *header = &stances[stance].header;
	long file = armor.stances[stance], frame, next, node;
	real at, part;

	if (stances[stance].scans != armor.scans)
	{
		stances[stance].scans = armor.scans;
		if (stances[stance].nodes)
			free(stances[stance].nodes);
		stances[stance].nodes = NULL;
		if (file >= 0 && port_mods_file_read(file, 0, header, sizeof(*header)) && !memcmp(header->signature, "EPOS", 4) &&
			header->node_count == node_count && header->node_count <= MAXIMUM_NODES_PER_MODEL &&
			header->frame_count > 1 && header->frame_count <= 1024 && header->rate > 0.f && header->rate < 1000.f)
		{
			long size = header->node_count * header->frame_count * sizeof(struct stance_node);

			stances[stance].nodes = malloc(size);
			if (stances[stance].nodes && !port_mods_file_read(file, sizeof(*header), stances[stance].nodes, size))
			{
				free(stances[stance].nodes);
				stances[stance].nodes = NULL;
			}
		}
	}
	if (!stances[stance].nodes)
		return FALSE;
	at = (real)fmod(system_milliseconds() * .001 * header->rate, header->frame_count - 1.);
	frame = PIN((long)at, 0, header->frame_count - 2);
	next = frame + 1;
	part = at - frame;
	for (node = 0; node < header->node_count; node++)
	{
		struct stance_node const *a = &stances[stance].nodes[frame * header->node_count + node];
		struct stance_node const *b = &stances[stance].nodes[next * header->node_count + node];
		real_matrix4x3 *out = &stance_pose[node];
		short index;

		/* (a thirtieth of a second apart: a straight line between them will do) */
		for (index = 0; index < 3; index++)
		{
			out->forward.n[index] = a->forward.n[index] + (b->forward.n[index] - a->forward.n[index]) * part;
			out->left.n[index] = a->left.n[index] + (b->left.n[index] - a->left.n[index]) * part;
			out->up.n[index] = a->up.n[index] + (b->up.n[index] - a->up.n[index]) * part;
			out->position.n[index] = a->position.n[index] + (b->position.n[index] - a->position.n[index]) * part;
		}
		out->scale = 1.f;
	}
	return TRUE;
}

/* one of the armor's models over the finished frame, in this part of the
menus, looked at from the front, and what it `holds` (NONE: nothing) */
static void view_draw(
	long tag,
	long holds,
	real_matrix4x3 const *pose,
	struct model const *model,
	rectangle2d const *bounds,
	real_point3d const *target,
	real extent,
	real slope,
	real turned,
	real_rgb_color const *background)
{
	struct rasterizer_window_begin_parameters parameters;
	struct render_lighting lighting;
	static real_matrix4x3 nodes[MAXIMUM_NODES_PER_MODEL];
	struct render_camera saved_camera = render.camera;
	struct render_frustum saved_frustum = render.frustum;
	short saved_player = render.local_player_index;
	struct render_camera *camera = &parameters.camera;
	real_matrix4x3 turn;
	real_vector3d const up = { 0.f, 0.f, 1.f };
	real_quaternion rotation;
	real_point3d const origin = { 0.f, 0.f, 0.f };
	real_point3d center;
	/* (what a view of this angle sees at a distance of 1 is half of it) */
	real distance = extent * 2.f;
	long offset = (halo_screen_width() - 640) / 2;
	long index;

	quaternion_from_angle_and_vector(&rotation, turned, &up);
	matrix4x3_from_point_and_quaternion(&turn, &origin, &rotation);
	for (index = 0; index < model->nodes.count; index++)
		matrix4x3_multiply(&turn, &pose[index], &nodes[index]);
	matrix4x3_transform_point(&turn, target, &center);

	memset(&parameters, 0, sizeof(parameters));
	camera->viewport_bounds.x0 = (short)(bounds->x0 + offset);
	camera->viewport_bounds.x1 = (short)(bounds->x1 + offset);
	camera->viewport_bounds.y0 = bounds->y0;
	camera->viewport_bounds.y1 = bounds->y1;
	camera->window_bounds = camera->viewport_bounds;
	camera->vertical_field_of_view = .42f;
	camera->position.x = center.x + distance;
	camera->position.y = center.y;
	camera->position.z = center.z + slope * extent;
	camera->forward.i = -1.f;
	camera->forward.k = -slope * extent / distance;
	normalize3d(&camera->forward);
	camera->up.i = camera->forward.k;
	camera->up.k = -camera->forward.i;
	camera->z_near = .02f;
	camera->z_far = 20.f;
	render_camera_build_frustum(camera, NULL, &parameters.frustum, TRUE);
	render.camera = *camera;
	render.frustum = parameters.frustum;
	render.local_player_index = NONE;
	parameters.rasterizer_target = 0 /* the screen */;
	parameters.window_index = NONE;
	/* the panel's own color, or over what is there */
	if (background)
		parameters.fog.atmospheric_color = *background;
	parameters.suppress_clear = background == NULL;

	memset(&lighting, 0, sizeof(lighting));
	lighting.ambient_color.red = .20f;
	lighting.ambient_color.green = .23f;
	lighting.ambient_color.blue = .28f;
	lighting.distant_light_count = 2;
	lighting.distant_lights[0].color.red = 1.f;
	lighting.distant_lights[0].color.green = .96f;
	lighting.distant_lights[0].color.blue = .88f;
	set_real_vector3d(&lighting.distant_lights[0].direction, -.62f, -.45f, -.64f);
	lighting.distant_lights[1].color.red = .30f;
	lighting.distant_lights[1].color.green = .42f;
	lighting.distant_lights[1].color.blue = .60f;
	set_real_vector3d(&lighting.distant_lights[1].direction, .45f, .85f, -.25f);
	normalize3d(&lighting.distant_lights[0].direction);
	normalize3d(&lighting.distant_lights[1].direction);
	lighting.reflection_tint_color.alpha = lighting.reflection_tint_color.red = 1.f;
	lighting.reflection_tint_color.green = lighting.reflection_tint_color.blue = 1.f;
	set_real_vector3d(&lighting.shadow_vector, 0.f, 0.f, -1.f);

	rasterizer_window_begin(&parameters);
	if (!background)
		rasterizer_window_clear_depth();
	rasterizer_models_begin(TRUE);
	for (; tag != NONE; tag = holds, holds = NONE)
	render_model(
		armor.table[tag].tag_index,
		1000.f,
		nodes,
		NULL,
		armor.colors,
		NULL,
		&lighting,
		NULL,
		1.f,
		NULL,
		NONE,
		0,
		FLAG(2) /* (no fog of a level's: render_objects.c) */);
	rasterizer_models_end();
	rasterizer_window_end();
	render.camera = saved_camera;
	render.frustum = saved_frustum;
	render.local_player_index = saved_player;
}

/* the tag of a piece's own model, made when it is first looked at (a few in
a frame); NONE until then */
static long picture_tag(
	long file,
	short *made)
{
	short index, oldest = 0;
	char const *reason = NULL;

	for (index = 0; index < NUMBER_OF_PICTURES; index++)
	{
		if (armor.pictures[index].model && armor.pictures[index].file == file)
			break;
		if (!armor.pictures[index].model ||
			(armor.pictures[oldest].model && armor.pictures[index].used < armor.pictures[oldest].used))
			oldest = index;
	}
	if (index == NUMBER_OF_PICTURES)
	{
		index = oldest;
		if (*made == PICTURES_MADE_PER_FRAME || !armor.skeleton)
			return NONE;
		(*made)++;
		model_retire(armor.pictures[index].model);
		armor.pictures[index].file = file;
		armor.pictures[index].model = mod_models_assemble(armor.skeleton, &file, 1, shader_tag, &reason);
		if (!armor.pictures[index].model)
			return NONE;
		armor.picture_tags[index] = *armor.pictures[index].model;
	}
	armor.pictures[index].used = armor.preview.time;
	return armor.first_tag + MAXIMUM_ARMOR_SHADERS + 2 + index;
}

static void pictures_draw(
	void)
{
	short index, node, made = 0;

	for (index = 0; index < armor.wanted_count; index++)
	{
		short slot = armor.wanted[index].slot;
		long tag = picture_tag(armor.wanted[index].file, &made);
		real_point3d target = { 0.f, 0.f, .5f };
		real_rgb_color const plain = { .045f, .055f, .068f }, focused = { .17f, .125f, .06f };

		if (tag == NONE)
			continue;
		for (node = 0; node < armor.skeleton->nodes.count; node++)
		{
			if (!strcmp(TAG_BLOCK_GET_ELEMENT(&armor.skeleton->nodes, node, struct model_node)->name,
				picture_views[slot].node))
			{
				target.x = menu_pose[node].position.x + picture_views[slot].away.i;
				target.y = menu_pose[node].position.y + picture_views[slot].away.j;
				target.z = menu_pose[node].position.z + picture_views[slot].away.k;
			}
		}
		view_draw(tag, NONE, menu_pose, armor.skeleton, &armor.wanted[index].bounds, &target, picture_views[slot].extent, .12f,
			picture_views[slot].turn, armor.wanted[index].focused ? &focused : &plain);
	}
	armor.wanted_count = 0;
}

/* where the armed Spartan stands now, for the shade under its feet (the
backdrop is drawn before it, so it is where it was a frame ago) */
boolean echo_armor_preview_ground(
	rectangle2d *bounds)
{
	if (!armor.preview.armed || system_milliseconds() - armor.preview.time > 250)
		return FALSE;
	set_rectangle2d(bounds, (short)(armor.preview.x + armor.preview.width * 12 / 100),
		(short)(armor.preview.y + armor.preview.height * 86 / 100), (short)(armor.preview.x + armor.preview.width * 92 / 100),
		(short)(armor.preview.y + armor.preview.height * 97 / 100));
	return TRUE;
}

void echo_armor_preview_draw(
	void)
{
	static unsigned long pose_scans = (unsigned long)-1;
	static long pose_count;
	unsigned long now = system_milliseconds();
	real seconds = MIN((now - armor.preview.time) * .001f, 1.f), ease = 1.f - (real)exp(-seconds * 7.f);
	short row = armor.preview.row == NONE ? _echo_armor_row_body :
		(short)PIN(armor.preview.row, 0, NUMBER_OF_ECHO_ARMOR_ROWS - 1);
	real_point3d target = { 0.f, 0.f, 0.f };
	rectangle2d bounds;
	boolean armed;
	long rifle = NONE;

	if (!armor.preview.wanted)
	{
		armor.preview.extent = 0.f;
		armor.wanted_count = 0;
		return;
	}
	armor.preview.wanted = FALSE;
	if (armor.stale)
		models_make();
	if (!echo_armor_available())
		return;
	if (pose_scans != armor.scans)
	{
		pose_scans = armor.scans;
		pose_count = mod_models_nodes_read(armor.pose >= 0 ? armor.pose : armor.undersuits[_body_male], menu_pose,
			MAXIMUM_NODES_PER_MODEL);
	}
	if (pose_count < armor.body_tag.nodes.count)
		return;
	armor.preview.time = now;
	if (armor.preview.extent == 0.f)
	{
		armor.preview.height_seen = row_views[row].height;
		armor.preview.extent = row_views[row].extent;
		armor.preview.turn = row_views[row].turn;
		armor.preview.row_seen = NONE;
	}
	/* (another row looks at its own piece first) */
	if (armor.preview.row_seen != row)
	{
		armor.preview.row_seen = row;
		armor.preview.turned = armor.preview.raised = 0.f;
		armor.preview.closer = 1.f;
	}
	armor.preview.height_seen += (row_views[row].height - armor.preview.height_seen) * ease;
	armor.preview.extent += (row_views[row].extent - armor.preview.extent) * ease;
	armor.preview.turn += (row_views[row].turn - armor.preview.turn) * ease;
	target.z = armor.preview.height_seen + armor.preview.raised;
	set_rectangle2d(&bounds, armor.preview.x, armor.preview.y, (short)(armor.preview.x + armor.preview.width),
		(short)(armor.preview.y + armor.preview.height));
	/* (armed on the menus that only show it) */
	armed = armor.preview.row == NONE && armor.rifle >= 0 && stance_make(_stance_armed, (short)armor.body_tag.nodes.count);
	armor.preview.armed = armed;
	if (armed)
	{
		short made = 0;

		rifle = picture_tag(armor.rifle, &made);
	}
	view_draw(armor.first_tag + MAXIMUM_ARMOR_SHADERS, rifle,
		armed || stance_make(_stance_armor, (short)armor.body_tag.nodes.count) ? stance_pose : menu_pose, &armor.body_tag, &bounds, &target,
		armor.preview.extent / armor.preview.closer, .06f, armor.preview.turn + armor.preview.turned, NULL);
	pictures_draw();
}
