/*
MCC_MENU.C

Echo Ops starts without the Xbox disc: with no Xbox maps, the menus' map is
the one of the Halo 1 in the installed Master Chief Collection, which has
the scene, fonts and music the menus need, read by the MCC loader. The menus
drawn over it are the game's own (menu_tags.c), as over the Xbox's.

MCC's Halo 1 maps are the package _halo1 (port/linux/src/steam_workshop.c).
*/

#include "cseries.h"
#include "mcc_menu.h"

#include <stdio.h>
#include <string.h>

int platform_mcc_menu(void);

#define MCC_STOCK_PREFIX "mcc_maps\\_halo1\\"
#define MCC_MENU_LEVEL_NAME MCC_STOCK_PREFIX "ui"

boolean mcc_menu_level(
	char const *name)
{
	return name != NULL && !csstrcasecmp(name, MCC_MENU_LEVEL_NAME);
}

boolean mcc_menu_stock_level(
	char const *name)
{
	return name != NULL && !_strnicmp(name, MCC_STOCK_PREFIX, sizeof(MCC_STOCK_PREFIX) - 1);
}

char const *mcc_menu_map_name(
	char const *xbox_name)
{
	return platform_mcc_menu() ? MCC_MENU_LEVEL_NAME : xbox_name;
}

/* the campaign, in order */
static char const *const campaign_levels[] =
{
	"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"
};

char const *mcc_menu_campaign_level(
	char const *name)
{
	static char level[64];
	char const *file = strrchr(name, '\\');
	short index;

	if (file == NULL || _strnicmp(name, "levels\\", 7) || !platform_mcc_menu())
		return name;
	for (index = 0; index < NUMBEROF(campaign_levels); index++)
	{
		if (!csstrcasecmp(file + 1, campaign_levels[index]))
		{
			snprintf(level, sizeof(level), MCC_STOCK_PREFIX "%s", campaign_levels[index]);
			return level;
		}
	}
	return name;
}

int mcc_menu_next_level(
	char const *name,
	char next[64])
{
	short index;

	next[0] = 0;
	if (!mcc_menu_stock_level(name))
		return 0;
	name += sizeof(MCC_STOCK_PREFIX) - 1;
	for (index = 0; index + 1 < NUMBEROF(campaign_levels); index++)
	{
		if (!csstrcasecmp(name, campaign_levels[index]))
		{
			snprintf(next, 64, MCC_STOCK_PREFIX "%s", campaign_levels[index + 1]);
			return 1;
		}
	}
	return 0;
}

char const *mcc_menu_multiplayer_map(
	short index)
{
	static char const *const maps[] =
	{
		"_halo1\\beavercreek", "_halo1\\bloodgulch", "_halo1\\boardingaction", "_halo1\\carousel",
		"_halo1\\chillout", "_halo1\\damnation", "_halo1\\dangercanyon", "_halo1\\deathisland",
		"_halo1\\gephyrophobia", "_halo1\\hangemhigh", "_halo1\\icefields", "_halo1\\infinity",
		"_halo1\\longest", "_halo1\\prisoner", "_halo1\\putput", "_halo1\\ratrace", "_halo1\\sidewinder",
		"_halo1\\timberland", "_halo1\\wizard"
	};

	return platform_mcc_menu() && index >= 0 && index < NUMBEROF(maps) ? maps[index] : NULL;
}

char const *mcc_menu_multiplayer_level(
	char const *name)
{
	static char level[64];
	char const *file = strrchr(name, '\\');
	short index;

	if (file == NULL || _strnicmp(name, "levels\\", 7))
		return name;
	for (index = 0; mcc_menu_multiplayer_map(index); index++)
	{
		if (!csstrcasecmp(file, strrchr(mcc_menu_multiplayer_map(index), '\\')))
		{
			snprintf(level, sizeof(level), "mcc_maps\\%s", mcc_menu_multiplayer_map(index));
			return level;
		}
	}
	/* (co-op plays the campaign's) */
	return mcc_menu_campaign_level(name);
}
