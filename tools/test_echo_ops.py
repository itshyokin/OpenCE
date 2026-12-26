"""Echo Ops' materials: the game, its documentation and the editor window know
the same keys and lighting models (docs/echo_materials.md)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = (ROOT / "port/linux/src/echo_material.c").read_text(encoding="utf-8")
DOCS = (ROOT / "docs/echo_materials.md").read_text(encoding="utf-8")
EDITOR = (ROOT / "tools/echo_ops/material_editor/Echo Ops Material Editor.html").read_text(encoding="utf-8")


def game_keys():
    keys = set(re.findall(r'(?:numbers?|choice)\(table, "(\w+)"', GAME))
    maps = re.search(r"map_keys\[NUMBER_OF_ECHO_MAPS\] =\s*\{(.*?)\}", GAME, re.S).group(1)
    return keys | set(re.findall(r'"(\w+)"', maps))


def test_the_documentation_has_every_key():
    keys = game_keys()
    assert len(keys) > 35
    assert not {key for key in keys if "`%s`" % key not in DOCS}


def test_the_editor_has_every_key_and_no_other():
    controls = set(re.findall(r'\b[NCSB]\("(\w+)"', EDITOR)) | set(re.findall(r'\{k:"(\w+)"', EDITOR))
    maps = set(re.findall(r'\["(\w+_(?:map|texture))","', EDITOR))
    assert controls | maps | {"material_model"} == game_keys()


def test_the_lighting_models_are_the_same():
    names = re.search(r"NULL, (\"diffuse_only\".*?)\n", GAME).group(1)
    models = set(re.findall(r'"(\w+)"', names))
    assert len(models) == 5
    listed = re.search(r"const MODELS=(.*?);", EDITOR).group(1)
    assert set(re.findall(r'\["(\w+)"', listed)) == models
    assert all('"%s"' % model in DOCS for model in models)


ARMOR = (ROOT / "port/linux/game/echo_armor.c").read_text(encoding="utf-8")
IMPORTER = (ROOT / "tools/echo_ops/armor_importer/Echo Ops Armor Importer.html").read_text(encoding="utf-8")


def test_the_importer_writes_the_slots_that_the_game_reads():
    slots = re.search(r"slot_names\[NUMBER_OF_SLOTS\] =\s*\{(.*?)\}", ARMOR, re.S).group(1)
    slots = re.findall(r'"(\w+)"', slots)
    assert len(slots) == 6
    assert re.findall(r'\["(\w+)", "armor_', IMPORTER) == slots
    folder = re.search(r'#define ARMOR_FOLDER "(.*?)"', ARMOR).group(1).replace("\\\\", "/")
    assert 'const TO = "%s"' % folder in IMPORTER


def test_the_armor_menu_has_every_row():
    rows = re.search(r"_echo_armor_row_body = 0,(.*?)NUMBER_OF_ECHO_ARMOR_ROWS",
                     (ROOT / "port/linux/game/echo_armor.h").read_text(encoding="utf-8"), re.S).group(1)
    count = len(re.findall(r"_echo_armor_row_\w+", rows)) + 1
    screen = (ROOT / "port/assets/menus/ce/main_menu.spartan.xml").read_text(encoding="utf-8")
    assert [int(row) for row in re.findall(r'<widget name="main_menu/spartan/armor_row_(\d+)"', screen)] == list(range(count))


def test_the_importer_writes_keys_that_materials_have():
    written = set(re.findall(r"['\"`]([a-z_]+) = ", IMPORTER))
    assert len(written) > 10
    assert not written - game_keys()


def test_a_sprint_holds_the_shield_and_ignores_stun():
    damage = (ROOT / "source/objects/damage.c").read_text(encoding="utf-8")
    bipeds = (ROOT / "source/units/bipeds.c").read_text(encoding="utf-8")
    held = damage.index("shield_vitality < 1.f && sprint_unit_sprinting(object_index)")
    assert held < damage.index("shield_recharge +=")
    assert "sprint_unit_sprinting(biped_index) ? 0.f : biped->unit.body_stun" in bipeds
    config = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"game.sprint_multiplier", _config_real, "1.1"' in config


TUNING = (ROOT / "port/linux/game/echo_tuning.c").read_text(encoding="utf-8")
FIELDS = (ROOT / "port/linux/game/echo_tuning_fields.inl").read_text(encoding="utf-8")


def test_tuning_keys_are_each_one_of_their_kind():
    keys = re.findall(r'\{ _kind_(\w+), _block_\w+, "[^"]*", "(\w+)"', FIELDS)
    assert len(keys) > 70
    assert len(set(keys)) == len(keys)


def test_the_tuning_editor_knows_the_games_kinds():
    editor = (ROOT / "tools/echo_ops/tuning_editor/Echo Ops Tuning Editor.html").read_text(encoding="utf-8")
    kinds = set(re.findall(r'(?:_TAG|\'\w{4}\'|\'jpt!\'), "(\w+)" \}', TUNING))
    assert len(kinds) == 8
    assert set(re.findall(r'of\("(\w+)"\)', editor)) <= kinds
    assert "m.version!==1" in editor and r'\"version\":1' in TUNING


def test_ragdolls_can_be_tuned():
    ragdoll = (ROOT / "port/linux/game/ragdoll.c").read_text(encoding="utf-8")
    for key in ("ragdoll_push", "ragdoll_stiffness"):
        assert f'"{key}"' in TUNING and f"_echo_tune_{key}" in ragdoll


FLOOD = (ROOT / "port/linux/game/flood.c").read_text(encoding="utf-8")
CRATES = (ROOT / "port/linux/game/crates.c").read_text(encoding="utf-8")


def test_the_flood_and_crates_can_be_tuned():
    for key in ("reach", "split", "dig", "shake", "swell", "most", "health", "again"):
        assert f'"flood_{key}"' in TUNING and f"_echo_tune_flood_{key}" in FLOOD
    assert '"crate_push"' in TUNING and "_echo_tune_crate_push" in CRATES


def test_vehicles_drive_through_the_dead():
    ragdoll = (ROOT / "port/linux/game/ragdoll.c").read_text(encoding="utf-8")
    assert "object->object.type == _object_type_vehicle ||" in ragdoll.split("static void obstacles_update")[1]


def test_what_is_under_way_is_forgotten_with_a_saved_game():
    state = (ROOT / "source/saved games/game_state.c").read_text(encoding="utf-8")
    # (a level that starts again loads no state: the clock going back tells)
    for name in ("ragdoll", "flood"):
        assert "game_time_get() < last_time" in (ROOT / f"port/linux/game/{name}.c").read_text(encoding="utf-8")
    assert "flood_forget," in state and "crates_forget();" in (ROOT / "port/linux/game/ragdoll.c").read_text(encoding="utf-8")


def test_a_risen_one_is_in_no_encounter():
    call = FLOOD.split("actor_create_for_unit(")[1].split(";")[0]
    assert "variant->definition_index, NONE, NONE," in call
