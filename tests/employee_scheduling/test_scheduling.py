"""Correctness tests: the hand-computed reference score, plugin assembly
equivalence, incremental (delta) scoring exactness, cost shaping and hard/soft
overrides.

Requires the compiled extension: uv sync
"""

import threading
import time

import pytest

import optimaru.employee_scheduling as es
from optimaru.employee_scheduling.constraints import get_constraints
from optimaru.employee_scheduling.models import ScheduleRequest, solve_request

from ._reference import REFERENCE_SCORE, reference_schedule


@pytest.mark.parametrize("use_calculator", [False, True], ids=["built-in", "plugin"])
def test_solve_releases_the_gil_and_on_new_best_still_fires(use_calculator):
    schedule = es.make_random_roster(days=8, shifts_per_day=6, employees=9, seed=23)
    steps = []
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.3
    cfg.run.on_new_best = lambda step, score: steps.append(step)

    ticks = 0
    stop = threading.Event()

    def tick():
        nonlocal ticks
        while not stop.is_set():
            ticks += 1
            time.sleep(0.001)

    ticker = threading.Thread(target=tick)
    ticker.start()
    try:
        if use_calculator:
            es.Solver(cfg).solve(schedule, es.default_calculator())
        else:
            es.Solver(cfg).solve(schedule)
    finally:
        stop.set()
        ticker.join()

    assert steps
    assert ticks > 10


def test_solver_config_exposes_engine_knobs():
    cfg = es.SolverConfig()
    cfg.stop.step_limit = 123
    cfg.stop.unimproved_step_limit = 45
    cfg.stop.unimproved_time_limit_seconds = 0.25
    cfg.perturbation.enabled = False
    cfg.construction.employee_greedy = False
    cfg.perturbation.unimproved_steps = 50
    cfg.perturbation.min_ruin_fraction = 0.2
    cfg.perturbation.max_ruin_fraction = 0.4
    cfg.perturbation.max_ruin_count = 12
    cfg.ruin_recreate.operator_decay = 0.6
    cfg.ruin_recreate.rewards = [10.0, 5.0, 1.0, 0.0]
    cfg.perturbation.polish_steps = 20
    cfg.strategies.ruin_recreate_weight = 0.05
    cfg.strategies.ruin_recreate_max_ruin = 8
    cfg.strategies.descent_weight = 0.02
    cfg.strategies.descent_max_sweeps = 3
    cfg.moves.change_weight = 1.0
    cfg.moves.swap_weight = 0.0
    cfg.custom_moves.smart_change = True
    cfg.custom_moves.smart_change_candidate_count = 4
    cfg.custom_moves.employee_day_repair = True
    cfg.custom_moves.employee_run_repair = False
    cfg.custom_moves.employee_run_repair_max_days = 5
    cfg.custom_moves.employee_window = True
    cfg.custom_moves.employee_window_max_days = 3
    cfg.custom_moves.share = 0.15
    cfg.ruin_recreate.employee_ruin = False
    cfg.moves.or_opt_weight = 0.15

    assert cfg.stop.step_limit == 123
    assert cfg.stop.unimproved_step_limit == 45
    assert cfg.stop.unimproved_time_limit_seconds == pytest.approx(0.25)
    assert cfg.perturbation.enabled is False
    assert cfg.construction.employee_greedy is False
    assert cfg.ruin_recreate.rewards == [10.0, 5.0, 1.0, 0.0]
    assert cfg.moves.change_weight == 1.0
    assert cfg.moves.swap_weight == 0.0
    assert cfg.custom_moves.smart_change is True
    assert cfg.custom_moves.smart_change_candidate_count == 4
    assert cfg.custom_moves.employee_day_repair is True
    assert cfg.custom_moves.employee_run_repair is False
    assert cfg.custom_moves.employee_run_repair_max_days == 5
    assert cfg.custom_moves.employee_window is True
    assert cfg.custom_moves.employee_window_max_days == 3
    assert cfg.custom_moves.share == 0.15
    assert cfg.ruin_recreate.employee_ruin is False
    assert cfg.moves.or_opt_weight == 0.15
    assert cfg.strategies.ruin_recreate_weight == 0.05
    assert cfg.strategies.ruin_recreate_max_ruin == 8
    assert cfg.strategies.descent_weight == 0.02
    assert cfg.strategies.descent_max_sweeps == 3
    with pytest.raises(ValueError, match="positive"):
        cfg.acceptance.late_acceptance_size = 0
    with pytest.raises(ValueError, match="positive"):
        cfg.custom_moves.smart_change_candidate_count = 0
    with pytest.raises(ValueError, match="positive"):
        cfg.custom_moves.employee_run_repair_max_days = 0
    with pytest.raises(ValueError, match="positive"):
        cfg.custom_moves.employee_window_max_days = 0
    with pytest.raises(ValueError, match="between 0 and 1"):
        cfg.custom_moves.share = 1.1
    with pytest.raises(ValueError, match="finite and >= 0"):
        cfg.stop.unimproved_time_limit_seconds = -0.1
    with pytest.raises(ValueError, match="exactly 4"):
        cfg.ruin_recreate.rewards = [1.0, 2.0, 3.0]


def test_reference_score_is_the_hand_computed_one():
    schedule = reference_schedule()
    assert str(es.calculate_score(schedule)) == REFERENCE_SCORE


def test_default_assembly_reproduces_builtin_score():
    schedule = reference_schedule()
    assert str(es.default_calculator().score(schedule)) == REFERENCE_SCORE


def test_default_assembly_grouped_search_matches_builtin_trajectory():
    built_in = es.make_random_roster(days=8, shifts_per_day=6, employees=9, seed=23)
    plugin = es.make_random_roster(days=8, shifts_per_day=6, employees=9, seed=23)
    trajectories = []

    def solve(schedule, calculator=None):
        trajectory = []
        cfg = es.SolverConfig()
        cfg.stop.time_limit_seconds = 10.0
        cfg.stop.step_limit = 5000
        cfg.run.random_seed = 23
        cfg.custom_moves.guided = False
        cfg.perturbation.enabled = False
        cfg.run.on_new_best = lambda step, score: trajectory.append((step, str(score)))
        solver = es.Solver(cfg)
        if calculator is None:
            solver.solve(schedule)
        else:
            solver.solve(schedule, calculator)
        trajectories.append(trajectory)

    calculator = es.default_calculator()
    solve(built_in)
    solve(plugin, calculator)

    assert calculator.delta_group_count == 1
    assert trajectories[0] == trajectories[1]
    assert [s.employee_index for s in built_in.shifts] == [s.employee_index for s in plugin.shifts]
    assert str(built_in.score) == str(plugin.score)


