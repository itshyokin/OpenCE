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
