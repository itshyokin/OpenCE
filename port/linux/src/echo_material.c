/*
ECHO_MATERIAL.C

Reads Echo Ops' materials and draws them (echo_material.h, and
docs/echo_materials.md for the file's keys). The keys have the names of the
Halo 3 editing kit's shader parameters, so that a material made there is
copied here number for number. The lighting itself is written from the
published models: Cook and Torrance's with Beckmann's distribution, GGX with
Smith's shadowing and Schlick's Fresnel, and a Phong lobe normalized to keep
its energy.

A normal map needs no tangents in the model: each pixel's come from how its
position and texture coordinates change across the screen.

A file or texture that changes on disk is read again while the game runs
(twice a second), which is what the material editor's live preview is.
*/

#include "echo_material.h"

#include "platform.h"
#include "port_config.h"
#include "port_mods.h"
#include "png_decode.h"
#include "tomlc17.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_GLES
int echo_material_find(const char *shader_name, const char *map) { (void)shader_name; (void)map; return 0; }
void echo_materials_dispose(void) { }
void echo_material_suit_color(const float color[3]) { (void)color; }
void echo_material_begin(int material, const float camera[3], const float colors[4][3]) { (void)material; (void)camera; (void)colors; }
void echo_material_end(void) { }
int echo_material_model(void) { return 0; }
void echo_material_emit(struct xgpu_text *text, int model, int cube) { (void)text; (void)model; (void)cube; }
void echo_material_program(unsigned int program, int *location) { (void)program; *location = -1; }
void echo_material_bind(int location) { (void)location; }
#else

#include "xgpu.h"
#include "gl.h"

#include <SDL3/SDL.h>

/* past the units that the game's textures and the shadows' maps take */
#define FIRST_UNIT 16
#define MAXIMUM_MATERIALS 512
#define MAXIMUM_TEXTURES 1024
#define CHECK_INTERVAL_MS 500
#define MAXIMUM_TEXTURE_FILE_SIZE (96UL * 1024 * 1024)

enum
{
	_echo_base_map,
	_echo_bump_map,
	_echo_bump_detail_map,
	_echo_material_texture,
	_echo_change_color_map,
	_echo_self_illum_map,
	NUMBER_OF_ECHO_MAPS
};

static const char *const map_keys[NUMBER_OF_ECHO_MAPS] =
{
	"base_map", "bump_map", "bump_detail_map", "material_texture", "change_color_map", "self_illum_map"
};
static const char *const map_uniforms[NUMBER_OF_ECHO_MAPS] =
{
	"echo_base", "echo_bump", "echo_bump_detail", "echo_material", "echo_change", "echo_illum"
};

enum { VECTORS = 18, SUIT_OBJECT_COLOR = 5, NUMBER_OF_OBJECT_COLORS = 6 };

struct echo_texture
{
	char name[256];
	GLuint texture;
	unsigned long size, stamp[2];
};

struct echo_material
{
	char name[256], map[64];
	int model;                 /* none: the file is wrong for now */
	short maps[NUMBER_OF_ECHO_MAPS]; /* textures, or -1 */
	float p[VECTORS][4];
	int object_color;          /* 0 none, else which of the object's colors + 1 */
	int green;                 /* the base map's green is paint: the primary color's */
	unsigned long size, stamp[2];
};

static struct
{
	struct echo_material *materials;
	int material_count;
	struct echo_texture *textures;
	int texture_count;
	GLuint white, flat;
	int usable;                /* 0 not asked yet, 1, -1 too few texture units */
	unsigned long long checked;
	int current;
	float suit[3];             /* the color of the suit under the armor */
} echo;

/* ---------- textures */

static unsigned long le32(const unsigned char *b) { return b[0] | b[1] << 8 | b[2] << 16 | (unsigned long)b[3] << 24; }

static GLuint texture_begin(GLint *previous)
{
	GLuint texture;

	glGetIntegerv(GL_ACTIVE_TEXTURE, previous);
	glActiveTexture(GL_TEXTURE0 + FIRST_UNIT);
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8);
	return texture;
}

static GLuint texture_solid(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	unsigned char pixel[4] = { r, g, b, a };
	GLint previous;
	GLuint texture = texture_begin(&previous);

	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	glActiveTexture((GLenum)previous);
	return texture;
}