def test_modified_default_assembly_keeps_grouping_and_custom_score():
    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=7, seed=29)
    calculator = es.DecomposedCalculator()
    for name in (
        "required_skill_cost",
        "employee_unavailability_cost",
        "shift_overlap_cost",
        "max_one_shift_per_day_cost",
        "min_rest_cost",
        "undesired_day_cost",
        "desired_day_cost",
    ):
        calculator.add(name)
    calculator.add("shift_count_imbalance_cost", weight=3.0)

    trajectory = []
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 10.0
    cfg.stop.step_limit = 5000
    cfg.run.random_seed = 29
    cfg.custom_moves.guided = False
    cfg.perturbation.enabled = False
    cfg.run.on_new_best = lambda step, score: trajectory.append((step, str(score)))
    es.Solver(cfg).solve(schedule, calculator)

    assert calculator.delta_group_count == 1
    assert trajectory
    assert trajectory[-1][1] == str(schedule.score)
    assert str(schedule.score) == str(calculator.score(schedule))


def test_structural_grouping_handles_pairwise_subsets_only_when_beneficial():
    schedule = es.make_random_roster(days=7, shifts_per_day=6, employees=8, seed=31)
    grouped = es.DecomposedCalculator([es.ShiftOverlapCost(), es.MinRestCost(min_gap_minutes=12 * 60)])
    direct_only = es.DecomposedCalculator([es.RequiredSkillCost(), es.DesiredDayCost()])

    grouped.score(schedule)
    direct_only.score(schedule)

    assert grouped.delta_group_count == 1
    assert direct_only.delta_group_count == 0


def test_constraint_totals_explain_the_score():
    schedule = reference_schedule()
    calc = es.default_calculator()
    score = calc.score(schedule)
    totals = calc.constraint_totals()
    assert len(totals) == 8  # the eight default constraints
    hard = sum(t["cost"] for t in totals if t["is_hard"])
    soft = sum(t["cost"] for t in totals if not t["is_hard"])
    assert -hard == pytest.approx(score.hard)
    assert -soft == pytest.approx(score.soft)


def test_unknown_constraint_name_raises():
    with pytest.raises(ValueError):
        es.DecomposedCalculator().add("no_such_constraint")


def test_constraint_list_equals_add_by_name():
    """The declarative form (a list of Constraint specs) must build the same
    assembly as the equivalent add(name, ...) calls."""
    schedule = reference_schedule()

    declared = es.DecomposedCalculator(
        [
            es.RequiredSkillCost(2.0),
            es.MinRestCost(0.25, level="soft"),
            es.UndesiredDayCost(level="hard"),
            es.DesiredDayCost(exponent=2.0),
            es.ShiftCountImbalanceCost(3.0),
        ]
    )
    named = es.DecomposedCalculator()
    named.add("required_skill_cost", weight=2.0)
    named.add("min_rest_cost", weight=0.25, level="soft")
    named.add("undesired_day_cost", level="hard")
    named.add("desired_day_cost", exponent=2.0)
    named.add("shift_count_imbalance_cost", weight=3.0)

    assert str(declared.score(schedule)) == str(named.score(schedule))
    assert declared.constraint_totals() == named.constraint_totals()


def test_default_constraint_list_reproduces_builtin_score():
    schedule = reference_schedule()
    calc = es.DecomposedCalculator(
        [
            es.RequiredSkillCost(),
            es.EmployeeUnavailabilityCost(),
            es.ShiftOverlapCost(),
            es.MaxOneShiftPerDayCost(),
            es.MinRestCost(),
            es.UndesiredDayCost(),
            es.DesiredDayCost(),
            es.ShiftCountImbalanceCost(),
        ]
    )
    assert str(calc.score(schedule)) == REFERENCE_SCORE


@pytest.mark.parametrize(
    "spec",
    [
        [{"name": n} for n in es.CONSTRAINT_NAMES],
        [
            {"name": "required_skill_cost", "weight": 2.0},
            {"name": "employee_unavailability_cost"},
            {"name": "shift_overlap_cost", "weight": 0.5},
            {"name": "max_one_shift_per_day_cost"},
            {"name": "min_rest_cost", "level": "soft", "weight": 0.25},
            {"name": "undesired_day_cost", "level": "hard"},
            {"name": "desired_day_cost", "weight": 0.5},
            {"name": "shift_count_imbalance_cost", "weight": 3.0},
        ],
    ],
    ids=["default", "weighted-with-overrides"],
)
def test_assembly_solve_matches_fresh_recompute(spec):
    """After a solve on the incremental (delta) plugin path, the reported
    score must equal a from-scratch recompute by an identical fresh assembly."""

    def build():
        calc = es.DecomposedCalculator()
        for kwargs in spec:
            calc.add(**kwargs)
        return calc

    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=11)
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.3
    cfg.run.random_seed = 11
    es.Solver(cfg).solve(schedule, build())
    assert str(schedule.score) == str(build().score(schedule))


def test_shaped_assembly_solves_on_the_incremental_path():
    """exponent != 1 keeps the fast path: shaping is applied on top of the
    incrementally maintained raw cost, and the result stays exact."""
    calc = es.DecomposedCalculator()
    calc.add("required_skill_cost")
    calc.add("undesired_day_cost", exponent=2.0)
    calc.add("shift_count_imbalance_cost", exponent=3.0)

    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=7)
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.3
    cfg.run.random_seed = 7
    es.Solver(cfg).solve(schedule, calc)

    fresh = es.DecomposedCalculator()
    fresh.add("required_skill_cost")
    fresh.add("undesired_day_cost", exponent=2.0)
    fresh.add("shift_count_imbalance_cost", exponent=3.0)
    assert str(schedule.score) == str(fresh.score(schedule))
    assert schedule.score.hard == 0


def test_employee_specific_moves_keep_incremental_score_exact():
    """The stronger employee-domain moves still go through Editor, so a
    solved schedule must match a fresh calculator rebuild."""

    schedule = es.make_random_roster(days=10, shifts_per_day=5, employees=9, seed=17)
    cfg = es.SolverConfig()
    cfg.run.random_seed = 17
    cfg.stop.step_limit = 1500
    cfg.stop.time_limit_seconds = 5.0
    cfg.custom_moves.smart_change = True
    cfg.custom_moves.smart_change_candidate_count = 4
    cfg.custom_moves.employee_day_repair = True
    cfg.custom_moves.employee_run_repair = True
    cfg.custom_moves.employee_run_repair_max_days = 3
    cfg.custom_moves.employee_window = True
    cfg.custom_moves.employee_window_max_days = 3
    cfg.ruin_recreate.employee_ruin = True
    es.Solver(cfg).solve(schedule, es.default_calculator())

    assert str(schedule.score) == str(es.default_calculator().score(schedule))


