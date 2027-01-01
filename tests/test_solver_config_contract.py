"""The part of SolverConfig every use case shares (optimaru::python::bind_solver_config)."""

import copy
import json
import re
import time
from pathlib import Path

import pytest

import optimaru
from optimaru._config import grouped, set_nested
from optimaru._solve import solve_clock, solver_config

from ._build import use_case_module

SHARED_FIELDS = [
    ("stop", "time_limit_seconds"),
    ("stop", "unimproved_time_limit_seconds"),
    ("stop", "step_limit"),
    ("stop", "unimproved_step_limit"),
    ("run", "random_seed"),
    ("run", "parallel_solver_count"),
    ("acceptance", "late_acceptance_size"),
    ("run", "full_assert"),
]
# No automatic late-acceptance size: 0 is refused there, and means "auto" everywhere else.
NO_AUTO_LATE_ACCEPTANCE = {"employee_scheduling"}


def _config(use_case):
    return use_case_module(use_case).SolverConfig()


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_shared_fields_exist_and_copy(use_case):
    config = _config(use_case)
    for group, name in SHARED_FIELDS:
        assert name in dir(getattr(config, group)), f"{group}.{name}"
    config.run.random_seed = 123
    config.run.full_assert = True
    config.stop.step_limit = 7
    config.stop.unimproved_step_limit = 5
    config.stop.time_limit_seconds = 1.5
    clone = copy.copy(config)
    assert (clone.run.random_seed, clone.run.full_assert) == (123, True)
    assert (clone.stop.step_limit, clone.stop.unimproved_step_limit, clone.stop.time_limit_seconds) == (7, 5, 1.5)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_shared_fields_refuse_the_same_values_with_the_same_words(use_case):
    config = _config(use_case)
    with pytest.raises(ValueError, match=r"stop\.time_limit_seconds must be finite and >= 0"):
        config.stop.time_limit_seconds = -1
    with pytest.raises(ValueError, match=r"stop\.unimproved_time_limit_seconds must be at most 1e9 seconds"):
        config.stop.unimproved_time_limit_seconds = 1e10
    with pytest.raises(ValueError, match=r"run\.parallel_solver_count must be positive"):
        config.run.parallel_solver_count = 0
    if use_case in NO_AUTO_LATE_ACCEPTANCE:
        with pytest.raises(ValueError, match=r"acceptance\.late_acceptance_size must be positive"):
            config.acceptance.late_acceptance_size = 0
    else:
        config.acceptance.late_acceptance_size = 0
        assert config.acceptance.late_acceptance_size == 0
        with pytest.raises(ValueError, match=r"acceptance\.late_acceptance_size must be >= 0 \(0 = auto\)"):
            config.acceptance.late_acceptance_size = -1
    if "ruin_recreate" in config.GROUPS and "rewards" in dir(config.ruin_recreate):
        with pytest.raises(ValueError, match=r"ruin_recreate\.rewards must contain exactly 4 values"):
            config.ruin_recreate.rewards = [1.0]


# Their SolverConfig lets the caller choose the acceptance rule (optimaru::AcceptanceConfig).
ACCEPTANCE_USE_CASES = ["pickup_delivery", "quadratic_assignment", "semiconductor_scheduling", "vehicle_routing"]
DEFAULT_RULE = {"semiconductor_scheduling": "SIMULATED_ANNEALING"}


