/* The game's side of Echo Ops' materials (echo_materials.c). */
#ifndef ECHO_MATERIALS_H
#define ECHO_MATERIALS_H
struct shader;
/* a model shader's draws, seen from `camera` (x, y, z), of an object whose
four change colors are `colors` (red, green, blue each; NULL: none) */
void echo_materials_draw_begin(struct shader const *shader, real const *camera, real const *colors);
void echo_materials_draw_end(void);
void echo_materials_tags_unloaded(void);
/* a shader (of this game's own making) has another name now */
void echo_materials_shader_changed(void const *shader);
#endif
