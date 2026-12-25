"""port/linux/game/sprint.c, on scenarios/walk.c's floor: a full stick held forward, with and without the sprint."""

import pytest

import runner

SECONDS = 12


def top_speed(stagekit, folder, slot, input, monkeypatch, **settings):
    """the furthest the player goes from one second to the next, once at speed"""
    launch = runner.launch
    monkeypatch.setattr(runner, "launch", lambda *args, **kwargs: launch(*args, **{**kwargs, **settings}))
    runner.generate(stagekit, "walk", folder)
    places = runner.play(folder, SECONDS, slot=slot, input=input).places()
    steps = [((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2) ** 0.5 for a, b in zip(places[3:], places[4:])]
    print(input, settings, [round(step, 3) for step in steps])
    assert steps
    return max(steps)


@pytest.mark.parametrize("settings, ratio", [
    ({}, 1.4), ({"HALO_SPRINT_SPEED": "1.8"}, 1.8), ({"HALO_SPRINT_SPEED": "9"}, 2.0), ({"HALO_SPRINT": "false"}, 1.0)])
def test_sprint(stagekit, tmp_path, monkeypatch, settings, ratio):
    if not runner.GAME.is_file():
        pytest.skip("needs the game")
    run = top_speed(stagekit, tmp_path / "run", 40, "forward", monkeypatch, **settings)
    sprint = top_speed(stagekit, tmp_path / "sprint", 41, "sprint", monkeypatch, **settings)
    assert run > 0.5
    assert sprint / run == pytest.approx(ratio, rel=0.03)
