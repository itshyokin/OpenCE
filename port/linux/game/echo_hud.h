/*
ECHO_HUD.H

Echo Ops' own HUD (echo_hud.c, docs/echo_hud.md), instead of the level's for
the player's shield, health, weapon and grenades and the frame of the motion
sensor. The reticles, waypoints and messages stay the game's.
*/

#ifndef __ECHO_HUD_H
#define __ECHO_HUD_H
#pragma once

struct player_datum;

/* whether it is drawn: display.hud = "echo", and one player on the screen */
boolean echo_hud_active(void);
/* (hud_unit.c) this frame, the motion sensor's blips are about this point */
void echo_hud_motion_sensor(short x, short y);
/* (hud_draw_screen, after the game's own) */
void echo_hud_draw(struct player_datum *player);

#endif