@pytest.mark.parametrize(
    "descent,as_move",
    [(0.05, 0.0), (0.0, 0.15), (0.05, 0.15), (0.3, 0.4)],
    ids=["descent", "destroy-repair-as-move", "both", "both-heavy"],
)
def test_search_strategies_keep_incremental_score_exact(descent, as_move):
    """Best-improvement descent and destroy-repair-as-a-move both mutate through
    multi-step sequences — a descent sweep restores every trial value before
    committing the best one, and a rejected destroy-repair is rolled back from a
    whole-solution snapshot. Rollback is where a bug would hide, so the solved
    score has to survive a fresh calculator rebuild."""

    schedule = es.make_random_roster(days=10, shifts_per_day=5, employees=9, seed=23)
    cfg = es.SolverConfig()
    cfg.run.random_seed = 23
    cfg.stop.time_limit_seconds = 2.0
    cfg.strategies.descent_weight = descent
    cfg.strategies.ruin_recreate_weight = as_move
    cfg.perturbation.unimproved_steps = 200
    cfg.perturbation.polish_steps = 50
    es.Solver(cfg).solve(schedule, es.default_calculator())

    assert str(schedule.score) == str(es.default_calculator().score(schedule))


def test_squared_shaping_matches_hand_computation():
    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    for emp in schedule.employees:  # the random roster has no undesired dates
        emp.undesired_dates = {1, 4}
    for i, shift in enumerate(schedule.shifts):
        shift.employee_index = i % len(schedule.employees)

    calc = es.DecomposedCalculator()
    calc.add("undesired_day_cost", exponent=2.0)
    calc.score(schedule)
    (total,) = calc.constraint_totals()

    per_employee = {}
    for shift in schedule.shifts:
        emp = schedule.employees[shift.employee_index]
        if (shift.start // es.MINUTES_PER_DAY) in emp.undesired_dates:
            per_employee[shift.employee_index] = per_employee.get(shift.employee_index, 0) + shift.end - shift.start
    assert total["cost"] == pytest.approx(sum(v * v for v in per_employee.values()))
    assert total["cost"] > 0


def test_desired_shift_matches_day_and_location_and_shapes_per_employee():
    """The location preference is counted by exact (day, location).

    Two Location A matches for the first worker give raw cost -2.  The same day
    at Location B, the same location on another day, and a match assigned to the
    second worker contribute zero.  Weight 1.5 and exponent 2 therefore produce
    1.5 * -(2**2) = -6.
    """
    first = es.Employee("Worker 01")
    first.desired_shifts = {(2, "Location A")}
    second = es.Employee("Worker 02")
    shifts = [
        es.Shift("match-1", es.minutes(2, 8), es.minutes(2, 10), "Location A"),
        es.Shift("match-2", es.minutes(2, 11), es.minutes(2, 13), "Location A"),
        es.Shift("wrong-location", es.minutes(2, 14), es.minutes(2, 16), "Location B"),
        es.Shift("wrong-day", es.minutes(3, 8), es.minutes(3, 10), "Location A"),
        es.Shift("other-worker", es.minutes(2, 16), es.minutes(2, 18), "Location A"),
    ]
    for shift, employee in zip(shifts, [0, 0, 0, 0, 1], strict=True):
        shift.employee_index = employee
    schedule = es.EmployeeSchedule([first, second], shifts)

    calc = es.DecomposedCalculator([es.DesiredShiftCost(weight=1.5, exponent=2.0)])
    result = calc.score(schedule)
    (total,) = calc.constraint_totals()

    assert total == {
        "name": "desired_shift_cost",
        "label": "",
        "cost": pytest.approx(-6.0),
        "level": "soft",
        "is_hard": False,
    }
    assert result.hard == 0
    assert result.soft == pytest.approx(6.0)


def _week_roster():
    """14 days x 1 shift/day (8h, day 0..13), 2 employees, all assigned to A.

    A fully deterministic playground for the extended constraints: employee A
    works 14 days in a row, B never works.
    """
    employees = [es.Employee("A"), es.Employee("B")]
    shifts = []
    for day in range(14):
        s = es.Shift(f"Shift {day}", es.minutes(day, 9), es.minutes(day, 17))
        s.employee_index = 0
        shifts.append(s)
    return es.EmployeeSchedule(employees, shifts)


def test_max_consecutive_days_counts_run_excess():
    schedule = _week_roster()
    calc = es.DecomposedCalculator([es.MaxConsecutiveDaysCost(value=6)])
    score = calc.score(schedule)
    assert score.hard == -(14 - 6)  # one 14-day run, 8 days over the cap


def test_min_consecutive_days_counts_run_shortfall():
    schedule = _week_roster()
    schedule.shifts[3].employee_index = 1  # B: a single worked day (shortfall 2)
    schedule.shifts[4].employee_index = -1  # split A's run: 3 + 9 days
    calc = es.DecomposedCalculator([es.MinConsecutiveDaysCost(value=3)])
    score = calc.score(schedule)
    assert score.soft == -2  # only B's 1-day run is below 3


def test_weekly_minutes_bounds():
    schedule = _week_roster()  # A: 7 shifts x 480min per week = 3360/week
    calc = es.DecomposedCalculator(
        [
            es.MaxWeeklyMinutesCost(minutes=3000),  # A: 360 excess x 2 weeks
            es.MinWeeklyMinutesCost(minutes=1000),  # B: 1000 shortfall x 2 weeks
        ]
    )
    score = calc.score(schedule)
    assert score.hard == -(360 * 2)
    assert score.soft == -(1000 * 2)


def _presence_roster(pattern):
    """One employee A; a shift on each 'W' day of `pattern` (index = day)."""
    shifts = []
    for day, ch in enumerate(pattern):
        if ch == "W":
            s = es.Shift(f"Shift {day}", es.minutes(day, 9), es.minutes(day, 17))
            s.employee_index = 0
            shifts.append(s)
    return es.EmployeeSchedule([es.Employee("A"), es.Employee("B")], shifts)


@pytest.mark.parametrize(
    "pattern, expected",
    [
        ("WWWWWW...WWWWWW...", 0),  # six days on, three off, twice
        ("WWWWWW..WWWWWW", -1),  # 6 on, only 2 rest, back to work -> shortfall 1
        ("WWWWWW..", 0),  # run at end of horizon -> nothing to rest before
        ("WWWWW.W", 0),  # run shorter than work_days
        ("WWWWWW.WWWWWW.W", -4),  # two 1-day gaps after 6-day runs, shortfall 2 each
        ("WWWWWW....WWWWWW", 0),  # 4 rest days is plenty
    ],
)
def test_rest_after_consecutive_work(pattern, expected):
    schedule = _presence_roster(pattern)
    calc = es.DecomposedCalculator([es.RestAfterConsecutiveWorkCost(work_days=6, rest_days=3)])
    assert calc.score(schedule).hard == expected


def test_min_weekly_rest_days_counts_worked_day_excess():
    schedule = _week_roster()  # A works all 14 days: 7 worked days per 7-day week
    calc = es.DecomposedCalculator([es.MinWeeklyRestDaysCost(value=1)])  # cap 6/week
    score = calc.score(schedule)
    assert score.hard == -(1 + 1)  # each week is 1 worked day over the cap


def test_min_weekly_rest_days_counts_a_day_once():
    # A works all 14 days, with a SECOND shift on day 0; it is still one worked
    # day, so the per-week worked-day counts (7, 7) are unchanged.
    shifts = []
    for day in range(14):
        s = es.Shift(f"Shift {day}", es.minutes(day, 9), es.minutes(day, 17))
        s.employee_index = 0
        shifts.append(s)
    extra = es.Shift("X0", es.minutes(0, 19), es.minutes(0, 22))
    extra.employee_index = 0
    shifts.append(extra)
    schedule = es.EmployeeSchedule([es.Employee("A"), es.Employee("B")], shifts)
    calc = es.DecomposedCalculator([es.MinWeeklyRestDaysCost(value=1)])
    assert calc.score(schedule).hard == -(1 + 1)  # day 0 counts once


@pytest.mark.parametrize("use_calculator", [False, True], ids=["built-in", "plugin"])
def test_a_fully_pinned_schedule_is_scored_but_not_searched(use_calculator):
    schedule = _week_roster()  # A works every day, so moving a shift to B would pay
    for shift in schedule.shifts:
        shift.pinned = True
    expected = es.calculate_score(schedule)
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.1
    if use_calculator:
        es.Solver(cfg).solve(schedule, es.default_calculator())
    else:
        es.Solver(cfg).solve(schedule)
    assert {shift.employee_index for shift in schedule.shifts} == {0}
    assert str(schedule.score) == str(expected)


def _pinned_schedule(pin_skill_shift=True):
    """Worker A lacks Skill A, is unavailable on day 1 and avoids day 0; every shift is
    pinned on A (the skill-less one only with `pin_skill_shift`), two of them overlapping
    by 240 minutes on day 3. Worker B, who has Skill A, has no shift."""
    a = es.Employee("A", unavailable_dates={1}, undesired_dates={0})
    shifts = [
        es.Shift("Skill-less", es.minutes(0, 9), es.minutes(0, 17), required_skill="Skill A"),
        es.Shift("Unavailable", es.minutes(1, 9), es.minutes(1, 17)),
        es.Shift("Early", es.minutes(3, 9), es.minutes(3, 17)),
        es.Shift("Late", es.minutes(3, 13), es.minutes(3, 21)),
    ]
    for shift in shifts:
        shift.employee_index, shift.pinned = 0, True
    shifts[0].pinned = pin_skill_shift
    return es.EmployeeSchedule([a, es.Employee("B", {"Skill A"})], shifts)


@pytest.mark.parametrize(
    ("pin_skill_shift", "hard", "soft"),
    # Hard: 240 overlap minutes + 1 for two shifts on one day; movable, the skill-less shift
    # adds 1 and its 480 minutes on A's undesired day 0. Soft: the imbalance over (4, 0)
    # shifts, sqrt(16 - 16 / 2) = 2.82843.
    [(True, -241, -2.82843), (False, -242, -482.82843)],
    ids=["skill-less-pinned", "skill-less-movable"],
)
def test_a_pinned_shift_skips_the_per_shift_terms_on_both_paths(pin_skill_shift, hard, soft):
    """A pinned shift is settled: required skill, unavailability and the day wishes skip it,
    on es.solve() with and without constraints=; the pair terms and the imbalance count it."""
    scores = [
        es.calculate_score(_pinned_schedule(pin_skill_shift)),
        es.DecomposedCalculator(get_constraints()).score(_pinned_schedule(pin_skill_shift)),
    ]
    if pin_skill_shift:  # nothing to search: the solves return the score of the given roster
        cfg = es.SolverConfig()
        cfg.stop.step_limit = 10
        cfg.run.random_seed = 1
        scores.append(es.solve(_pinned_schedule(pin_skill_shift), config=cfg).score)
        scores.append(es.solve(_pinned_schedule(pin_skill_shift), config=cfg, constraints=get_constraints()).score)
    assert [(score.hard, score.soft) for score in scores] == [(hard, pytest.approx(soft))] * len(scores)


@pytest.mark.parametrize("use_constraints", [False, True], ids=["built-in", "constraints"])
def test_a_full_assert_solve_with_pinned_violations_stays_exact(use_constraints):
    """The reference roster with its unavailable, skill-less and undesired shifts pinned: a
    full_assert solve (every incremental score checked) ends on the score a recompute gives."""
    schedule = reference_schedule()
    for index in (2, 3, 4):  # Shift 3 (undesired day), Shift 4 (unavailable day), Shift 5 (skill miss)
        schedule.shifts[index].pinned = True
    cfg = es.SolverConfig()
    cfg.stop.step_limit = 5_000
    cfg.run.random_seed = 3
    es.solve(schedule, config=cfg, full_assert=True, constraints=get_constraints() if use_constraints else None)
    assert [schedule.shifts[i].employee_index for i in (2, 3, 4)] == [1, 0, 2]
    assert str(schedule.score) == str(es.calculate_score(schedule))


def _two_shifts():
    shifts = [es.Shift("Shift 1", es.minutes(0, 9), es.minutes(0, 17), required_skill="Skill A")]
    shifts.append(es.Shift("Shift 2", es.minutes(1, 9), es.minutes(1, 17)))
    for shift in shifts:
        shift.employee_index = 0
    return es.EmployeeSchedule([es.Employee("A", {"Skill A"}), es.Employee("B")], shifts)


def test_scoring_sees_a_required_skill_changed_after_the_first_score():
    schedule = _two_shifts()
    calc = es.DecomposedCalculator([es.RequiredSkillCost()])
    assert calc.score(schedule).hard == 0
    schedule.shifts[0].required_skill = "Skill B"
    assert calc.score(schedule).hard == -1


def test_scoring_sees_skills_changed_after_the_first_score():
    schedule = _two_shifts()
    calc = es.DecomposedCalculator([es.RequiredSkillCost()])
    assert calc.score(schedule).hard == 0
    schedule.employees[0].skills = {"Skill B"}
    assert calc.score(schedule).hard == -1


def test_scoring_sees_a_time_changed_after_the_first_score():
    schedule = _two_shifts()
    calc = es.DecomposedCalculator([es.MaxOneShiftPerDayCost()])
    assert calc.score(schedule).hard == 0
    schedule.shifts[1].start, schedule.shifts[1].end = es.minutes(0, 19), es.minutes(0, 22)
    assert calc.score(schedule).hard == -1


def test_the_built_in_score_sees_a_skill_changed_after_the_first_score():
    schedule = _two_shifts()
    assert es.calculate_score(schedule).hard == 0
    schedule.shifts[0].required_skill = "Skill B"
    assert es.calculate_score(schedule).hard == -1


@pytest.mark.parametrize("use_calculator", [False, True], ids=["built-in", "plugin"])
def test_a_solve_sees_a_time_changed_after_the_first_score(use_calculator):
    schedule = _two_shifts()
    es.calculate_score(schedule)
    schedule.shifts[1].start, schedule.shifts[1].end = es.minutes(0, 19), es.minutes(0, 22)
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.1
    if use_calculator:
        es.Solver(cfg).solve(schedule, es.DecomposedCalculator([es.MaxOneShiftPerDayCost()]))
    else:
        es.Solver(cfg).solve(schedule)
    assert schedule.shifts[0].employee_index != schedule.shifts[1].employee_index


@pytest.mark.parametrize("use_calculator", [False, True], ids=["built-in", "plugin"])
def test_a_solve_refuses_bad_times_set_after_the_first_score(use_calculator):
    schedule = _two_shifts()
    es.calculate_score(schedule)
    schedule.shifts[0].start = -10
    with pytest.raises(ValueError, match="need 0 <= start < end"):
        if use_calculator:
            es.Solver().solve(schedule, es.default_calculator())
        else:
            es.Solver().solve(schedule)


def test_shifts_replaced_after_the_first_score_are_prepared():
    schedule = _two_shifts()
    calc = es.DecomposedCalculator([es.RequiredSkillCost()])
    assert calc.score(schedule).hard == 0
    replacement = es.Shift("Shift 3", es.minutes(0, 9), es.minutes(0, 17), required_skill="Skill C")
    replacement.employee_index = 0
    schedule.shifts = [replacement]
    assert calc.score(schedule).hard == -1


def _skill_roster(required, held):
    shifts = [
        es.Shift(f"Shift {i}", es.minutes(i, 9), es.minutes(i, 17), required_skill=s) for i, s in enumerate(required)
    ]
    for shift in shifts:
        shift.employee_index = 0
    return es.EmployeeSchedule([es.Employee("A", set(held))], shifts)


def test_more_than_64_required_skills_are_refused():
    schedule = _skill_roster([f"Skill {i}" for i in range(65)], [])
    with pytest.raises(ValueError, match="more than 64"):
        es.DecomposedCalculator([es.RequiredSkillCost()]).score(schedule)


def test_each_of_64_required_skills_is_checked():
    skills = [f"Skill {i}" for i in range(64)]
    schedule = _skill_roster(skills, skills[:-1])
    assert es.DecomposedCalculator([es.RequiredSkillCost()]).score(schedule).hard == -1


def test_skills_no_shift_requires_do_not_count_towards_the_limit():
    held = [f"Extra {i}" for i in range(100)] + ["Skill A"]
    schedule = _skill_roster(["Skill A", "Skill B"], held)
    assert es.DecomposedCalculator([es.RequiredSkillCost()]).score(schedule).hard == -1


@pytest.mark.parametrize("index", [-2, 2, 99999999])
@pytest.mark.parametrize(
    "use",
    [
        es.calculate_score,
        lambda schedule: es.default_calculator().score(schedule),
        lambda schedule: es.Solver().solve(schedule),
        lambda schedule: es.Solver().solve(schedule, es.default_calculator()),
    ],
    ids=["built-in-score", "plugin-score", "built-in-solve", "plugin-solve"],
)
def test_an_employee_index_out_of_range_is_refused(use, index):
    schedule = _two_shifts()
    schedule.shifts[1].employee_index = index
    with pytest.raises(ValueError, match=rf"shift 'Shift 2': employee_index {index} is out of range -1\.\.1"):
        use(schedule)


@pytest.mark.parametrize("use_calculator", [False, True], ids=["built-in", "plugin"])
def test_a_pinned_shift_without_an_employee_is_refused(use_calculator):
    schedule = _two_shifts()
    schedule.shifts[1].employee_index = -1
    schedule.shifts[1].pinned = True
    with pytest.raises(ValueError, match="shift 'Shift 2' is pinned but has no employee"):
        if use_calculator:
            es.Solver().solve(schedule, es.default_calculator())
        else:
            es.Solver().solve(schedule)


def test_the_last_employee_index_and_unassigned_are_accepted():
    schedule = _two_shifts()
    schedule.shifts[0].employee_index = 1
    schedule.shifts[1].employee_index = -1
    assert es.DecomposedCalculator([es.RequiredSkillCost()]).score(schedule).hard == -1


@pytest.mark.parametrize(
    ("lo", "hi"),
    [(-1, 5), (0, es.MAX_DAY + 1), (-(2**31), 2**31 - 1), (0, -2)],
    ids=["negative-lo", "past-the-last-day", "whole-int-range", "below-the-empty-default"],
)
def test_a_day_range_outside_the_horizon_limit_is_refused(lo, hi):
    with pytest.raises(ValueError, match="lo and hi must be days"):
        es.DecomposedCalculator().add("worker_day_count_in_range_cost", lo=lo, hi=hi)


def test_week_anchor_at_the_int_limit_keeps_weeks_small():
    schedule = _week_roster()
    calc = es.DecomposedCalculator()
    calc.add("max_weekly_minutes_cost", minutes=0, week_anchor=-(2**31))
    assert calc.score(schedule).hard < 0


@pytest.mark.parametrize(("pinned_days", "expected"), [(range(7), 0), (range(6), -1)], ids=["all", "all-but-one"])
def test_min_weekly_rest_days_treats_a_fully_pinned_week_as_history(pinned_days, expected):
    shifts = []
    for day in range(7):
        s = es.Shift(f"Shift {day}", es.minutes(day, 9), es.minutes(day, 17))
        s.employee_index = 0
        s.pinned = day in pinned_days
        shifts.append(s)
    schedule = es.EmployeeSchedule([es.Employee("A")], shifts)
    assert es.DecomposedCalculator([es.MinWeeklyRestDaysCost(value=1)]).score(schedule).hard == expected


def test_assignment_cost_matrix_and_defaults():
    schedule = _week_roster()
    calc = es.DecomposedCalculator(
        [
            es.AssignmentCost(
                cost_per_hour=10.0,  # 8h shift = 80
                shift_costs={"A": {"Shift 0": 999.0}},  # override one cell
            )
        ]
    )
    score = calc.score(schedule)
    assert score.soft == -(999.0 + 13 * 80.0)


def test_unassigned_shifts_cost_and_shift_count_gap_cost():
    schedule = _week_roster()
    schedule.shifts[0].employee_index = -1
    calc = es.DecomposedCalculator(
        [
            es.UnassignedShiftsCost(),
            es.ShiftCountGapCost(tolerance=3),  # A=13, B=0 -> gap 13, excess 10
        ]
    )
    score = calc.score(schedule)
    assert score.hard == -1
    assert score.soft == -10


def test_weekly_minutes_gap_cost_in_hours():
    # A works all 14 days (480 min/day -> 3360 min/week); B never works (0).
    # Two 7-day weeks, each gap 3360; tolerance 120 -> 3240 excess min per week.
    # Cost is in hours: 3240 / 60 = 54 h per week, over two weeks.
    schedule = _week_roster()
    calc = es.DecomposedCalculator([es.WeeklyMinutesGapCost(tolerance_minutes=120)])
    assert calc.score(schedule).soft == pytest.approx(-((3360 - 120) / 60 * 2))


def test_weekly_minutes_gap_cost_within_tolerance():
    # A and B each work all 14 days (same hours) -> equal weekly minutes, gap 0.
    shifts = []
    for day in range(14):
        for emp in (0, 1):
            s = es.Shift(f"Shift {day} {emp}", es.minutes(day, 9), es.minutes(day, 17))
            s.employee_index = emp
            shifts.append(s)
    schedule = es.EmployeeSchedule([es.Employee("A"), es.Employee("B")], shifts)
    calc = es.DecomposedCalculator([es.WeeklyMinutesGapCost(tolerance_minutes=120)])
    assert calc.score(schedule).soft == 0


def test_min_rest_gap_is_parameterizable():
    schedule = _week_roster()  # 16h gaps between consecutive shifts
    strict = es.DecomposedCalculator([es.MinRestCost(min_gap_minutes=18 * 60)])
    assert strict.score(schedule).hard == -(2 * 60) * 13  # 120min short x 13 gaps
    default = es.DecomposedCalculator([es.MinRestCost()])
    assert default.score(schedule).hard == 0


def test_extended_assembly_solves_and_matches_recompute():
    """Solve with a kitchen-sink assembly; the incremental search result must
    equal a from-scratch recompute by an identical fresh assembly."""

    def build():
        return es.DecomposedCalculator(
            [
                es.RequiredSkillCost(),
                es.EmployeeUnavailabilityCost(),
                es.ShiftOverlapCost(),
                es.MaxOneShiftPerDayCost(),
                es.MinRestCost(),
                es.UndesiredDayCost(),
                es.DesiredDayCost(),
                es.MaxConsecutiveDaysCost(value=4),
                es.MinConsecutiveDaysCost(0.5, value=2),
                es.RestAfterConsecutiveWorkCost(work_days=4, rest_days=3),
                es.MaxWeeklyMinutesCost(minutes=2400),
                es.MinWeeklyMinutesCost(0.1, minutes=480),
                es.MinWeeklyRestDaysCost(value=1),
                es.AssignmentCost(0.01, cost_per_hour=1.0),
                es.UnassignedShiftsCost(),
                es.ShiftCountGapCost(2.0, tolerance=1),
                es.WeeklyMinutesGapCost(0.01, tolerance_minutes=60),
            ]
        )

    schedule = es.make_random_roster(days=10, shifts_per_day=5, employees=8, seed=13)
    cfg = es.SolverConfig()
    cfg.stop.time_limit_seconds = 0.5
    cfg.run.random_seed = 13
    es.Solver(cfg).solve(schedule, build())
    assert str(schedule.score) == str(build().score(schedule))


def test_hard_override_moves_the_level():
    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    for emp in schedule.employees:
        emp.undesired_dates = {1, 4}
    for i, shift in enumerate(schedule.shifts):
        shift.employee_index = i % len(schedule.employees)

    calc = es.DecomposedCalculator()
    calc.add("undesired_day_cost", level="hard")
    score = calc.score(schedule)
    assert score.hard < 0
    assert score.soft == 0


def test_day_pattern_projection_context_is_calculator_owned_and_rebuilt():
    employee = es.Employee("E0", {"Skill A"})
    shifts = [
        es.Shift("evening", es.minutes(0, 16), es.minutes(1, 0), "Evening", "Skill A"),
        es.Shift("gap", es.minutes(1, 8), es.minutes(1, 16), "Morning", "Skill A"),
        es.Shift("morning", es.minutes(2, 8), es.minutes(2, 16), "Morning", "Skill A"),
    ]
    shifts[0].employee_index = 0
    shifts[2].employee_index = 0
    schedule = es.EmployeeSchedule([employee], shifts)

    evening_first = es.DecomposedCalculator()
    evening_first.add("day_pattern_cost", pattern="Evening,OFF,Morning")
    evening_first.add("day_pattern_cost", pattern="Evening,*,Morning")
    morning_first = es.DecomposedCalculator()
    morning_first.add("day_pattern_cost", pattern="Morning,OFF,Evening")

    assert evening_first.score(schedule).soft == -2
    assert morning_first.score(schedule).soft == 0
    # A second calculator must not overwrite the first calculator's context.
    assert evening_first.score(schedule).soft == -2

    schedule.shifts[0].location = "Morning"
    schedule.shifts[2].location = "Evening"
    # rebuild advances the context generation and rebuilds the
    # projection from the mutated problem facts.
    assert evening_first.score(schedule).soft == 0
    assert morning_first.score(schedule).soft == -1


@pytest.mark.parametrize(
    "pattern, expected",
    [
        ("WORK,WORK", -2),  # days 0-1 and 1-2 are both worked
        ("!Evening,WORK", -1),  # day 1 is the only worked non-Evening day with work after it
        ("!Morning,WORK", -1),  # day 0, whatever the name of the excluded location
        ("!Elsewhere,WORK", -2),  # a location nobody works excludes nothing
        ("!Morning,OFF", 0),  # an off day never matches a "!x" token
    ],
)
def test_day_pattern_worked_day_tokens(pattern, expected):
    shifts = [
        es.Shift("evening", es.minutes(0, 16), es.minutes(1, 0), "Evening"),
        es.Shift("morning", es.minutes(1, 8), es.minutes(1, 16), "Morning"),
        es.Shift("late-evening", es.minutes(2, 16), es.minutes(3, 0), "Evening"),
    ]
    for shift in shifts:
        shift.employee_index = 0
    schedule = es.EmployeeSchedule([es.Employee("A")], shifts)

    calculator = es.DecomposedCalculator()
    calculator.add("day_pattern_cost", pattern=pattern)
    assert calculator.score(schedule).soft == expected


def test_max_weekly_minutes_week_anchor_aligns_calendar_weeks():
    """week_anchor shifts the 7-day blocks so they align to a calendar week
    boundary. Two 10h shifts on days 6 and 7: with the default day-0 anchor they
    fall in different /7 blocks (no cap breach), but anchored at day 1 they share
    one week (1200 > 900 cap -> 300 over)."""
    employee = es.Employee("A", {"Skill A"})
    shifts = [
        es.Shift("s6", es.minutes(6, 0), es.minutes(6, 10), "Morning", "Skill A"),  # 600 min
        es.Shift("s7", es.minutes(7, 0), es.minutes(7, 10), "Morning", "Skill A"),  # 600 min
    ]
    for s in shifts:
        s.employee_index = 0
    schedule = es.EmployeeSchedule([employee], shifts)

    anchored = es.DecomposedCalculator()
    anchored.add("max_weekly_minutes_cost", minutes=900, week_anchor=1)
    day0 = es.DecomposedCalculator()
    day0.add("max_weekly_minutes_cost", minutes=900, week_anchor=0)

    assert anchored.score(schedule).hard == -300  # days 6,7 in one anchored week
    assert day0.score(schedule).hard == 0  # split across day-0 /7 blocks


def test_worker_pairing_cost_share_and_avoid_modes():
    """WorkerPairingCost over target buckets (day 0 Morning and Evening). SHARE
    (penalty=False): a bucket where exactly one of the pair works it costs 1 -- so
    both on Morning costs 0, A on Morning & B on Evening costs 2 (each is alone in
    one bucket), one working & one off costs 1. AVOID (penalty=True) is the mirror:
    both on the same bucket costs 1."""

    def calc(penalty):
        c = es.DecomposedCalculator()
        c.add(
            "worker_pairing_cost",
            anchor=0,
            paired=1,
            bucket_days=[0, 0],
            bucket_locations=["Morning", "Evening"],
            penalty=penalty,
        )
        return c

    def score(a_idx, b_idx, penalty):  # build a fresh schedule (ctor copies shifts)
        shifts = [
            es.Shift("Morning 1", es.minutes(0, 8), es.minutes(0, 16), "Morning", ""),
            es.Shift("Morning 2", es.minutes(0, 8), es.minutes(0, 16), "Morning", ""),
            es.Shift("Evening 1", es.minutes(0, 16), es.minutes(1, 0), "Evening", ""),
            es.Shift("Evening 2", es.minutes(0, 16), es.minutes(1, 0), "Evening", ""),
        ]
        if a_idx >= 0:
            shifts[a_idx].employee_index = 0
        if b_idx >= 0:
            shifts[b_idx].employee_index = 1
        sch = es.EmployeeSchedule([es.Employee("A"), es.Employee("B")], shifts)
        return calc(penalty).score(sch).soft

    assert score(0, 1, False) == 0  # both on a Morning slot -> they share, no cost
    assert score(0, 1, True) == -1  # ... but AVOID: sharing a shift costs 1
    assert score(0, 2, False) == -2  # A on Morning, B on Evening -> each alone in a bucket
    assert score(0, 2, True) == 0  # ... not sharing -> no penalty
    assert score(0, -1, False) == -1  # A works, B off -> one-sided
    assert score(0, -1, True) == 0


HARD_KEYWORD = (
    "add() got an unexpected keyword argument 'hard'; use level='hard' or level='soft' (level=None keeps the default)"
)


def test_add_refuses_a_hard_keyword():
    """add() reads other keywords as constraint parameters, where hard= would vanish silently."""
    for value in (True, False):
        with pytest.raises(TypeError) as raised:
            es.DecomposedCalculator().add("required_skill_cost", hard=value)
        assert str(raised.value) == HARD_KEYWORD
    with pytest.raises(TypeError, match="unexpected keyword argument 'hard'"):
        es.constraints.RequiredSkillCost(hard=True)


def _steps(steps):
    config = es.SolverConfig()
    config.stop.step_limit = steps
    return config


def test_package_solve_solves_in_place_and_returns_the_schedule():
    schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    config = _steps(2000)
    assert es.solve(schedule, config=config, random_seed=5, full_assert=True) is schedule
    assert schedule.score is not None
    assert config.run.full_assert is False  # the keyword overrides go to a copy


def test_package_solve_with_constraints_equals_a_calculator_solve():
    from optimaru.employee_scheduling.constraints import get_constraints

    by_package = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    by_solver = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    es.solve(by_package, config=_steps(2000), random_seed=5, constraints=get_constraints())
    config = _steps(2000)
    config.run.random_seed = 5
    es.Solver(config).solve(by_solver, es.DecomposedCalculator(get_constraints()))
    assert str(by_package.score) == str(by_solver.score)


@pytest.mark.parametrize("starts", [1, 2])
def test_solver_solve_with_constraints_takes_no_list_and_any_iterable(starts):
    """Every start reads the picks, a generator's too, which can be read only once."""
    from optimaru.employee_scheduling.constraints import get_constraints

    def solve(*constraints):
        schedule = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
        config = _steps(500)
        config.run.random_seed = 5
        config.run.parallel_solver_count = starts
        es.Solver(config).solve_with_constraints(schedule, *constraints)
        return str(schedule.score), [shift.employee_index for shift in schedule.shifts]

    picks = get_constraints()
    expected = solve(picks)
    assert solve(tuple(picks)) == solve(pick for pick in picks) == expected
    assert solve() == solve(None) == expected  # the default set
    assert solve(picks[:3]) != expected


def test_every_start_reads_a_scope_given_as_a_generator():
    """The scope goes into the pick as a tuple: a start that read an empty one would not score the
    rule, and its plan would win."""
    from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost

    def solve(scope):
        schedule = es.make_random_roster(days=8, shifts_per_day=6, employees=9, seed=23)
        config = _steps(3000)
        config.run.random_seed = 4
        config.run.parallel_solver_count = 3
        # Nobody works two days in a row: it cannot hold here, so every start has to pay for it.
        rule = MaxConsecutiveDaysCost(value=1, level="hard", worker_indices=scope)
        es.solve(schedule, config=config, constraints=[*get_constraints(), rule])
        return str(schedule.score), [shift.employee_index for shift in schedule.shifts]

    assert solve(index for index in range(9)) == solve(tuple(range(9)))


def test_parallel_solver_count_is_a_checked_config_field():
    config = es.SolverConfig()
    config.run.parallel_solver_count = 2
    assert config.run.parallel_solver_count == 2
    with pytest.raises(ValueError, match="must be positive"):
        config.run.parallel_solver_count = 0


def test_package_solve_forwards_the_stop_and_the_callback(monkeypatch):
    seen = {}

    class Recorder:
        def __init__(self, config):
            seen["limit"] = config.stop.target_score
            seen["callback"] = config.run.on_new_best

        def solve(self, problem):
            seen["solved"] = problem

    monkeypatch.setattr(es, "Solver", Recorder)
    callback = lambda step, score: None  # noqa: E731
    problem = es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3)
    es.solve(problem, stop_at_first_feasible=True, on_new_best=callback)
    assert seen["limit"] == (0, float("-inf"))
    assert seen["callback"] is not None and seen["solved"] is problem


