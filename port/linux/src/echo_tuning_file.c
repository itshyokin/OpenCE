/*
ECHO_TUNING_FILE.C

See echo_tuning_file.h. The game's own code reads neither TOML nor folders.
*/

#include "echo_tuning_file.h"

#include "platform.h"
#include "port_config.h"
#include "port_mods.h"
#include "tomlc17.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TUNING_FILE "echo_ops\\tuning.toml"
#define MAXIMUM_FILE (1024 * 1024)

static unsigned long read_size, read_stamp[2];

static void file_now(const char *map, long *file, unsigned long *size, unsigned long stamp[2])
{
	*size = stamp[0] = stamp[1] = 0;
	*file = port_mods_file_find(TUNING_FILE, map);
	if (*file >= 0 && !port_mods_file_stamp(*file, size, stamp))
	{
		*size = stamp[0] = stamp[1] = 0;
		*file = -1;
	}
}

int echo_tuning_file_changed(const char *map)
{
	unsigned long size, stamp[2];
	long file;

	file_now(map, &file, &size, stamp);
	return size != read_size || stamp[0] != read_stamp[0] || stamp[1] != read_stamp[1];
}

int echo_tuning_file_read(const char *map, void (*each)(const char *table, const char *key, double value))
{
	toml_result_t result;
	char *text;
	long file;
	int count = 0, index, inner;

	file_now(map, &file, &read_size, read_stamp);
	if (file < 0 || !read_size)
		return 0;
	if (read_size > MAXIMUM_FILE || !(text = malloc(read_size + 1)))
		return -1;
	if (!port_mods_file_read(file, 0, text, read_size))
	{
		/* (being written: asked again) */
		read_size = 0;
		free(text);
		return -1;
	}
	text[read_size] = 0;
	result = toml_parse(text, (int)read_size);
	free(text);
	if (!result.ok)
	{
		platform_log("tuning: %s: %s", port_mods_file_path(file), result.errmsg);
		toml_free(result);
		return -1;
	}
	for (index = 0; index < result.toptab.u.tab.size; index++)
	{
		toml_datum_t table = result.toptab.u.tab.value[index];

		if (table.type != TOML_TABLE)
			continue;
		for (inner = 0; inner < table.u.tab.size; inner++)
		{
			toml_datum_t value = table.u.tab.value[inner];
			double number;

			if (value.type == TOML_FP64)
				number = value.u.fp64;
			else if (value.type == TOML_INT64)
				number = (double)value.u.int64;
			else if (value.type == TOML_STRING && value.u.s[0] == '#' && strlen(value.u.s) == 7)
				number = (double)strtoul(value.u.s + 1, NULL, 16);
			else
				continue;
			if (!isfinite(number))
				continue;
			each(result.toptab.u.tab.key[index], table.u.tab.key[inner], number);
			count++;
		}
	}
	toml_free(result);
	return count;
}

void echo_tuning_values_write(const char *map, const char *text, unsigned long size)
{
	char folder[1024], path[1200];
	char *had;
	size_t had_size = 0;
	FILE *out;

	config_folder(folder, sizeof(folder));
	snprintf(path, sizeof(path), "%secho_ops_values", folder);
	SDL_CreateDirectory(path);
	snprintf(path, sizeof(path), "%secho_ops_values/%s.json", folder, map);
	had = config_file_read(path, &had_size);
	if (had && had_size == size && !memcmp(had, text, size))
	{
		free(had);
		return;
	}
	free(had);
	out = fopen(path, "wb");
	if (!out)
		return;
	fwrite(text, 1, size, out);
	fclose(out);
}