/* a DDS file's DXT1, DXT3, DXT5 or BC5 (ATI2), with the mipmaps it has */
static int texture_dds(const unsigned char *data, unsigned long size)
{
	unsigned long height, width, levels, level, offset = 128, block = 16, code;
	GLenum format;

	if (size < 128 || memcmp(data, "DDS ", 4) || !(le32(data + 80) & 4))
		return 0;
	height = le32(data + 12);
	width = le32(data + 16);
	levels = le32(data + 28);
	code = le32(data + 84);
	if (!levels) levels = 1;
	if (!width || !height || width > 16384 || height > 16384 || levels > 15)
		return 0;
	if (code == 0x31545844) { format = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT; block = 8; }
	else if (code == 0x33545844) format = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
	else if (code == 0x35545844) format = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
	else if (code == 0x32495441 || code == 0x55354342) format = GL_COMPRESSED_RG_RGTC2;
	else return 0;
	for (level = 0; level < levels; level++)
	{
		unsigned long bytes = ((width + 3) / 4) * ((height + 3) / 4) * block;

		if (offset + bytes > size)
			break;
		glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)level, format, (GLsizei)width, (GLsizei)height, 0, (GLsizei)bytes, data + offset);
		offset += bytes;
		width = width > 1 ? width / 2 : 1;
		height = height > 1 ? height / 2 : 1;
	}
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level ? (GLint)level - 1 : 0);
	return level != 0;
}

static int texture_png(const unsigned char *data, unsigned long size)
{
	unsigned long width, height;
	unsigned char *pixels = png_decode_rgba(data, size, 0, 8192, 0, &width, &height);

	if (!pixels)
		return 0;
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glGenerateMipmap(GL_TEXTURE_2D);
	free(pixels);
	return 1;
}

static void texture_read(struct echo_texture *texture, const char *map)
{
	long file = port_mods_file_find(texture->name, map);
	unsigned long size = 0, stamp[2] = { 0, 0 };
	unsigned char *data;
	GLuint made;
	GLint previous;
	int ok = 0;

	if (file < 0 || !port_mods_file_stamp(file, &size, stamp))
	{
		if (!texture->size) platform_log("materials: %s is in no mod that is on", texture->name);
		texture->size = 1;
		return;
	}
	if (texture->size == size && !memcmp(texture->stamp, stamp, sizeof(stamp)))
		return;
	if (size > MAXIMUM_TEXTURE_FILE_SIZE || !(data = malloc(size)))
		return;
	if (!port_mods_file_read(file, 0, data, size))
	{
		/* (being written: tried again) */
		free(data);
		return;
	}
	made = texture_begin(&previous);
	ok = size > 4 && !memcmp(data, "DDS ", 4) ? texture_dds(data, size) : texture_png(data, size);
	free(data);
	if (ok)
	{
		if (texture->texture) glDeleteTextures(1, &texture->texture);
		texture->texture = made;
		platform_log("materials: %s", texture->name);
	}
	else
	{
		glDeleteTextures(1, &made);
		platform_log("materials: %s could not be read (a PNG, or a DDS of DXT1, DXT3, DXT5 or BC5)", texture->name);
	}
	glActiveTexture((GLenum)previous);
	texture->size = size;
	memcpy(texture->stamp, stamp, sizeof(stamp));
}

static short texture_get(const char *name, const char *map)
{
	struct echo_texture *texture;
	int index;

	for (index = 0; index < echo.texture_count; index++)
	{
		if (!strcmp(echo.textures[index].name, name))
			return (short)index;
	}
	if (echo.texture_count >= MAXIMUM_TEXTURES || strlen(name) >= sizeof(texture->name))
		return -1;
	if (!echo.textures && !(echo.textures = calloc(MAXIMUM_TEXTURES, sizeof(*echo.textures))))
		return -1;
	texture = &echo.textures[echo.texture_count];
	memset(texture, 0, sizeof(*texture));
	strcpy(texture->name, name);
	texture_read(texture, map);
	return (short)echo.texture_count++;
}

/* ---------- material files */

static float number(toml_datum_t table, const char *key, float otherwise)
{
	toml_datum_t value = toml_get(table, key);

	if (value.type == TOML_FP64 && isfinite(value.u.fp64)) return (float)value.u.fp64;
	if (value.type == TOML_INT64) return (float)value.u.int64;
	if (value.type == TOML_BOOLEAN) return value.u.boolean ? 1.0f : 0.0f;
	return otherwise;
}

