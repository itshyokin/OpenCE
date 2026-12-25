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
#include "echo_armor.h"
#include "echo_materials.h"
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

/* ---------- constants */

#define SHADER_GROUP_TAG 'soso'
#define ARMOR_FOLDER "characters\\echo_ops\\armor\\"
#define UNDERSUIT "undersuit\\techsuit"
#define DEFAULT_SET "chief"
/* a woman's pieces are in a folder of their own; the helmets are for all */
#define FEMALE_FOLDER "female\\"
#define FEMALE_DEFAULT_SET "warrior"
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
	/* (a model's most) */
	MAXIMUM_ARMOR_SHADERS = 32,
	/* the shaders, the body and the hands */
	NUMBER_OF_ARMOR_TAGS = MAXIMUM_ARMOR_SHADERS + 2,
	NUMBER_OF_COLORS = 4,
	/* models made before, that a frame may still draw from */
	NUMBER_OF_OLD_MODELS = 6,
	/* the units that local players are and were last, whose bodies lie about */
	NUMBER_OF_LOOKS = 16,

	_body_male = 0,
	_body_female,
	NUMBER_OF_BODIES,

	/* poses made for this frame and the last few */
	NUMBER_OF_POSES = 64,
	NUMBER_OF_ARMOR_NODES = 59,
	NUMBER_OF_CAMPAIGN_NODES = 19
};

static char const *const slot_names[NUMBER_OF_SLOTS] =
{
	"helmet", "shoulder_left", "shoulder_right", "chest", "arms", "legs"
};
static char const *const slot_settings[NUMBER_OF_SLOTS] =
{
	"armor.helmet", "armor.shoulder_left", "armor.shoulder_right", "armor.chest", "armor.arms", "armor.legs"
};
static char const *const color_settings[NUMBER_OF_COLORS] =
{
	"armor.primary_color", "armor.secondary_color", "armor.visor_color", "armor.lights_color"
};
static char const *const row_labels[NUMBER_OF_ECHO_ARMOR_ROWS] =
{
	"BODY", "FULL SET", "HELMET", "LEFT SHOULDER", "RIGHT SHOULDER", "CHEST", "ARMS", "LEGS", "PRIMARY COLOR",
	"SECONDARY COLOR", "VISOR COLOR", "LIGHTS COLOR"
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
static struct armor_color const lights[] =
{
	{ "CYAN", 0x7FD8FF }, { "WHITE", 0xFFFFFF }, { "GREEN", 0x6CFF7A }, { "GOLD", 0xFFC24A },
	{ "ORANGE", 0xFF7A2A }, { "RED", 0xFF3324 }, { "PINK", 0xFF7AC8 }, { "VIOLET", 0xA879FF },
	{ "BLUE", 0x4C8CFF }, { "OFF", 0x000000 }
};
static struct
{
	struct armor_color const *colors;
	short count;
} const palettes[NUMBER_OF_COLORS] =
{
	{ paints, NUMBEROF(paints) }, { paints, NUMBEROF(paints) }, { visors, NUMBEROF(visors) }, { lights, NUMBEROF(lights) }
};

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
	byte reserved28[0x44];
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
	byte reservedC8[0x100];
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

	/* the map's table of tags, and the one with ours after it */
	struct cache_file_tag_instance *original, *table;
	long original_count;
	long first_tag; /* the shaders', then the body's and the hands' */
	struct armor_shader shaders[MAXIMUM_ARMOR_SHADERS];
	char shader_names[MAXIMUM_ARMOR_SHADERS][128];
	short shader_count;
	struct model body_tag, hands_tag;

	long base_model; /* the map's own of these bones, NONE for none */
	long base_hands; /* and its first-person hands, once drawn */
	/* Halo's own Spartan of this map, whose bones the armor is put on */
	long campaign_model;
	long helmet_model; /* and the helmet that he takes off */
	real_matrix4x3 poses[NUMBER_OF_POSES][NUMBER_OF_ARMOR_NODES];
	short poses_next;
	struct model *body, *hands;
	struct model *old[NUMBER_OF_OLD_MODELS];
	short old_next;
	boolean stale; /* chosen again since they were made */

	long units[NUMBER_OF_LOOKS];
	short units_next;
	real_rgb_color colors[NUMBER_OF_COLORS];
	real_rgb_color team_colors[NUMBER_OF_COLORS];

	struct
	{
		boolean wanted;
		short row, x, y, width, height;
		/* what is looked at: how high, and how much of it is seen */
		real height_seen, extent;
		unsigned long time;
		real turn;
	} preview;
} armor = { { { { 0 } } } };