def test_package_solve_reports_new_bests():
    calls = []
    es.solve(
        es.make_random_roster(days=6, shifts_per_day=5, employees=8, seed=3),
        config=_steps(300),
        on_new_best=lambda step, score: calls.append(step),
    )
    assert calls


def _window_config(seed, **custom_moves):
    cfg = es.SolverConfig()
    cfg.run.random_seed = seed
    cfg.stop.step_limit = 4_000
    cfg.stop.time_limit_seconds = 600.0
    for name, value in custom_moves.items():
        setattr(cfg.custom_moves, name, value)
    return cfg


def test_window_partner_options_default_to_the_search_without_them():
    """The two options of the window move are off at their defaults, and setting the defaults
    by hand gives the same search: same schedule, same score."""
    cfg = es.SolverConfig()
    assert cfg.custom_moves.employee_window_partners == 1
    assert cfg.custom_moves.employee_window_eligible_partners is False
    for constraints in (None, get_constraints()):
        plain = es.make_random_roster(days=14, shifts_per_day=6, employees=12, seed=1)
        explicit = es.make_random_roster(days=14, shifts_per_day=6, employees=12, seed=1)
        es.solve(plain, config=_window_config(7), constraints=constraints)
        es.solve(
            explicit,
            config=_window_config(7, employee_window_partners=1, employee_window_eligible_partners=False),
            constraints=constraints,
        )
        assert plain.assignment() == explicit.assignment()
        assert str(plain.score) == str(explicit.score)


