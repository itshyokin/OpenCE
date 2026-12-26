/*
ECHO_HUD.H

Echo Ops' own HUD (echo_hud.c, docs/echo_hud.md), instead of the level's for
the player's shield, health, weapon, grenades and motion sensor. The reticles, waypoints and messages stay the game's.
*/

#ifndef __ECHO_HUD_H
#define __ECHO_HUD_H
#pragma once

struct player_datum;

/* whether it is drawn: display.hud = "echo", and one player on the screen */
boolean echo_hud_active(void);
/* (hud_unit.c) this frame has a motion sensor, whose blips follow */
void echo_hud_motion_sensor(void);
/* (motion_sensor.c) one of them: how far to the right and down of the middle,
of the sensor's radius; `size` is the game's; an objective's is a diamond */
void echo_hud_blip(real x, real y, real size, real fade, real_rgb_color const *color, boolean objective, boolean own);
/* (and before it) whose it is, for whether it is above or below the player */
void echo_hud_blip_height(long unit_index, short local_player_index);
/* (hud_draw_screen, after the game's own) */
void echo_hud_draw(struct player_datum *player);

#endif
