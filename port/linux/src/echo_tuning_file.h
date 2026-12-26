/*
ECHO_TUNING_FILE.H

The files of Echo Ops' tuning, for echo_tuning.c: a mod's
tags/echo_ops/tuning.toml, and the map's own numbers for the editor.
*/

#ifndef ECHO_TUNING_FILE_H
#define ECHO_TUNING_FILE_H

/* whether the file (or that there is none) is another than when it was last
read */
int echo_tuning_file_changed(const char *map);
/* each number of the file: its table's name, its key, and it ("#RRGGBB" is a
number too). How many there were; -1 for a file with a mistake in it */
int echo_tuning_file_read(const char *map, void (*each)(const char *table, const char *key, double value));
/* writes echo_ops_values/<map>.json beside config.toml, unless it is there
as it is */
void echo_tuning_values_write(const char *map, const char *text, unsigned long size);

#endif