def test_window_partner_options_are_checked():
    cfg = es.SolverConfig()
    cfg.custom_moves.employee_window_partners = 4
    cfg.custom_moves.employee_window_eligible_partners = True
    assert cfg.custom_moves.employee_window_partners == 4
    assert cfg.custom_moves.employee_window_eligible_partners is True
    with pytest.raises(ValueError, match="positive"):
        cfg.custom_moves.employee_window_partners = 0
    with pytest.raises(ValueError, match="positive"):
        cfg.custom_moves.employee_window_partners = -2


@pytest.mark.parametrize("partners,eligible", [(1, True), (3, False), (3, True)])
@pytest.mark.parametrize("use_constraints", [False, True], ids=["built-in", "constraints"])
def test_window_partner_options_keep_the_score_exact(partners, eligible, use_constraints):
    """With the options on, the window move scores swaps through the editor and undoes them
    (several partners) or draws from the eligible pool: full_assert re-checks the incremental
    score after every move, and the result rescored from scratch equals the reported score."""
    schedule = es.make_random_roster(days=10, shifts_per_day=5, employees=9, seed=23)
    cfg = _window_config(
        5,
        employee_window_partners=partners,
        employee_window_eligible_partners=eligible,
        share=0.6,
    )
    constraints = get_constraints() if use_constraints else None
    es.solve(schedule, config=cfg, constraints=constraints, full_assert=True)
    assert all(0 <= e < 9 for e in schedule.assignment())
    if not use_constraints:
        assert str(schedule.score) == str(es.default_calculator().score(schedule))