/* up to three numbers of an array, or one number for all of them */
static void numbers(toml_datum_t table, const char *key, int count, float *out)
{
	toml_datum_t value = toml_get(table, key);
	int index;

	if (value.type == TOML_ARRAY)
	{
		for (index = 0; index < count && index < value.u.arr.size; index++)
		{
			toml_datum_t element = value.u.arr.elem[index];

			if (element.type == TOML_FP64 && isfinite(element.u.fp64)) out[index] = (float)element.u.fp64;
			else if (element.type == TOML_INT64) out[index] = (float)element.u.int64;
		}
	}
	else if (value.type == TOML_FP64 || value.type == TOML_INT64)
	{
		for (index = 0; index < count; index++)
			out[index] = number(table, key, out[index]);
	}
}

static int choice(toml_datum_t table, const char *key, const char *const *names, int count, int otherwise, const char *file)
{
	toml_datum_t value = toml_get(table, key);
	int index;

	if (value.type != TOML_STRING)
		return otherwise;
	for (index = 0; index < count; index++)
	{
		if (names[index] && !strcmp(names[index], value.u.s))
			return index;
	}
	platform_log("materials: %s: %s = \"%s\" is not one it knows", file, key, value.u.s);
	return otherwise;
}

static void material_defaults(struct echo_material *material)
{
	static const float p[VECTORS][4] =
	{
		{ 0, 0, 0, 0 },          /* 0 the camera; the milliseconds' fraction */
		{ 1, 1, 1, 1 },          /* 1 diffuse, specular, analytical, environment */
		{ .04f, .04f, .04f, .4f }, /* 2 fresnel_color, roughness */
		{ 1, 1, 1, 0 },          /* 3 specular_tint, albedo_blend */
		{ 1, 1, 1, 20 },         /* 4 normal_specular_tint, power */
		{ 1, 1, 1, 10 },         /* 5 glancing_specular_tint, power */
		{ 5, 0, 1, 0 },          /* 6 fresnel_curve_steepness, albedo_specular_tint_blend, bump_detail_coefficient, metallic */
		{ 0, 0, 0, 3 },          /* 7 rim_fresnel_color times coefficient, power */
		{ 1, 1, 1, 1 },          /* 8 base_map_scale, bump_map_scale */
		{ 1, 1, 1, 1 },          /* 9 bump_detail_map_scale, material_texture_scale */
		{ 1, 1, 1, 0 },          /* 10 self_illum_color, intensity */
		{ 0, 0, 0, 1 },          /* 11 material_texture's layout, its own base map, change colors, bump_map_coefficient */
		{ 1, 1, 1, 0 },          /* 12 the object's primary color, base_map has alpha as a mask of specular */
		{ 1, 1, 1, 1 },          /* 13 its secondary color, bump's y */
		{ 1, 1, 1, .15f },       /* 14 albedo_color, area_specular_contribution */
		{ 2, 5, 0, 0 },          /* 15 roughness from gloss: exponent's log2 least and most; self illumination by change color */
		{ 1, 1, 1, 0 },          /* 16 the object's color that object_color names */
		{ 0, 0, 0, 0 },          /* 17 whether base_map's green is repainted */
	};

	memcpy(material->p, p, sizeof(p));
}

