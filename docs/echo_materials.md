# Echo Ops materials

A material is a text file that gives one of the game's model shaders normal maps
and a modern lighting model. It sits in a mod, named after the shader's tag:

    mods/<mod>/tags/characters/cyborg/shaders/armor.material.toml

The tag itself is not changed, so the map still works in the editing kit and in
other builds of the game; those draw the shader as the tag says. The game reads
a file again when it changes, within a second. A file with a mistake in it keeps
the look it had, and the log says what is wrong. Materials also work on MCC's
maps, where a mod's tags do not.

`tools/echo_ops/material_editor` has a window for editing these files. Open the
page in Microsoft Edge or Google Chrome, and pick the mod's folder.

## Keys

Textures are named by their path in the mod's `tags` folder: PNG, or DDS of DXT1,
DXT3, DXT5 or BC5 (unsigned). Every key can be left out.

| Key | Without it | |
| --- | --- | --- |
| `material_model` | `"cook_torrance"` | or `"two_lobe_phong"`, `"ggx"`, `"pbr_metallic_roughness"`, `"diffuse_only"` |
| `base_map` | the tag's base map | the color |
| `bump_map`, `bump_detail_map` | none | normal maps, green towards the texture's bottom |
| `bump_map_coefficient`, `bump_detail_coefficient` | 1 | how strong each is |
| `bump_flip_y` | false | for normal maps with green towards the top |
| `material_texture` | none | the shine of each spot, as `material_texture_layout` says |
| `material_texture_layout` | `"halo3"` | `"halo3"`: red specular, green albedo blend, blue environment, alpha roughness. `"halo4"` (a control map): red specular, green gloss, blue reflection. `"halo4_color"` (a multiplayer Spartan's control map): red specular, green the paint's brightness, blue gloss, alpha what is painted: 1 the primary color, a half the secondary, 0 neither. `"gltf"`: green roughness, blue metallic |
| `gloss_power_range` | `[2, 5]` | halo4: the highlight's power at gloss 0 and 1, as powers of two |
| `diffuse_coefficient`, `albedo_color` | 1, white | multiply the color |
| `specular_coefficient` | 1 | all of the shine |
| `analytical_specular_contribution`, `environment_map_specular_contribution`, `area_specular_contribution` | 1, 1, 0.15 | the shine of lights, of the shader's reflection cube map, and of light from everywhere |
| `fresnel_color`, `albedo_blend` | 0.04, 0 | what is reflected face on, and how much of the color's own tint it takes |
| `specular_tint` | white | multiplies it |
| `roughness`, `metallic` | 0.4, 0 | |
| `normal_specular_tint`, `normal_specular_power`, `glancing_specular_tint`, `glancing_specular_power`, `fresnel_curve_steepness`, `albedo_specular_tint_blend` | white, 20, white, 10, 5, 0 | two_lobe_phong's highlights, face on and at the edge |
| `rim_fresnel_coefficient`, `rim_fresnel_color`, `rim_fresnel_power` | 0, white, 3 | light around the outline |
| `self_illum_map`, `self_illum_color`, `self_illum_intensity` | none, white, 1 with a map | glow: all of the surface's, if there is an intensity but no map |
| `change_color_map` | none | red takes the player's color, green the second color |
| `change_color_green` | false | the color's green is paint: it takes the primary color, unless that is the default |
| `object_color` | `"none"` | tints all of it with the player's `"primary"`, `"secondary"`, `"visor"` or `"lights"` color. `"techsuit"` tints nothing: the paint of `halo4_color` or `change_color_green` is then the techsuit's color |
| `specular_mask_from_base_alpha` | false | the color's alpha masks the shine |
| `base_map_scale`, `bump_map_scale`, `bump_detail_map_scale`, `material_texture_scale` | `[1, 1]` | repeats |

A color can be over 1. The names follow Halo 3's shaders; the code is this
project's own.

## Limits

- Model shaders (`shader_model`) only, for now: not the level's own surfaces.
- The driver has to offer 22 textures a draw. Without them, and in the OpenGL ES
  builds, the map's own shaders are drawn. (A model with a material is lit for
  each pixel whatever `display.per_pixel_lighting` says.)
- A reflection needs a shader with a reflection cube map. A shader without a
  multipurpose map glows and reflects all over, as in the original game.

## Code

`port/linux/game/echo_materials.c` finds the shader a draw has,
`port/linux/src/echo_material.c` reads the files and writes the GLSL, and
`nv2a_psh.c` puts it in the model pixel shader.

## Models of more bones

`inverse_kinematics_large_model` (`objects.c`) keeps a hand on a weapon or a
steering wheel for models of 44 nodes or more, whose arms need not point along
their x axis and whose hands have fingers. Halo's own models use the original.
