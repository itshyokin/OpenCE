"""port/linux/game/mcc_menu.c: which of MCC's own Halo 1 maps stand in for the Xbox's."""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include <strings.h>
typedef unsigned char boolean;
#define csstrcasecmp strcasecmp
#define _strnicmp strncasecmp
#define NUMBEROF(a) (int)(sizeof(a) / sizeof(*(a)))
static int from_mcc;
int platform_mcc_menu(void) { return from_mcc; }
#include "body.c"
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void)
{
	char next[64];
	CHECK(!strcmp(mcc_menu_map_name("levels\\ui\\ui"), "levels\\ui\\ui"));
	CHECK(!strcmp(mcc_menu_campaign_level("levels\\a10\\a10"), "levels\\a10\\a10"));
	CHECK(!mcc_menu_multiplayer_map(0));
	from_mcc = 1;
	CHECK(mcc_menu_level(mcc_menu_map_name("levels\\ui\\ui")));
	CHECK(!mcc_menu_level("mcc_maps\\ui") && !mcc_menu_level("mcc_maps\\_halo1\\a10") && !mcc_menu_level(NULL));
	CHECK(!strcmp(mcc_menu_campaign_level("levels\\a10\\a10"), "mcc_maps\\_halo1\\a10"));
	CHECK(!strcmp(mcc_menu_campaign_level("custom_maps\\a10"), "custom_maps\\a10"));
	CHECK(!strcmp(mcc_menu_campaign_level("levels\\mine\\mine"), "levels\\mine\\mine"));
	CHECK(mcc_menu_next_level("mcc_maps\\_halo1\\a10", next) == 1 && !strcmp(next, "mcc_maps\\_halo1\\a30"));
	CHECK(mcc_menu_next_level("mcc_maps\\_halo1\\d40", next) == 0 && !next[0]);
	CHECK(mcc_menu_next_level("mcc_maps\\mine\\a10", next) == 0);
	CHECK(mcc_menu_multiplayer_map(18) && !mcc_menu_multiplayer_map(19) && !mcc_menu_multiplayer_map(-1));
	return 0;
}
"""


def test_mcc_menu(tmp_path):
    source = (ROOT / "port/linux/game/mcc_menu.c").read_text()
    body = "\n".join(line for line in source.splitlines() if not line.startswith("#include"))
    (tmp_path / "body.c").write_text(body)
    (tmp_path / "test.c").write_text(PROGRAM)
    subprocess.run(["clang", "-std=gnu89", "-Wall", "-Wno-char-subscripts", str(tmp_path / "test.c"), "-o",
                    str(tmp_path / "test")], check=True)
    result = subprocess.run([str(tmp_path / "test")], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