static void material_read(struct echo_material *material)
{
	static const char *const models[NUMBER_OF_ECHO_MODELS] =
	{
		NULL, "diffuse_only", "cook_torrance", "two_lobe_phong", "ggx", "pbr_metallic_roughness"
	};
	/* what material_texture's channels are: Halo 3's (red specular, green
	albedo blend, blue environment, alpha roughness), Halo 4's control map
	(red specular, green gloss, blue reflection), or glTF's (green
	roughness, blue metallic) */
	static const char *const layouts[] = { NULL, "halo3", "halo4", "gltf", "halo4_color" };
	static const char *const object_colors[] = { "none", "primary", "secondary", "visor", "lights", "techsuit" };
	char name[300];
	unsigned long size = 0, stamp[2] = { 0, 0 };
	toml_result_t result;
	toml_datum_t table;
	char *text;
	long file;
	int index;
	float value[3];

	snprintf(name, sizeof(name), "%s.material.toml", material->name);
	file = port_mods_file_find(name, material->map);
	if (file < 0 || !port_mods_file_stamp(file, &size, stamp) || size > 256 * 1024)
	{
		material->model = _echo_model_none;
		return;
	}
	if (material->size == size && !memcmp(material->stamp, stamp, sizeof(stamp)))
		return;
	if (!(text = malloc(size + 1)))
		return;
	if (!port_mods_file_read(file, 0, text, size))
	{
		free(text);
		return;
	}
	text[size] = 0;
	material->size = size;
	memcpy(material->stamp, stamp, sizeof(stamp));
	result = toml_parse(text, (int)size);
	free(text);
	if (!result.ok)
	{
		/* (what it was is kept: an editor may be halfway through a change) */
		platform_log("materials: %s: %s", name, result.errmsg);
		return;
	}
	table = result.toptab;
	material_defaults(material);
	material->model = choice(table, "material_model", models, NUMBER_OF_ECHO_MODELS, _echo_model_cook_torrance, name);
	for (index = 0; index < NUMBER_OF_ECHO_MAPS; index++)
	{
		toml_datum_t map = toml_get(table, map_keys[index]);

		material->maps[index] = map.type == TOML_STRING && *map.u.s ? texture_get(map.u.s, material->map) : -1;
	}
#define P(v, c) material->p[v][c]
	P(1, 0) = number(table, "diffuse_coefficient", P(1, 0));
	P(1, 1) = number(table, "specular_coefficient", P(1, 1));
	P(1, 2) = number(table, "analytical_specular_contribution", P(1, 2));
	P(1, 3) = number(table, "environment_map_specular_contribution", P(1, 3));
	numbers(table, "fresnel_color", 3, material->p[2]);
	P(2, 3) = number(table, "roughness", P(2, 3));
	numbers(table, "specular_tint", 3, material->p[3]);
	P(3, 3) = number(table, "albedo_blend", P(3, 3));
	numbers(table, "normal_specular_tint", 3, material->p[4]);
	P(4, 3) = number(table, "normal_specular_power", P(4, 3));
	numbers(table, "glancing_specular_tint", 3, material->p[5]);
	P(5, 3) = number(table, "glancing_specular_power", P(5, 3));
	P(6, 0) = number(table, "fresnel_curve_steepness", P(6, 0));
	P(6, 1) = number(table, "albedo_specular_tint_blend", P(6, 1));
	P(6, 2) = number(table, "bump_detail_coefficient", P(6, 2));
	P(6, 3) = number(table, "metallic", P(6, 3));
	value[0] = value[1] = value[2] = 1.0f;
	numbers(table, "rim_fresnel_color", 3, value);
	for (index = 0; index < 3; index++)
		P(7, index) = value[index] * number(table, "rim_fresnel_coefficient", 0.0f);
	P(7, 3) = number(table, "rim_fresnel_power", P(7, 3));
	numbers(table, "base_map_scale", 2, &material->p[8][0]);
	numbers(table, "bump_map_scale", 2, &material->p[8][2]);
	numbers(table, "bump_detail_map_scale", 2, &material->p[9][0]);
	numbers(table, "material_texture_scale", 2, &material->p[9][2]);
	numbers(table, "self_illum_color", 3, material->p[10]);
	/* (with no map, the whole surface glows: only if it says how much) */
	P(10, 3) = number(table, "self_illum_intensity", material->maps[_echo_self_illum_map] >= 0 ? 1.0f : 0.0f);
	material->green = number(table, "change_color_green", 0.0f) != 0.0f;
	material->object_color = choice(table, "object_color", object_colors, NUMBER_OF_OBJECT_COLORS, 0, name);
	P(11, 0) = material->maps[_echo_material_texture] >= 0 ?
		(float)choice(table, "material_texture_layout", layouts, 5, 1, name) : 0.0f;
	P(11, 1) = material->maps[_echo_base_map] >= 0 ? 1.0f : 0.0f;
	P(11, 2) = material->maps[_echo_change_color_map] >= 0 ? 1.0f : 0.0f;
	P(11, 3) = material->maps[_echo_bump_map] >= 0 ? number(table, "bump_map_coefficient", 1.0f) : 0.0f;
	if (material->maps[_echo_bump_detail_map] < 0) P(6, 2) = 0.0f;
	P(12, 3) = number(table, "specular_mask_from_base_alpha", 0.0f);
	P(13, 3) = number(table, "bump_flip_y", 0.0f) != 0.0f ? -1.0f : 1.0f;
	numbers(table, "albedo_color", 3, material->p[14]);
	P(14, 3) = number(table, "area_specular_contribution", P(14, 3));
	numbers(table, "gloss_power_range", 2, material->p[15]);
#undef P
	toml_free(result);
	platform_log("materials: %s (%s)", name, models[material->model]);
}