/* ---------- the pieces that there are */

static struct armor_set *set_named(
	char const *name,
	boolean add)
{
	struct armor_set *set;
	short index;

	for (index = 0; index < armor.set_count; index++)
	{
		if (!csstrcasecmp(armor.sets[index].name, name))
			return &armor.sets[index];
	}
	if (!add || armor.set_count == MAXIMUM_SETS || strlen(name) >= MAXIMUM_SET_NAME)
		return NULL;
	/* (in their names' order, the default first) */
	for (index = armor.set_count; index > 0 && strcmp(armor.sets[index - 1].name, DEFAULT_SET) &&
		(!strcmp(name, DEFAULT_SET) || strcmp(armor.sets[index - 1].name, name) > 0); index--)
	{
		armor.sets[index] = armor.sets[index - 1];
	}
	set = &armor.sets[index];
	memset(set, 0xFF, sizeof(*set)); /* (every file NONE) */
	strcpy(set->name, name);
	armor.set_count++;
	return set;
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

	if (armor.scans == port_mods_scans() && armor.set_count)
		return;
	armor.scans = port_mods_scans();
	armor.set_count = 0;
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

/* the set chosen for a slot: one that has the piece, the default else */
static struct armor_set *slot_set(
	short slot)
{
	struct armor_set *set = set_named(config_string(slot_settings[slot]), FALSE);
	short index;

	if (set && set_piece(set, slot) != NONE)
		return set;
	set = body_chosen() == _body_female ? set_named(FEMALE_DEFAULT_SET, FALSE) : NULL;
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

static unsigned long color_chosen(
	short color)
{
	char const *text = config_string(color_settings[color]);
	char *end;
	unsigned long rgb;

	if (*text == '#')
		text++;
	rgb = strtoul(text, &end, 16);
	return end - text == 6 && !*end ? rgb : palettes[color].colors[0].rgb;
}

static void colors_read(
	void)
{
	short index;

	for (index = 0; index < NUMBER_OF_COLORS; index++)
	{
		unsigned long rgb = color_chosen(index);

		armor.colors[index].red = (rgb >> 16 & 255) / 255.f;
		armor.colors[index].green = (rgb >> 8 & 255) / 255.f;
		armor.colors[index].blue = (rgb & 255) / 255.f;
	}
}

/* ---------- the models */

/* the tag of the shader of a name, made the first time */
static long shader_tag(
	char const *name)
{
	struct armor_shader *shader;
	short index;

	if (!strcmp(name, CHIEF_SUIT_SHADER))
	{
		struct armor_set const *chest = slot_set(_slot_chest);

		if (chest && strcmp(chest->name, DEFAULT_SET) &&
			port_mods_file_find(PAINTED_SUIT_SHADER ".material.toml", "") >= 0)
			name = PAINTED_SUIT_SHADER;
	}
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
		if (set && hands_count && set->hands[slot] != NONE)
			hands[hands_count++] = set->hands[slot];
	}
	armor.shader_count = 0;
	made = mod_models_assemble(base, body, body_count, shader_tag, &reason);
	if (!made)
	{
		platform_log("armor: the pieces chosen could not be put together: %s", reason);
		return;
	}
	model_retire(armor.body);
	armor.body = made;
	armor.body_tag = *made;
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

	armor.body = armor.hands = NULL;
	memset(armor.old, 0, sizeof(armor.old));
	armor.table = NULL;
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
		strcpy(armor.shader_names[index], "echo_armor");
		tag_set(armor.first_tag + index, SHADER_GROUP_TAG, armor.shader_names[index], shader);
	}
	/* (a model of no parts until the pieces are together) */
	memset(&armor.body_tag, 0, sizeof(armor.body_tag));
	memset(&armor.hands_tag, 0, sizeof(armor.hands_tag));
	tag_set(armor.first_tag + MAXIMUM_ARMOR_SHADERS, MODELS_GROUP_TAG, "echo_ops\\armor", &armor.body_tag);
	tag_set(armor.first_tag + MAXIMUM_ARMOR_SHADERS + 1, MODELS_GROUP_TAG, "echo_ops\\armor hands", &armor.hands_tag);
	cache_files_set_tag_instances(armor.table, armor.original_count + NUMBER_OF_ARMOR_TAGS);
	models_make();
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
	armor.body = armor.hands = NULL;
	memset(armor.old, 0, sizeof(armor.old));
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

/* "air_assault": AIR ASSAULT */
static void name_shown(
	char const *name,
	char *text,
	long size)
{
	long index;

	for (index = 0; index < size - 1 && name[index]; index++)
	{
		char character = name[index];

		text[index] = character == '_' ? ' ' :
			character >= 'a' && character <= 'z' ? (char)(character - 'a' + 'A') : character;
	}
	text[index] = 0;
}

static short row_slot(
	short row)
{
	return row >= _echo_armor_row_helmet && row <= _echo_armor_row_legs ? (short)(row - _echo_armor_row_helmet) : NONE;
}

static short row_color(
	short row)
{
	return row >= _echo_armor_row_primary && row <= _echo_armor_row_lights ? (short)(row - _echo_armor_row_primary) : NONE;
}

/* the set that every slot has a piece of, as far as it has them; NULL for a mix */
static struct armor_set *whole_set(
	void)
{
	struct armor_set *whole = slot_set(_slot_helmet);
	short slot;

	for (slot = 0; whole && slot < NUMBER_OF_SLOTS; slot++)
	{
		if (set_piece(whole, slot) != NONE && slot_set(slot) != whole)
			return NULL;
	}
	return whole;
}

void echo_armor_row_text(
	short row,
	char const **label,
	char *value,
	long size)
{
	short slot = row_slot(row), color = row_color(row), index;
	struct armor_set const *set = slot != NONE ? slot_set(slot) : row == _echo_armor_row_set ? whole_set() : NULL;

	*label = row >= 0 && row < NUMBER_OF_ECHO_ARMOR_ROWS ? row_labels[row] : "";
	csstrncpy(value, row == _echo_armor_row_body ? body_chosen() == _body_female ? "FEMALE" : "MALE" : "CUSTOM", size);
	if (set)
		name_shown(set->name, value, size);
	for (index = 0; color != NONE && index < palettes[color].count; index++)
	{
		if (palettes[color].colors[index].rgb == color_chosen(color))
			csstrncpy(value, palettes[color].colors[index].name, size);
	}
	value[size - 1] = 0;
}

boolean echo_armor_row_step(
	short row,
	short direction)
{
	short slot = row_slot(row), color = row_color(row), index;

	if (!echo_armor_available())
		return FALSE;
	if (row == _echo_armor_row_body)
	{
		if (armor.undersuits[_body_female] < 0)
			return FALSE;
		/* (each piece stays as chosen, for the body that has it) */
		config_write(BODY_SETTING, body_chosen() == _body_female ? "male" : "female");
		armor.stale = TRUE;
	}
	else if (color != NONE)
	{
		char text[16];

		for (index = 0; index < palettes[color].count && palettes[color].colors[index].rgb != color_chosen(color); index++)
		{
		}
		/* (one that is not in the list goes to its start) */
		index = index == palettes[color].count ? 0 :
			(short)((index + direction + palettes[color].count) % palettes[color].count);
		sprintf(text, "#%06lX", palettes[color].colors[index].rgb);
		config_write(color_settings[color], text);
		colors_read();
	}
	else
	{
		struct armor_set *set = slot != NONE ? slot_set(slot) : whole_set();
		short first = set ? (short)(set - armor.sets) : 0, tries;

		/* (a full set is one that has a chest for this body) */
		for (index = first, tries = 0; tries < armor.set_count; tries++)
		{
			index = (short)((index + direction + armor.set_count) % armor.set_count);
			if (set_piece(&armor.sets[index], slot != NONE ? slot : _slot_chest) != NONE)
				break;
		}
		if (slot != NONE)
			config_write(slot_settings[slot], armor.sets[index].name);
		for (slot = slot != NONE ? NUMBER_OF_SLOTS : 0; slot < NUMBER_OF_SLOTS; slot++)
			config_write(slot_settings[slot], set_piece(&armor.sets[index], slot) != NONE ? armor.sets[index].name :
				set_named("warrior", FALSE) ? "warrior" : DEFAULT_SET);
		armor.stale = TRUE;
	}
	return TRUE;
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

/* where the view looks for each row: how high on the Spartan, how much of it
is seen, and how far it is turned (NONE: it goes round) */
static struct
{
	real height, extent, turn;
} const row_views[NUMBER_OF_ECHO_ARMOR_ROWS] =
{
	{ .35f, .95f, 0.f },
	{ .35f, .95f, 0.f }, { .615f, .32f, 0.f }, { .55f, .34f, -.6f }, { .55f, .34f, .6f }, { .50f, .40f, 0.f },
	{ .42f, .50f, 0.f }, { .19f, .46f, 0.f }, { .35f, .95f, 0.f }, { .35f, .95f, 0.f }, { .615f, .32f, 0.f },
	{ .50f, .42f, 0.f }
};

void echo_armor_preview_draw(
	void)
{
	struct rasterizer_window_begin_parameters parameters;
	struct render_lighting lighting;
	static real_matrix4x3 pose[MAXIMUM_NODES_PER_MODEL], nodes[MAXIMUM_NODES_PER_MODEL];
	static unsigned long pose_scans = (unsigned long)-1;
	static long pose_count;
	struct render_camera saved_camera = render.camera;
	struct render_frustum saved_frustum = render.frustum;
	short saved_player = render.local_player_index;
	struct render_camera *camera = &parameters.camera;
	real_matrix4x3 turn;
	real_vector3d const up = { 0.f, 0.f, 1.f };
	real_quaternion rotation;
	real_point3d const origin = { 0.f, 0.f, 0.f };
	unsigned long now = system_milliseconds();
	real seconds = MIN((now - armor.preview.time) * .001f, 1.f), ease = 1.f - (real)exp(-seconds * 7.f), distance;
	short row = (short)PIN(armor.preview.row, 0, NUMBER_OF_ECHO_ARMOR_ROWS - 1);
	long offset = (halo_screen_width() - 640) / 2;
	long index;

	if (!armor.preview.wanted)
	{
		armor.preview.extent = 0.f;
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
		pose_count = mod_models_nodes_read(armor.pose >= 0 ? armor.pose : armor.undersuits[_body_male], pose, MAXIMUM_NODES_PER_MODEL);
	}
	if (pose_count < armor.body_tag.nodes.count)
		return;
	armor.preview.time = now;
	if (armor.preview.extent == 0.f)
	{
		armor.preview.height_seen = row_views[row].height;
		armor.preview.extent = row_views[row].extent;
		armor.preview.turn = -.5f;
	}
	armor.preview.height_seen += (row_views[row].height - armor.preview.height_seen) * ease;
	armor.preview.extent += (row_views[row].extent - armor.preview.extent) * ease;
	/* (it turns from side to side about what the row looks at; a whole
	Spartan goes round) */
	if (row_views[row].extent > .8f)
		armor.preview.turn += seconds * .55f;
	else
	{
		real wanted = row_views[row].turn + .55f * (real)sin(now * .0007f), away = wanted - armor.preview.turn;

		away -= 2.f * _pi * (real)floor(away / (2.f * _pi) + .5f);
		armor.preview.turn += away * ease * .6f;
	}

	memset(&parameters, 0, sizeof(parameters));
	camera->viewport_bounds.x0 = (short)(armor.preview.x + offset);
	camera->viewport_bounds.x1 = (short)(camera->viewport_bounds.x0 + armor.preview.width);
	camera->viewport_bounds.y0 = armor.preview.y;
	camera->viewport_bounds.y1 = (short)(armor.preview.y + armor.preview.height);
	camera->window_bounds = camera->viewport_bounds;
	camera->vertical_field_of_view = .42f;
	/* (what a view of this angle sees at a distance of 1 is half of it) */
	distance = armor.preview.extent * 2.f;
	camera->position.x = distance;
	camera->position.y = 0.f;
	camera->position.z = armor.preview.height_seen + .06f * armor.preview.extent;
	camera->forward.i = -1.f;
	camera->forward.k = -.06f * armor.preview.extent / distance;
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
	/* the panel's own color */
	parameters.fog.atmospheric_color.red = .02f;
	parameters.fog.atmospheric_color.green = .045f;
	parameters.fog.atmospheric_color.blue = .075f;

	quaternion_from_angle_and_vector(&rotation, armor.preview.turn, &up);
	matrix4x3_from_point_and_quaternion(&turn, &origin, &rotation);
	for (index = 0; index < armor.body_tag.nodes.count; index++)
		matrix4x3_multiply(&turn, &pose[index], &nodes[index]);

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
	rasterizer_models_begin(TRUE);
	render_model(
		armor.table[armor.first_tag + MAXIMUM_ARMOR_SHADERS].tag_index,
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
