#include "harness.h"
#define MAXIMUM_GAMEPADS 4
#define SPRINT_FIRE_TICKS 4
struct sprint_fire { long unit_index; long sprint_time; boolean waiting; long due_time; };
static struct sprint_fire sprint_fires[MAXIMUM_GAMEPADS] = { { NONE }, { NONE }, { NONE }, { NONE } };
static long now;
static int sprinting;
static long game_time_get(void) { return now; }
static boolean sprint_unit_sprinting(long unit_index) { return unit_index == 7 && sprinting; }
#include "under_test.inc"
/* one tick, of two input updates: whether the trigger is pulled in it */
static int tick(int held)
{
	int n, pulled = 0;
	if (sprint_fire_ends(7)) sprinting = 0;
	for (n = 0; n < 2; n++)
		pulled = sprint_fire_waits(0, 7, held) ? 0 : (held || sprint_fire_waited(0));
	now++;
	return pulled;
}
int main(int argc, char **argv)
{
	int n, pulls;
	now = 100;
	CHECK(tick(1), "a weapon that did not sprint fires at once");
	tick(0);
	sprinting = 1; for (n = 0; n < 10; n++) CHECK(!tick(0), "nothing fires by itself");
	for (n = 0; n < 4; n++) CHECK(!tick(1), "the weapon comes up first");
	CHECK(!sprinting, "the trigger ends the sprint");
	for (n = 0; n < 5; n++) CHECK(tick(1), "and goes on firing while it is held");
	CHECK(!tick(0), "until it is let go");
	for (n = 0; n < 5; n++) tick(0);
	sprinting = 1; tick(0); tick(0);
	pulls = tick(1);
	for (n = 0; n < 12; n++) pulls += tick(0);
	CHECK(pulls >= 1 && pulls <= 2, "a tap fires once the weapon is up, and stops");
	CHECK(!sprint_fire_waits(0, 9, TRUE), "another unit's weapon does not wait");
	return 0;
}
