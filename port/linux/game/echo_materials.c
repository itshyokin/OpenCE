/*
ECHO_MATERIALS.C

The game's side of Echo Ops' materials (port/linux/include/echo_material.h):
which model shader is being drawn, and the camera and object colors its
material reads.
*/

#include "cseries.h"
#include "cache/cache_files.h"
#include "tag_files/tag_groups.h"
#include "mods.h"
#include "echo_material.h"
#include "echo_materials.h"

char *tag_get_name(long tag_index);
char const *cache_file_loaded_map_name(void);

#define MAXIMUM_ECHO_SHADERS 512

static struct
{
	void const *shader;
	int material;
} echo_shaders[MAXIMUM_ECHO_SHADERS];
static unsigned long echo_scans = (unsigned long)-1;

/* the map's tags go (mods.c's mods_tags_unloaded) */
void echo_materials_tags_unloaded(void)
{
	memset(echo_shaders, 0, sizeof(echo_shaders));
	echo_materials_dispose();
}

/* the map's name without its folders (a mod.toml's maps have it so) */
static char const *map_name(void)
{
	char const *name = cache_file_loaded_map_name(), *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "";
}

/* the name of the tag whose definition a draw's shader is */
static char const *shader_name(void const *shader)
{
	struct tag_iterator iterator;
	long index;

	tag_iterator_new(&iterator, 'soso');
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		if (tag_get('soso', index) == shader)
			return tag_get_name(index);
	}
	return NULL;
}

void echo_materials_shader_changed(void const *shader)
{
	unsigned long slot = ((unsigned long)shader >> 4) % MAXIMUM_ECHO_SHADERS;

	if (echo_shaders[slot].shader == shader)
		echo_shaders[slot].shader = NULL;
}

void echo_materials_draw_begin(struct shader const *shader, real const *camera, real const *colors)
{
	unsigned long slot = ((unsigned long)shader >> 4) % MAXIMUM_ECHO_SHADERS;

	if (echo_scans != port_mods_scans())
	{
		echo_scans = port_mods_scans();
		echo_materials_tags_unloaded();
	}
	/* most maps, and most players, have none */
	if (!port_mods_played() || !shader)
		return;
	if (echo_shaders[slot].shader != shader)
	{
		echo_shaders[slot].shader = shader;
		echo_shaders[slot].material = echo_material_find(shader_name(shader), map_name());
	}
	if (echo_shaders[slot].material)
		echo_material_begin(echo_shaders[slot].material, camera, (float const (*)[3])colors);
}

void echo_materials_draw_end(void)
{
	echo_material_end();
}