/* every file again, if it is time */
static void materials_check(void)
{
	unsigned long long now = SDL_GetTicks();
	int index;

	if (now - echo.checked < CHECK_INTERVAL_MS)
		return;
	echo.checked = now;
	for (index = 0; index < echo.material_count; index++)
		material_read(&echo.materials[index]);
	for (index = 0; index < echo.texture_count; index++)
		texture_read(&echo.textures[index], echo.material_count ? echo.materials[0].map : "");
}

int echo_material_find(const char *shader_name, const char *map)
{
	struct echo_material *material;
	char name[300];
	int index;

	if (!shader_name || strlen(shader_name) >= sizeof(material->name) || echo.usable < 0)
		return 0;
	snprintf(name, sizeof(name), "%s.material.toml", shader_name);
	if (port_mods_file_find(name, map) < 0)
		return 0;
	if (!echo.usable)
	{
		GLint units = 0;

		glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
		echo.usable = units >= FIRST_UNIT + NUMBER_OF_ECHO_MAPS ? 1 : -1;
		if (echo.usable < 0)
		{
			platform_log("materials: this graphics driver has %d textures a draw, and materials need %d: the map's shaders are drawn",
				(int)units, FIRST_UNIT + NUMBER_OF_ECHO_MAPS);
			return 0;
		}
		echo.white = texture_solid(255, 255, 255, 255);
		echo.flat = texture_solid(128, 128, 255, 255);
	}
	if (!echo.materials && !(echo.materials = calloc(MAXIMUM_MATERIALS, sizeof(*echo.materials))))
		return 0;
	for (index = 0; index < echo.material_count; index++)
	{
		if (!strcmp(echo.materials[index].name, shader_name) && !strcmp(echo.materials[index].map, map ? map : ""))
			return index + 1;
	}
	if (echo.material_count >= MAXIMUM_MATERIALS)
		return 0;
	material = &echo.materials[echo.material_count];
	memset(material, 0, sizeof(*material));
	memset(material->maps, -1, sizeof(material->maps));
	strcpy(material->name, shader_name);
	snprintf(material->map, sizeof(material->map), "%s", map ? map : "");
	material_defaults(material);
	material_read(material);
	return ++echo.material_count;
}

void echo_materials_dispose(void)
{
	int index;

	for (index = 0; index < echo.texture_count; index++)
	{
		if (echo.textures[index].texture) glDeleteTextures(1, &echo.textures[index].texture);
	}
	echo.material_count = echo.texture_count = echo.current = 0;
}

void echo_material_suit_color(const float color[3])
{
	memcpy(echo.suit, color, sizeof(echo.suit));
}

void echo_material_begin(int material, const float camera[3], const float colors[4][3])
{
	struct echo_material *current;
	int index, suit;

	materials_check();
	if (material < 1 || material > echo.material_count)
		return;
	current = &echo.materials[material - 1];
	suit = current->object_color == SUIT_OBJECT_COLOR;
	for (index = 0; index < 3; index++)
	{
		current->p[0][index] = camera[index];
		current->p[12][index] = suit ? echo.suit[index] : colors ? colors[0][index] : 1.0f;
		current->p[13][index] = suit ? echo.suit[index] : colors ? colors[1][index] : 1.0f;
		current->p[16][index] = colors && current->object_color && !suit ? colors[current->object_color - 1][index] : 1.0f;
	}
	/* (white is no color of its own, and the paint's own green is as it is) */
	current->p[17][0] = current->green && suit ? 1.0f : current->green && colors &&
		(colors[0][0] < 0.995f || colors[0][1] < 0.995f || colors[0][2] < 0.995f) &&
		(fabsf(colors[0][0] - 0x5E / 255.0f) > 0.002f || fabsf(colors[0][1] - 0x6B / 255.0f) > 0.002f ||
			fabsf(colors[0][2] - 0x45 / 255.0f) > 0.002f) ? 1.0f : 0.0f;
	echo.current = current->model ? material : 0;
}