@pytest.mark.parametrize("use_case", ACCEPTANCE_USE_CASES)
def test_the_acceptance_rules_and_their_parameters(use_case):
    module = use_case_module(use_case)
    assert set(module.AcceptorType.__members__) == {
        "HILL_CLIMBING",
        "LATE_ACCEPTANCE",
        "ENTITY_TABU",
        "SIMULATED_ANNEALING",
        "GREAT_DELUGE",
        "STEP_COUNTING_HILL_CLIMBING",
        "RECORD_TO_RECORD_TRAVEL",
    }
    config = module.SolverConfig()
    assert config.acceptance.rule == getattr(module.AcceptorType, DEFAULT_RULE.get(use_case, "LATE_ACCEPTANCE"))
    assert config.acceptance.entity_tabu_size == 7
    assert config.acceptance.simulated_annealing_starting_temperature == (0, 0.0)
    assert config.acceptance.simulated_annealing_temperature_fraction == pytest.approx(0.01)
    assert config.acceptance.great_deluge_water_level_step == (0, 0.0)
    assert config.acceptance.step_counting_hill_climbing_size == 400
    assert (config.acceptance.record_to_record_start_gap, config.acceptance.record_to_record_end_gap) == (0.02, 0.0)

    config.acceptance.rule = module.AcceptorType.GREAT_DELUGE
    config.acceptance.entity_tabu_size = 3
    config.acceptance.simulated_annealing_starting_temperature = (1, 20.0)
    config.acceptance.simulated_annealing_temperature_fraction = 0.05
    config.acceptance.great_deluge_water_level_step = (0, 0.5)
    config.acceptance.step_counting_hill_climbing_size = 50
    config.acceptance.record_to_record_start_gap = 0.1
    clone = copy.copy(config)
    assert clone.acceptance.rule == module.AcceptorType.GREAT_DELUGE
    assert (clone.acceptance.entity_tabu_size, clone.acceptance.step_counting_hill_climbing_size) == (3, 50)
    assert clone.acceptance.simulated_annealing_starting_temperature == (1, 20.0)
    assert clone.acceptance.simulated_annealing_temperature_fraction == pytest.approx(0.05)
    assert clone.acceptance.great_deluge_water_level_step == (0, 0.5)
    assert clone.acceptance.record_to_record_start_gap == pytest.approx(0.1)


@pytest.mark.parametrize("use_case", ACCEPTANCE_USE_CASES)
@pytest.mark.parametrize(
    ("name", "value", "message"),
    [
        ("entity_tabu_size", -1, "entity_tabu_size must be >= 0"),
        ("simulated_annealing_starting_temperature", (-1, 0.0), "must be finite and >= 0"),
        ("simulated_annealing_starting_temperature", (0, float("inf")), "must be finite and >= 0"),
        ("simulated_annealing_temperature_fraction", 0, "must be finite and > 0"),
        ("simulated_annealing_temperature_fraction", float("inf"), "must be finite and > 0"),
        ("great_deluge_water_level_step", (0, -0.5), "great_deluge_water_level_step must be finite and >= 0"),
        ("great_deluge_water_level_step", (0, float("nan")), "great_deluge_water_level_step must be finite and >= 0"),
        ("step_counting_hill_climbing_size", 0, "step_counting_hill_climbing_size must be positive"),
        ("record_to_record_start_gap", -0.1, "record_to_record_start_gap must be finite and >= 0"),
        ("record_to_record_end_gap", float("nan"), "record_to_record_end_gap must be finite and >= 0"),
    ],
)
def test_the_acceptance_parameters_refuse_the_same_values_with_the_same_words(use_case, name, value, message):
    config = use_case_module(use_case).SolverConfig()
    with pytest.raises(ValueError, match=message):
        setattr(config.acceptance, name, value)


# What optimaru/_config.py adds to a config is the same code for every use case: one is enough.


def test_an_unknown_group_or_setting_is_refused():
    config = _config("knapsack")
    with pytest.raises(AttributeError, match="no group 'time_limit_seconds'"):
        config.time_limit_seconds = 1
    with pytest.raises(TypeError, match="no group 'time_limit_seconds'"):
        type(config)(time_limit_seconds=1)
    with pytest.raises(AttributeError, match="stop has no setting 'step_count_limit'"):
        config.stop.step_count_limit = 1
    with pytest.raises(ValueError, match=r"unknown solver parameter: stop\.step_count_limit"):
        set_nested(config, {"stop": {"step_count_limit": 1}})


def test_configs_and_groups_compare_by_their_settings():
    first, second = _config("knapsack"), _config("knapsack")
    assert first == second and first.stop == second.stop
    assert first.stop != first.run  # another group
    assert first.stop != {}  # not a group
    second.stop.step_limit = 5
    assert first != second and first.stop != second.stop
    assert first.run == second.run


