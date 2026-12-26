/* Controller-owned configuration. Empty/invalid layouts retain the profile.
 * Stored names describe physical positions; artwork preferences never affect input. */
#include "controller_remap.h"
#include "controller_buttons.h"
#include "port_config.h"
#include <stdio.h>
#include <string.h>

unsigned char const controller_remap_controls[CONTROLLER_REMAP_GAME_ACTIONS] = {0,1,2,3,4,5,6,7,10,11};
static unsigned char const remap_buttons[CONTROLLER_REMAP_BUTTONS] = {0,1,2,3,4,5,6,7,14,15,8,9,10,11,13};
static char const *const remap_names[] = {"south","east","west","north","rb","lb","lt","rt","ls","rs",
    "dpad_up","dpad_down","dpad_left","dpad_right","back"};

/* MCC's layouts for Halo: Combat Evolved: jump, grenade type, use and reload,
 * weapon, melee, flashlight, grenade, fire, crouch, zoom; and the button that
 * equipment and armor abilities have in the later games, which sprints (UNBOUND:
 * the layout has none to spare) */
static struct { char const *name; unsigned char buttons[CONTROLLER_REMAP_GAME_ACTIONS]; unsigned char ability; } const remap_presets[] =
{
    {"universal_recon", {0,11,4,3,1,8,6,7,14,15}, 2},
    {"universal_reclaimer", {0,11,2,3,4,8,6,7,1,15}, 5},
    {"universal_zoom_and_shoot", {0,11,2,3,15,5,4,7,1,6}, 14},
    {"universal_bump_and_jump", {5,0,1,3,4,8,6,7,14,15}, 2},
    {"universal_green_thumbs", {0,11,2,3,15,5,6,7,1,4}, 14},
    {"mcc_default", {0,1,2,3,4,5,6,7,14,15}, CONTROLLER_REMAP_UNBOUND},
    {"mcc_bumper_jumper", {5,0,1,3,4,8,6,7,14,15}, 2},
    {"mcc_boxer", {0,4,2,3,6,5,1,7,14,15}, CONTROLLER_REMAP_UNBOUND},
    {"mcc_green_thumbs", {0,1,2,3,15,5,6,7,14,4}, CONTROLLER_REMAP_UNBOUND},
    {"mcc_recon", {0,2,4,3,1,5,6,7,14,15}, CONTROLLER_REMAP_UNBOUND},
    {"mcc_hero", {0,5,4,3,1,2,6,7,14,15}, CONTROLLER_REMAP_UNBOUND}
};

/* input.controller_layout's buttons: 0 for "classic", the profile's */
static int controller_remap_preset(unsigned char *buttons, unsigned char *ability)
{
    char const *name = config_string("input.controller_layout");
    int i;
    for (i = 0; i < (int)(sizeof(remap_presets) / sizeof(remap_presets[0])); i++)
    {
        if (strcmp(name, remap_presets[i].name)) continue;
        controller_remap_defaults(buttons);
        memcpy(buttons, remap_presets[i].buttons, CONTROLLER_REMAP_GAME_ACTIONS);
        controller_remap_complete(buttons);
        *ability = remap_presets[i].ability;
        return 1;
    }
    return 0;
}

void controller_remap_defaults(unsigned char *buttons)
{
    static unsigned char const defaults[CONTROLLER_REMAP_ACTIONS] = {
        0,4,2,3,1,5,6,7,14,15, 13,255,255,9,10,11, 8,255,255,255, 8,9,15,7,6,4
    };
    memcpy(buttons, defaults, sizeof(defaults));
}

/* Presets and older saves own the first ten actions. Their buttons take
 * priority over newly exposed defaults, notably D-pad Left in Recon. */
void controller_remap_complete(unsigned char *buttons)
{
    int i, j;
    for (i = CONTROLLER_REMAP_GAME_ACTIONS; i < PAD_CAMERA_FASTER; i++)
        if (buttons[i] != CONTROLLER_REMAP_UNBOUND)
            for (j = 0; j < i; j++)
                if (buttons[i] == buttons[j]) { buttons[i] = CONTROLLER_REMAP_UNBOUND; break; }
}

