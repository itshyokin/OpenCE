"""Echo Ops' sprint: a weapon that sprinted comes up before it fires, and a tap of the trigger is not lost."""
from tools.harness import build, function, read, run


def test_fire_after_a_sprint():
    source = read('port/linux/game/sprint.c')
    code = '\n'.join(function(source, name) for name in ('sprint_fire_waits', 'sprint_fire_waited', 'sprint_fire_ends'))
    status, output = run(build('echo_sprint_fire', (('under_test.inc', code),)), 'fire')
    assert status == 0, output