def _window_roster(employee_skills, shift_skills, days=6, unavailable=None):
    """`days` days with one early and one late shift per skill in `shift_skills` (each day
    walks the list), employees with the given skills; `unavailable` maps an employee to its
    days on leave."""
    unavailable = unavailable or {}
    employees = [
        es.Employee(name=f"Employee {e}", skills=set(skills), unavailable_dates=set(unavailable.get(e, ())))
        for e, skills in enumerate(employee_skills)
    ]
    shifts = []
    for d in range(days):
        for k, skill in enumerate(shift_skills):
            start = es.minutes(d, 7 if k % 2 == 0 else 15, 0)
            shifts.append(es.Shift(f"Shift {len(shifts)}", start, start + 8 * 60, "Location A", skill))
    return es.EmployeeSchedule(employees, shifts)


def _solve_exact(schedule, use_constraints, **custom_moves):
    cfg = _window_config(3, share=0.8, **custom_moves)
    cfg.stop.step_limit = 3_000
    constraints = get_constraints() if use_constraints else None
    es.solve(schedule, config=cfg, constraints=constraints, full_assert=True)
    assert all(0 <= e < len(schedule.employees) for e in schedule.assignment())
    if not use_constraints:
        assert str(schedule.score) == str(es.default_calculator().score(schedule))


