#!/usr/bin/env python3
"""Echo Ops: Blood Canyon - Blood Gulch copied under its own name, as a solo
playtest level with AI. Usage: make.py <invader folder> <tags out> <tags in>..."""
import math, os, shutil, subprocess, sys
INV, OUT, *SRC = sys.argv[1:]
NEW = 'levels/echo_ops/blood_canyon'
OLD = 'levels/test/bloodgulch'
SCN = NEW + '/blood_canyon.scenario'

def find(name):
    return next(os.path.join(s, name) for s in SRC if os.path.exists(os.path.join(s, name)))
def copy(name, new=None):
    to = os.path.join(OUT, new or name); os.makedirs(os.path.dirname(to), exist_ok=True)
    shutil.copy(find(name), to); os.chmod(to, 0o644)
def edit(tag, *ops):
    r = subprocess.run([INV + '/invader-edit', '-t', OUT, *map(str, ops), tag.replace('/', '\\')],
                       capture_output=True, text=True)
    if r.returncode or 'rror' in r.stderr + r.stdout: sys.exit(f'{tag}: {ops[:6]}...\n{r.stdout[-600:]}{r.stderr[-900:]}')
    return r.stdout.strip()
class Ops(list):
    def set(s, k, v): s += ['-S', k, v if isinstance(v, str) else ','.join(map(str, v)) if isinstance(v, (tuple, list)) else v]
    def add(s, k, n): s += ['-I', k, n, 'end']

shutil.rmtree(OUT, ignore_errors=True)
copy(OLD + '/bloodgulch.scenario', SCN)
copy(OLD + '/bloodgulch.scenario_structure_bsp', NEW + '/blood_canyon.scenario_structure_bsp')
# two of the game's own tags name a bitmap or a location that is not there
copy('vehicles/scorpion/headlights scorpion.lens_flare')
edit('vehicles/scorpion/headlights scorpion.lens_flare', '-S', 'reflections[0].bitmap_index', 0)
copy('vehicles/scorpion/secondary fire bullet.effect')
edit('vehicles/scorpion/secondary fire bullet.effect', '-S', 'events[*].particles[*].location', 0)

o = Ops()
o.set('type', 'singleplayer')
o.set('structure_bsps[0].structure_bsp', (NEW + '/blood_canyon.scenario_structure_bsp').replace('/', '\\'))
# vehicles: one of each by the red base, Covenant ones by the blue
keep = {1, 4, 6, 14, 18, 3, 11, 19}
for i in range(27, -1, -1):
    if i not in keep: o += ['-E', f'vehicles[{i}]']
o += ['-E', 'player_starting_locations[*]']
edit(SCN, *o)

# the Halo 4 Chief, when his tags are among the folders given
CHIEF = any(os.path.exists(os.path.join(s, 'characters/echo_ops/chief/chief.biped')) for s in SRC)
if CHIEF:
    copy('globals/globals.globals')
    edit('globals/globals.globals', '-S', 'player_information[0].unit', r'characters\echo_ops\chief\chief.biped')
    edit('globals/globals.globals', '-S', 'first_person_interface[0].first_person_hands', r'characters\echo_ops\chief\fp\fp.gbxmodel')

o = Ops()
o.add('player_starting_profile', 1)
p = 'player_starting_profile[0].'
o.set(p + 'name', 'playtest')
o.set(p + 'starting_health_modifier', 1); o.set(p + 'starting_shield_modifier', 1)
o.set(p + 'primary_weapon', r'weapons\assault rifle\assault rifle.weapon')
o.set(p + 'primary_rounds_loaded', 60); o.set(p + 'primary_rounds_reserved', 240)
o.set(p + 'secondary_weapon', r'weapons\pistol\pistol.weapon')
o.set(p + 'secondary_rounds_loaded', 12); o.set(p + 'secondary_rounds_reserved', 60)
o.set(p + 'starting_fragmentation_grenade_count', 4); o.set(p + 'starting_plasma_grenade_count', 4)
starts = [(89.5, -153.5, 0.35), (92.5, -149.4, 0.55), (91.8, -150.6, 0.65), (97.5, -148.0, 0.15)]
o.add('player_starting_locations', len(starts))
for i, s in enumerate(starts):
    k = f'player_starting_locations[{i}].'
    o.set(k + 'position', s); o.set(k + 'facing', round(math.radians(58), 4)); o.set(k + 'type_0', 'none')

# a rack of every weapon beside the start
weapons = {'assault rifle': (60, 240), 'pistol': (12, 60), 'shotgun': (12, 24), 'sniper rifle': (4, 20),
           'rocket launcher': (2, 6), 'flamethrower': (100, 200), 'plasma pistol': (0, 0), 'plasma rifle': (0, 0),
           'needler': (20, 80)}