int controller_remap_conflict(unsigned char const *buttons, int action, int button)
{
    int i, first, end;
    if (action < 0 || action >= CONTROLLER_REMAP_ACTIONS || button == CONTROLLER_REMAP_UNBOUND) return -1;
    first = action >= PAD_CAMERA_FASTER ? PAD_CAMERA_FASTER : 0;
    end = action >= PAD_CAMERA_FASTER ? CONTROLLER_REMAP_ACTIONS : PAD_CAMERA_FASTER;
    for (i = first; i < end; i++) if (i != action && buttons[i] == button) return i;
    return -1;
}

static int valid_button(int button)
{
    int i;
    if (button == CONTROLLER_REMAP_UNBOUND) return 1;
    for (i = 0; i < CONTROLLER_REMAP_BUTTONS; i++) if (remap_buttons[i] == button) return 1;
    return 0;
}

char const *controller_remap_setting(short port)
{
    static char const *const settings[] = {"input.controller_p1", "input.controller_p2",
        "input.controller_p3", "input.controller_p4"};
    return port >= 0 && port < 4 ? settings[port] : NULL;
}

int controller_remap_parse(char const *text, unsigned char *buttons)
{
    unsigned char parsed[CONTROLLER_REMAP_ACTIONS];
    int action, i, count;
    if (!text || !*text) return 0;
    count = !strncmp(text, "v3:", 3) ? CONTROLLER_REMAP_ACTIONS :
        !strncmp(text, "v2:", 3) ? 25 : CONTROLLER_REMAP_GAME_ACTIONS;
    if (count != CONTROLLER_REMAP_GAME_ACTIONS) text += 3;
    controller_remap_defaults(parsed);
    for (action = 0; action < count; action++)
    {
        size_t length = strcspn(text, ",");
        int button = CONTROLLER_REMAP_UNBOUND;
        if (length != 7 || strncmp(text, "unbound", 7))
        {
            for (i = 0; i < CONTROLLER_REMAP_BUTTONS; i++)
                if (strlen(remap_names[i]) == length && !strncmp(text, remap_names[i], length)) break;
            if (i == CONTROLLER_REMAP_BUTTONS) return 0;
            button = remap_buttons[i];
        }
        for (i = action >= PAD_CAMERA_FASTER ? PAD_CAMERA_FASTER : 0; i < action; i++)
            if (button != CONTROLLER_REMAP_UNBOUND && parsed[i] == button) return 0;
        parsed[action] = (unsigned char)button;
        text += length;
        if (action < count - 1) { if (*text++ != ',') return 0; }
        else if (*text) return 0;
    }
    if (count == CONTROLLER_REMAP_GAME_ACTIONS) controller_remap_complete(parsed);
    /* Older debug layouts keep their buttons if RB is already assigned. */
    if (count < CONTROLLER_REMAP_ACTIONS &&
        controller_remap_conflict(parsed, PAD_CAMERA_CYCLE, parsed[PAD_CAMERA_CYCLE]) >= 0)
        parsed[PAD_CAMERA_CYCLE] = CONTROLLER_REMAP_UNBOUND;
    memcpy(buttons, parsed, sizeof(parsed));
    return 1;
}

void controller_remap_format(unsigned char const *buttons, char *text, unsigned int size)
{
    unsigned int used = 3;
    int action, i;
    if (!size) return;
    *text = 0;
    if (size < 4) return;
    strcpy(text, "v3:");
    for (action = 0; action < CONTROLLER_REMAP_ACTIONS; action++)
    {
        char const *name = "unbound";
        if (!valid_button(buttons[action]) || controller_remap_conflict(buttons, action, buttons[action]) >= 0)
        { *text = 0; return; }
        for (i = 0; i < CONTROLLER_REMAP_BUTTONS; i++)
            if (remap_buttons[i] == buttons[action]) { name = remap_names[i]; break; }
        if (used + strlen(name) + 2 > size) { *text = 0; return; }
        used += (unsigned int)snprintf(text + used, size - used, "%s%s", action ? "," : "", name);
    }
}

static unsigned char remap_abilities[4];

