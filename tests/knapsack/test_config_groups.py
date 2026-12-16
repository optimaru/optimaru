"""optimaru._config on a compiled SolverConfig: groups compare by their settings."""

import pytest

from optimaru import _config, knapsack


def test_configs_and_groups_compare_by_their_settings():
    first, second = knapsack.SolverConfig(), knapsack.SolverConfig()
    assert first == second and first.stop == second.stop
    assert first.stop != first.run  # another group
    assert first.stop != {}  # not a group
    second.stop.step_limit = 5
    assert first != second and first.stop != second.stop
    assert first.run == second.run


def test_a_group_is_not_hashable():
    with pytest.raises(TypeError):
        hash(knapsack.SolverConfig().stop)


def test_group_of_names_the_group_and_the_name_there():
    assert _config.group_of("step_count_limit") == ("stop", "step_limit")
    with pytest.raises(KeyError):
        _config.group_of("no_such_setting")
