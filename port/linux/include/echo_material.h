/*
ECHO_MATERIAL.H

Echo Ops' materials: a text file beside a model shader's tag in a mod
(tags/<the shader's name>.material.toml) that gives it normal maps and the
lighting models Halo 3's shaders have (docs/echo_materials.md). The game's
side (port/linux/game/echo_materials.c) says which shader is being drawn;
this side (port/linux/src/echo_material.c) reads the file and its textures and
writes the GLSL.
*/
#ifndef ECHO_MATERIAL_H
#define ECHO_MATERIAL_H

/* the lighting models; the pixel shader's key holds one (0: no material) */
enum
{
	_echo_model_none = 0,
	_echo_model_diffuse_only,
	_echo_model_cook_torrance,
	_echo_model_two_lobe_phong,
	_echo_model_ggx,
	_echo_model_pbr_metallic_roughness,
	NUMBER_OF_ECHO_MODELS
};

/* the material of a shader, read or found; 0 when it has none. `map` is the
map loaded (a mod can be for some maps only) */
int echo_material_find(const char *shader_name, const char *map);
/* the tags have gone, or the mods were found again */
void echo_materials_dispose(void);
/* draws until echo_material_end have the material: the camera, and the
object's four colors (primary, secondary, visor, lights), red green blue each */
void echo_material_begin(int material, const float camera[3], const float colors[4][3]);
void echo_material_end(void);
/* object_color = "techsuit": the paint of the suit under the armor */
void echo_material_suit_color(const float color[3]);

/* ---------- the renderer's */

struct xgpu_text;

/* the lighting model of the draw being made, or _echo_model_none */
int echo_material_model(void);
/* GLSL: the uniforms and functions, the call that turns the lighting's
normal `n` (its length kept), and the whole surface's color once its lights
are known */
void echo_material_emit(struct xgpu_text *text, int model, int cube);
/* the uniforms of a program just linked, and of a draw */
void echo_material_program(unsigned int program, int *location);
void echo_material_bind(int location);

#endif