def test_a_group_is_not_hashable():
    with pytest.raises(TypeError):
        hash(_config("knapsack").stop)


def test_the_groups_come_from_the_paths_the_settings_are_bound_under():
    """In the order of GROUPS, each with its settings as they are bound. A path without a known group is refused."""

    def compiled(*paths):
        store = {}

        def setting(path):
            return property(lambda self: store.get(path, 0), lambda self, value: store.__setitem__(path, value))

        return type("SolverConfig", (), {path: setting(path) for path in paths})

    config = grouped(compiled("run.random_seed", "stop.step_limit", "run.own"))()
    config.run.own = 3
    assert json.dumps(config.to_dict()) == '{"stop": {"step_limit": 0}, "run": {"random_seed": 0, "own": 3}}'
    for path in ("own", "nowhere.own"):
        with pytest.raises(RuntimeError, match=f"{path} is not <group>.<name>"):
            grouped(compiled(path))


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_solver_parameters_a_guide_shows_are_settings_of_its_use_case(use_case):
    """The ones its text shows in backticks; a code block is not read."""
    guide = Path(__file__).parent.parent / "docs" / "use-cases" / use_case.replace("_", "-") / "python.md"
    for shown in re.findall(r'`(\{"\w+": \{[^`]*\}\})`', guide.read_text(encoding="utf-8")):
        set_nested(_config(use_case), json.loads(shown))


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_construction_portfolio_settings(use_case):
    """construction.portfolio and construction.portfolio_seconds (construct/construction_extension.hpp):
    off and 0 by default, so a default config sends neither to the API, and the usual refusals."""
    from optimaru._api import _config_json

    config = _config(use_case)
    assert (config.construction.portfolio, config.construction.portfolio_seconds) == ("off", 0.0)
    assert "construction" not in _config_json(config)
    for mode in ("rotate", "best", "off"):
        config.construction.portfolio = mode
        assert config.construction.portfolio == mode
    config.construction.portfolio_seconds = 2.5
    assert copy.copy(config).construction.portfolio_seconds == 2.5
    with pytest.raises(ValueError, match="construction.portfolio must be 'off', 'rotate' or 'best', not 'all'"):
        config.construction.portfolio = "all"
    with pytest.raises(ValueError, match="construction.portfolio_seconds must be finite and >= 0"):
        config.construction.portfolio_seconds = -1.0
    with pytest.raises(ValueError, match="invalid solver parameter construction.portfolio"):
        set_nested(config, {"construction": {"portfolio": "sometimes"}})
    set_nested(config, {"construction": {"portfolio": "rotate", "portfolio_seconds": 1}})
    assert _config_json(config)["construction"] == {"portfolio": "rotate", "portfolio_seconds": 1.0}


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_config_made_or_copied_in_a_call_counts_its_time_limit_from_the_call(use_case):
    """optimaru._solve.stamp_start: inside a solve() call (solve_clock) a new config, and the
    copy solver_config makes of a caller's, carry the call's start on the engine's clock; a
    nested call keeps the outer start, and a config made outside a call carries none (its
    time limit counts from the engine's start)."""
    module = use_case_module(use_case)
    config_type = module.SolverConfig
    outside = config_type()
    assert outside._started_at_ns() == 0
    with solve_clock(started=time.monotonic() - 5.0):
        made = config_type()
        with solve_clock():  # an inner call: the start stays the outer one's
            copied = solver_config(config_type, outside, time_limit_seconds=3.0)
        now = config_type._clock_ns()
    for config in (made, copied):
        ago = (now - config._started_at_ns()) / 1e9
        assert 5.0 <= ago < 6.0
    assert outside._started_at_ns() == 0  # the caller's config is left alone
    assert copy.copy(made)._started_at_ns() == made._started_at_ns()
    assert "started_at" not in str(made.to_dict())  # internal: not a setting