int controller_remap_read(short port, unsigned char *buttons)
{
    static unsigned long read_at = (unsigned long)-1;
    static unsigned char layouts[4][CONTROLLER_REMAP_ACTIONS];
    static int valid[4];
    int i;
    if (port < 0 || port >= 4) return 0;
    if (read_at != config_changes())
    {
        for (i = 0; i < 4; i++)
        {
            char const *text = config_string(controller_remap_setting((short)i));
            remap_abilities[i] = CONTROLLER_REMAP_UNBOUND;
            valid[i] = controller_remap_parse(text, layouts[i]);
            if (valid[i] && i && strncmp(text, "v2:", 3) && strncmp(text, "v3:", 3))
            {
                layouts[i][PAD_CHAT] = CONTROLLER_REMAP_UNBOUND;
                layouts[i][PAD_FORWARD] = 8;
                controller_remap_complete(layouts[i]);
            }
            /* (a player's own layout comes before the one chosen for all) */
            if (!valid[i]) valid[i] = controller_remap_preset(layouts[i], &remap_abilities[i]);
        }
        read_at = config_changes();
    }
    if (valid[port]) memcpy(buttons, layouts[port], CONTROLLER_REMAP_ACTIONS);
    return valid[port];
}

/* the button that a layout sprints with (port/linux/game/sprint.c): MCC's for
 * armor abilities, else the left stick's, where it is free; UNBOUND: none */
static int controller_remap_sprint_button(short port)
{
    unsigned char buttons[CONTROLLER_REMAP_ACTIONS];
    int i;
    if (!controller_remap_read(port, buttons)) return CONTROLLER_REMAP_UNBOUND;
    if (remap_abilities[port] != CONTROLLER_REMAP_UNBOUND) return remap_abilities[port];
    for (i = 0; i < PAD_CAMERA_FASTER; i++)
        if (buttons[i] == 14) return CONTROLLER_REMAP_UNBOUND;
    return 14;
}

int controller_remap_sprint_bound(short port)
{
    return controller_remap_sprint_button(port) != CONTROLLER_REMAP_UNBOUND;
}

int controller_remap_sprint_held(short port)
{
    int button = controller_remap_sprint_button(port);
    return button != CONTROLLER_REMAP_UNBOUND && controller_remap_button_held(port, button);
}

void controller_remap_assign(unsigned char *buttons, int action, int button)
{
    int conflict;
    if (action < 0 || action >= CONTROLLER_REMAP_ACTIONS || !valid_button(button)) return;
    conflict = controller_remap_conflict(buttons, action, button);
    if (conflict >= 0) buttons[conflict] = CONTROLLER_REMAP_UNBOUND;
    buttons[action] = (unsigned char)button;
}

int controller_remap_cycle(int button, int direction)
{
    int i;
    for (i = 0; i < CONTROLLER_REMAP_BUTTONS && remap_buttons[i] != button; i++);
    i = (i + (direction < 0 ? CONTROLLER_REMAP_BUTTONS : 1)) % (CONTROLLER_REMAP_BUTTONS + 1);
    return i == CONTROLLER_REMAP_BUTTONS ? CONTROLLER_REMAP_UNBOUND : remap_buttons[i];
}

char const *controller_remap_button_name(int button, int family)
{
    static char const *const labels[4][CONTROLLER_REMAP_BUTTONS] = {
        {"A","B","X","Y","RB / BLACK","LB / WHITE","LT","RT","LEFT STICK","RIGHT STICK","D-PAD UP","D-PAD DOWN","D-PAD LEFT","D-PAD RIGHT","BACK / SELECT"},
        {"A","B","X","Y","RB / BLACK","LB / WHITE","LT","RT","LEFT STICK","RIGHT STICK","D-PAD UP","D-PAD DOWN","D-PAD LEFT","D-PAD RIGHT","BACK / SELECT"},
        {"CROSS","CIRCLE","SQUARE","TRIANGLE","R1","L1","L2","R2","L3","R3","D-PAD UP","D-PAD DOWN","D-PAD LEFT","D-PAD RIGHT","TOUCHPAD / SELECT"},
        {"B","A","Y","X","R","L","ZL","ZR","LEFT STICK","RIGHT STICK","D-PAD UP","D-PAD DOWN","D-PAD LEFT","D-PAD RIGHT","BACK / SELECT"}
    };
    int i;
    if (family < 0 || family > 3) family = 0;
    for (i = 0; i < CONTROLLER_REMAP_BUTTONS; i++)
        if (remap_buttons[i] == button) return labels[family][i];
    return "UNBOUND";
}