void echo_material_end(void) { echo.current = 0; }

int echo_material_model(void) { return echo.current ? echo.materials[echo.current - 1].model : _echo_model_none; }

/* ---------- drawing */

void echo_material_program(unsigned int program, int *location)
{
	int index;

	*location = glGetUniformLocation(program, "echo_p");
	if (*location < 0)
		return;
	for (index = 0; index < NUMBER_OF_ECHO_MAPS; index++)
	{
		GLint sampler = glGetUniformLocation(program, map_uniforms[index]);

		if (sampler >= 0) glUniform1i(sampler, FIRST_UNIT + index);
	}
}

void echo_material_bind(int location)
{
	const struct echo_material *material;
	GLint previous;
	int index;

	if (location < 0 || !echo.current)
		return;
	material = &echo.materials[echo.current - 1];
	glUniform4fv(location, VECTORS, material->p[0]);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &previous);
	for (index = 0; index < NUMBER_OF_ECHO_MAPS; index++)
	{
		GLuint texture = material->maps[index] >= 0 ? echo.textures[material->maps[index]].texture : 0;

		if (!texture)
			texture = index == _echo_bump_map || index == _echo_bump_detail_map ? echo.flat : echo.white;
		glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + index);
		glBindTexture(GL_TEXTURE_2D, texture);
		glBindSampler(FIRST_UNIT + index, 0);
	}
	glActiveTexture((GLenum)previous);
}