@pytest.mark.parametrize("partners", [1, 3])
@pytest.mark.parametrize("use_constraints", [False, True], ids=["built-in", "constraints"])
def test_window_eligible_partners_with_no_partner_but_the_seed_employee(partners, use_constraints):
    """Only Employee 0 has Skill R, so a seed shift needing it has no eligible partner but its
    own employee: the move draws another seed shift (and, when every shift needs Skill R, finds
    no swap at all). Employee 2 is on leave on two days, out of the pool of shifts on them."""
    mixed = _window_roster(
        [("Skill R", "Skill C"), ("Skill C",), ("Skill C",)],
        ["Skill R", "Skill C", "Skill C"],
        unavailable={2: (1, 4)},
    )
    _solve_exact(mixed, use_constraints, employee_window_eligible_partners=True, employee_window_partners=partners)
    rare_only = _window_roster([("Skill R",), ("Skill C",), ("Skill C",)], ["Skill R", "Skill R"])
    _solve_exact(rare_only, use_constraints, employee_window_eligible_partners=True, employee_window_partners=partners)


@pytest.mark.parametrize("eligible", [False, True])
@pytest.mark.parametrize("use_constraints", [False, True], ids=["built-in", "constraints"])
def test_window_partners_above_the_other_employees(eligible, use_constraints):
    """Two employees and five partners asked for: the move tries the one other employee."""
    schedule = _window_roster([("Skill C",), ("Skill C",)], ["Skill C", "Skill C"], days=8)
    _solve_exact(schedule, use_constraints, employee_window_partners=5, employee_window_eligible_partners=eligible)