o.add('weapon_palette', len(weapons)); o.add('weapons', len(weapons))
for i, w in enumerate(weapons):
    o.set(f'weapon_palette[{i}].name', rf'weapons\{w}\{w}.weapon')
    k = f'weapons[{i}].'
    o.set(k + 'type', i); o.set(k + 'name', 65535)
    o.set(k + 'rounds_loaded', weapons[w][0]); o.set(k + 'rounds_reserved', weapons[w][1])
    o.set(k + 'position', (round(88.0 + i * 0.5, 3), -150.2, 2.2)); o.set(k + 'rotation', (90, 0, 0))

actors = [r'characters\marine_armored\marine_armored assault rifle',
          r'characters\grunt\grunt minor plasma pistol', r'characters\grunt\grunt minor needler',
          r'characters\jackal\jackal minor plasma pistol',
          r'characters\elite\elite minor\elite minor plasma rifle',
          r'characters\elite\elite major\elite major plasma rifle']
if CHIEF: actors.append(r'characters\echo_ops\chief\spartan assault rifle')
o.add('actor_palette', len(actors))
for i, a in enumerate(actors): o.set(f'actor_palette[{i}].reference', a + '.actor_variant')

RED = [(99.2, -146.7, .15), (101, -146.2, .3), (97.5, -148, .15), (98.7, -149.7, .15), (92.5, -149.4, .55),
       (91.8, -150.6, .65), (89.5, -153.5, .35), (86.8, -157.7, .1), (102.9, -154.9, .05), (105.5, -157.5, .25),
       (98.5, -157.6, 1.7), (94.4, -156.7, 1.7)]
BLUE = [(39.6, -89.5, .15), (38, -89.6, .1), (42.5, -90.5, .25), (46.1, -88.7, .1), (48.8, -87.5, .15),
        (50.5, -86.2, .15), (52.1, -82.2, .15), (51.9, -76.4, .15), (36.9, -90.2, .15), (32.1, -88.9, .15),
        (43.9, -80.7, 1.7), (41.5, -82.8, 1.7), (38.1, -82.8, 1.7)]
MID = [(69.2, -121.5, .05), (65.2, -118.2, .45), (64.6, -120.4, .25), (67.4, -117.1, .85), (72.6, -126.3, 1.25),
       (59, -116.9, 1.85), (47, -111.4, 1.65), (82.8, -114.5, .75), (81.6, -116, .6), (68.3, -94.3, 2.15),
       (69.1, -96.1, 1.65), (41.7, -128.7, .3), (63, -136.5, 2)]
def encounter(n, name, team, squads, positions, placed):
    e = f'encounters[{n}].'
    o.set(e + 'name', name); o.set(e + 'team_index', team); o.set(e + 'search_behavior', 'tenacious')
    if not placed: o.set(e + 'flags.not_initially_created', 1)
    o.add(e + 'squads', len(squads)); o.add(e + 'firing_positions', len(positions))
    for i, q in enumerate(positions):
        o.set(e + f'firing_positions[{i}].position', q); o.set(e + f'firing_positions[{i}].group_index', 'a')
    for i, (sname, actor, normal, hard, at, face) in enumerate(squads):
        s = e + f'squads[{i}].'
        o.set(s + 'name', sname); o.set(s + 'actor_type', actor); o.set(s + 'platoon', 65535)
        o.set(s + 'initial_state', 'guarding'); o.set(s + 'maneuver_to_squad', 65535)
        for g in ('attacking', 'attacking_search', 'attacking_guard', 'defending', 'defending_search', 'defending_guard', 'pursuing'):
            o.set(s + g + '.a', 1)
        o.set(s + 'normal_diff_count', normal); o.set(s + 'insane_diff_count', hard)
        o.add(s + 'starting_locations', len(at))
        for j, q in enumerate(at):
            l = s + f'starting_locations[{j}].'
            o.set(l + 'position', q); o.set(l + 'facing', round(math.radians(face), 4))
            o.set(l + 'actor_type', 65535); o.set(l + 'command_list', 65535)
o.add('encounters', 4 if CHIEF else 3)
encounter(0, 'marines', 'human', [('squad', 0, 4, 4, RED[4:9], 130)], RED + MID, True)
encounter(1, 'patrol', 'covenant', [('grunts', 1, 3, 5, MID[0:5], -50), ('elite', 4, 1, 2, MID[5:8], -50)], MID + RED[:8], False)
encounter(2, 'base', 'covenant', [('grunts', 2, 3, 5, BLUE[0:5], -50), ('jackals', 3, 2, 4, BLUE[5:9], -50),
                                  ('elites', 4, 1, 2, BLUE[10:12], -50), ('leader', 5, 1, 1, BLUE[12:13], -50)], BLUE + MID, False)
if CHIEF: encounter(3, 'spartans', 'human', [('fireteam', 6, 2, 2, [(91.2, -150.9, 1.0), (93.4, -150.9, .9)], 215)], RED + MID, True)
edit(SCN, *o)
