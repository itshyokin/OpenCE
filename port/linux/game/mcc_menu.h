/*
MCC_MENU.H

Echo Ops' start from the installed Master Chief Collection (mcc_menu.c).
*/

#ifndef MCC_MENU_H
#define MCC_MENU_H

/* whether the level is MCC's menus' map */
boolean mcc_menu_level(char const *name);
/* whether it is one of MCC's own Halo 1 maps (the menus' among them) */
boolean mcc_menu_stock_level(char const *name);
/* the menus' map: MCC's when the game starts from it, else the Xbox's */
char const *mcc_menu_map_name(char const *xbox_name);

/* a campaign level the menus or the game start: MCC's copy of the Xbox's
when the game starts from MCC, else the name itself */
char const *mcc_menu_campaign_level(char const *name);
/* the same for a multiplayer level */
char const *mcc_menu_multiplayer_level(char const *name);
/* the level after one of MCC's own campaign levels: 1, or 0 after the last
or for any other level */
int mcc_menu_next_level(char const *name, char next[64]);
/* MCC's own multiplayer maps, to list with the MCC maps when the game starts
from MCC; NULL past the last */
char const *mcc_menu_multiplayer_map(short index);

#endif