void echo_material_emit(struct xgpu_text *text, int model, int cube)
{
	xgpu_text_append(text,
		"uniform vec4 echo_p[%d];\n"
		"uniform sampler2D echo_base, echo_bump, echo_bump_detail, echo_material, echo_change, echo_illum;\n"
		/* set by the lighting: each light's direction to it and its color
		where it shines on this pixel, and the light of no direction */
		"vec3 echo_l[4], echo_c[4], echo_ambient;\n"
		"vec3 echo_linear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }\n"
		"vec2 echo_slope(sampler2D map, vec2 uv) { return texture(map, uv).xy * 2.0 - 1.004; }\n"
		/* the normal turned by the normal maps. The frame is each pixel's
		own (the change of position over that of the coordinates) */
		"vec3 echo_normal(vec3 n, vec3 position, vec2 uv)\n"
		"{\n"
		"\tfloat size = length(n);\n"
		"\tvec3 N = n / max(size, 1.0e-6);\n"
		"\tvec3 px = dFdx(position), py = dFdy(position);\n"
		"\tvec2 ux = dFdx(uv), uy = dFdy(uv);\n"
		"\tvec3 a = cross(py, N), b = cross(N, px);\n"
		"\tvec3 T = a * ux.x + b * uy.x, B = a * ux.y + b * uy.y;\n"
		"\tfloat scale = sign(dot(px, a)) * inversesqrt(max(max(dot(T, T), dot(B, B)), 1.0e-30));\n"
		"\tvec2 s = echo_slope(echo_bump, uv * echo_p[8].zw);\n"
		"\tfloat z = sqrt(max(1.0 - dot(s, s), 0.01));\n"
		"\ts *= echo_p[11].w;\n"
		"\ts += echo_slope(echo_bump_detail, uv * echo_p[9].xy) * echo_p[6].z;\n"
		"\ts.y *= echo_p[13].w;\n"
		"\treturn normalize((T * s.x + B * s.y) * scale + N * z) * size;\n"
		"}\n", VECTORS);

	xgpu_text_append(text,
		"float echo_schlick(float x) { float y = clamp(1.0 - x, 0.0, 1.0); float y2 = y * y; return y2 * y2 * y; }\n"
		"vec3 echo_specular(vec3 N, vec3 V, vec3 L, vec3 f0, vec3 f90, float m, vec2 lobe)\n"
		"{\n"
		"\tfloat nl = max(dot(N, L), 0.0), nv = max(dot(N, V), 1.0e-3);\n"
		"\tif (nl <= 0.0) return vec3(0.0);\n");
	switch (model)
	{
	case _echo_model_cook_torrance:
		xgpu_text_append(text,
			"\tvec3 H = normalize(L + V);\n"
			"\tfloat nh = max(dot(N, H), 1.0e-3), vh = max(dot(V, H), 1.0e-3), c2 = nh * nh, m2 = m * m;\n"
			"\tfloat D = exp((c2 - 1.0) / (m2 * c2)) / (m2 * c2 * c2);\n"
			"\tfloat G = min(1.0, min(2.0 * nh * nv / vh, 2.0 * nh * nl / vh));\n"
			"\treturn (f0 + (f90 - f0) * echo_schlick(vh)) * (D * G / (4.0 * nv));\n}\n");
		break;
	case _echo_model_two_lobe_phong:
		/* (m is the lobe's power) */
		xgpu_text_append(text,
			"\tfloat rl = max(dot(reflect(-V, N), L), 0.0);\n"
			"\treturn f0 * (pow(rl, m) * (m + 1.0) * 0.5 * nl);\n}\n");
		break;
	default:
		xgpu_text_append(text,
			"\tvec3 H = normalize(L + V);\n"
			"\tfloat nh = max(dot(N, H), 0.0), vh = max(dot(V, H), 0.0), a = m * m, a2 = a * a;\n"
			"\tfloat d = nh * nh * (a2 - 1.0) + 1.0;\n"
			"\tfloat vis = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1.0e-4);\n"
			"\treturn (f0 + (f90 - f0) * echo_schlick(vh)) * (a2 / (d * d) * vis * nl);\n}\n");
		break;
	}

	/* the surface: `lit` is the diffuse light as the game sums it, `t0` the
	map's own base texture, `illum` the shader's self illumination */
	xgpu_text_append(text,
		"vec3 echo_shade(vec3 lit, vec3 n, vec3 position, vec2 uv, vec4 t0)\n"
		"{\n"
		"\tvec3 N = normalize(n), V = normalize(echo_p[0].xyz - position);\n"
		"\tif (dot(N, V) < 0.0) N = normalize(N - V * (dot(N, V) * 1.01));\n"
		"\tvec4 base = echo_p[11].y > 0.5 ? texture(echo_base, uv * echo_p[8].xy) : t0;\n"
		"\tvec3 tint = echo_linear(echo_p[16].rgb), albedo = echo_linear(base.rgb) * echo_p[14].rgb;\n"
		/* (the paint's own green, 5E6B45, is 0.132 bright) */
		"\tif (echo_p[17].x > 0.5)\n"
		"\t\talbedo = mix(albedo, dot(albedo, vec3(0.21, 0.72, 0.07)) / 0.132 * echo_linear(echo_p[12].rgb), smoothstep(0.08, 0.24, (base.g - base.b) / max(base.g, 0.05)));\n"
		"\tif (echo_p[11].z > 0.5)\n"
		"\t{\n"
		"\t\tvec3 mask = texture(echo_change, uv * echo_p[8].xy).rgb;\n"
		"\t\talbedo *= mix(vec3(1.0), echo_linear(echo_p[12].rgb), mask.r) * mix(vec3(1.0), echo_linear(echo_p[13].rgb), mask.g);\n"
		"\t}\n"
		"\tfloat specular = echo_p[1].y * mix(1.0, base.a, echo_p[12].w), blend = echo_p[3].w, environment = echo_p[1].w, roughness = echo_p[2].w, metallic = echo_p[6].w, gloss = 1.0;\n"
		"\tif (echo_p[11].x > 0.5)\n"
		"\t{\n"
		"\t\tvec4 s = texture(echo_material, uv * echo_p[9].zw);\n"
		"\t\tif (echo_p[11].x < 1.5) { specular = s.r; blend = s.g; environment = s.b; roughness = s.a; }\n"
		"\t\telse if (echo_p[11].x < 2.5)\n"
		"\t\t{\n"
		/* (a gloss is a Blinn lobe's power: the roughness of the same width) */
		"\t\t\tspecular *= s.r; environment *= s.b; gloss = s.g;\n"
		"\t\t\troughness = sqrt(2.0 / (exp2(mix(echo_p[15].x, echo_p[15].y, s.g)) + 2.0));\n"
		"\t\t}\n"
		"\t\telse if (echo_p[11].x < 3.5) { roughness = s.g; metallic = s.b; }\n"
		"\t\telse\n"
		"\t\t{\n"
		/* (a multiplayer Spartan's: red specular, green the paint's own
		brightness, blue gloss, alpha what paints it: 1 the primary color,
		about a half, less in some, the secondary, 0 neither) */
		"\t\t\tspecular *= s.r; environment *= s.r; gloss = s.b;\n"
		"\t\t\troughness = sqrt(2.0 / (exp2(mix(echo_p[15].x, echo_p[15].y, s.b)) + 2.0));\n"
		"\t\t\tvec3 paint = mix(vec3(1.0), echo_linear(echo_p[13].rgb), smoothstep(0.08, 0.30, s.a));\n"
		"\t\t\tpaint = mix(paint, echo_linear(echo_p[12].rgb), smoothstep(0.62, 0.88, s.a));\n"
		"\t\t\talbedo = echo_linear(vec3(s.g)) * paint * echo_p[14].rgb;\n"
		"\t\t}\n"
		"\t}\n"
		/* a normal that turns within a pixel widens the highlight, which
		else sparkles as the model moves */
		"\tvec3 nx = dFdx(N), ny = dFdy(N);\n"
		"\tfloat turn = min(0.18, 0.5 * (dot(nx, nx) + dot(ny, ny)));\n"
		"\tfloat m = clamp(sqrt(roughness * roughness + turn), 0.05, 1.0), facing = max(dot(N, V), 0.0);\n"
		"\tvec3 f0, f90 = vec3(1.0);\n");
	switch (model)
	{
	case _echo_model_two_lobe_phong:
		xgpu_text_append(text,
			"\tfloat curve = pow(1.0 - facing, echo_p[6].x);\n"
			"\tfloat power = mix(echo_p[4].w, echo_p[5].w, curve) * mix(0.15, 1.0, gloss);\n"
			"\tf0 = mix(mix(echo_p[4].rgb, echo_p[5].rgb, curve), albedo, max(echo_p[6].y, 0.0));\n"
			"\tm = max(1.0, 1.0 / (1.0 / max(power, 1.0) + turn));\n");
		break;
	case _echo_model_pbr_metallic_roughness:
		xgpu_text_append(text,
			"\tf0 = mix(vec3(0.04), albedo, metallic) * echo_p[3].rgb;\n"
			"\talbedo *= 1.0 - metallic;\n");
		break;
	default:
		xgpu_text_append(text, "\tf0 = mix(echo_p[2].rgb, albedo, blend) * echo_p[3].rgb;\n");
		break;
	}
	xgpu_text_append(text,
		"\tf0 *= tint; f90 *= tint; albedo *= tint;\n"
		"\tvec3 color = albedo * echo_linear(lit) * echo_p[1].x;\n"
		"\tvec3 ambient = echo_linear(echo_ambient);\n");
	if (model != _echo_model_diffuse_only)
	{
		xgpu_text_append(text,
			"\tvec3 shine = vec3(0.0);\n"
			"\tfor (int i = 0; i < 4; i++)\n"
			"\t\tif (any(greaterThan(echo_c[i], vec3(0.0)))) shine += echo_specular(N, V, echo_l[i], f0, f90, m, vec2(0.0)) * echo_linear(echo_c[i]);\n"
			"\tcolor += shine * specular * echo_p[1].z;\n"
			/* the light of no direction, reflected as a dull sky's */
			"\tvec3 grazing = f0 + (max(vec3(1.0 - min(roughness, 1.0)), f0) - f0) * echo_schlick(facing);\n"
			"\tcolor += ambient * grazing * specular * echo_p[14].w;\n");
		if (cube)
			xgpu_text_append(text,
				"\tvec3 sky = echo_linear(textureLod(tex3, reflect(-V, N), min(roughness, 1.0) * 5.0).rgb);\n"
				"\tcolor += sky * grazing * environment * clamp(echo_linear(lit) * 1.5 + ambient, 0.0, 1.0);\n");
	}
	xgpu_text_append(text,
		"\tcolor += echo_p[7].rgb * pow(1.0 - facing, echo_p[7].w) * echo_linear(lit);\n"
		"\tif (echo_p[10].w > 0.0) color += echo_linear(texture(echo_illum, uv * echo_p[8].xy).rgb) * echo_p[10].rgb * echo_p[10].w * tint;\n"
		"\treturn pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));\n"
		"}\n");
}

#endif