def _single_person_week(workers):
    """Seven days of a day, an evening and a night shift, one person each."""
    return {
        "workers": [{"id": f"w{i}"} for i in range(workers)],
        "shifts": [
            {"id": f"{day}{code}", "start": day * 1440 + start, "end": day * 1440 + start + 480, "location": code}
            for day in range(7)
            for code, start in (("D", 420), ("E", 900), ("N", 1380))
        ],
        "constraints": [
            {"name": "max_one_shift_per_day_cost"},
            {"name": "max_consecutive_days_cost", "value": 5},
            {"name": "min_rest_cost", "min_gap_minutes": 660},
            {"name": "unassigned_shifts_cost", "level": "soft", "weight": 1000.0},
        ],
    }


@pytest.mark.parametrize(("workers", "open_shifts"), [(1, 15), (2, 9), (3, 3), (4, 0)])
def test_too_few_workers_leave_single_person_shifts_open(workers, open_shifts):
    # Five days in a row at most: a worker covers 6 of the 7 days.
    request = ScheduleRequest.model_validate(
        {
            "name": "understaffed",
            "timelimit": 60,
            "random_seed": 1,
            "settings": {"custom_moves": {"employee_unassign": True}},
            "solver_parameters": {"stop": {"step_limit": 100_000}},
            "model_input": _single_person_week(workers),
        }
    )
    solution = solve_request(request)
    assert solution.score_hard == 0
    assert 21 - sum(len(entries) for entries in solution.schedule.values()) == open_shifts


def test_a_pinned_shift_stays_with_an_employee_who_breaks_a_hard_rule():
    data = _single_person_week(1)
    for shift in data["shifts"][:2]:  # a day and an evening shift on the same day
        shift |= {"worker": "w0", "pinned": True}
    request = ScheduleRequest.model_validate(
        {
            "name": "pinned",
            "timelimit": 60,
            "random_seed": 1,
            "settings": {"custom_moves": {"employee_unassign": True}},
            "solver_parameters": {"stop": {"step_limit": 20_000}},
            "model_input": data,
        }
    )
    solution = solve_request(request)
    assert solution.score_hard < 0
    assert {"0D", "0E"} <= {entry.shift_id for entry in solution.schedule["w0"]}
