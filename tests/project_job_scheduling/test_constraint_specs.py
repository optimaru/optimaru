"""The constraint specs: selection, the catalog, the five knobs and repeated picks."""

from itertools import pairwise
from types import SimpleNamespace

import pytest

import optimaru.project_job_scheduling as pjs
from optimaru._constraint import instance_keys
from optimaru.project_job_scheduling import constraints as specs
from optimaru.project_job_scheduling.constraints import (
    Level,
    MakespanCost,
    NonRenewableResourceCapacityCost,
    ProjectDelayCost,
    RenewableResourceCapacityCost,
    get_constraints,
    makespan_cost,
    non_renewable_resource_capacity_cost,
    project_delay_cost,
    renewable_resource_capacity_cost,
    score,
)
from optimaru.project_job_scheduling.demo import generate_demo_data
from optimaru.project_job_scheduling.models import (
    AllocationModel,
    ExecutionModeModel,
    JobModel,
    ProjectJobScheduleModel,
    ProjectModel,
    ResourceModel,
    ResourceRequirementModel,
)

from .._picks import replace_default

MEDIUM_UNIT = 1_000_000_000  # the domain's medium fold (into soft): 10^9


def build_schedule():
    return generate_demo_data().to_core()


def solve(constraints=None):
    schedule = build_schedule()
    # A step limit, so that two solves search alike however busy the machine is.
    config = pjs.SolverConfig(stop={"step_limit": 100_000})
    pjs.solve(schedule, config=config, time_limit_seconds=60, random_seed=1, constraints=constraints)
    return schedule.score


def test_list_constraints_matches_the_spec_names():
    """The core knows every spec's name."""
    available = pjs.list_constraints()
    assert available == [
        "non_renewable_resource_capacity_cost",
        "renewable_resource_capacity_cost",
        "project_delay_cost",
        "makespan_cost",
    ]
    for spec in get_constraints():
        assert spec.name in available


def test_default_solve_equals_explicit_default_constraints():
    """`constraints=get_constraints()` scores the same as the default solve."""
    plain = solve()
    explicit = solve(get_constraints())
    assert plain.hard == explicit.hard
    assert plain.medium == explicit.medium
    assert plain.soft == pytest.approx(explicit.soft)


def test_picking_a_subset_drops_the_other_terms():
    """Constraints left out are not scored."""
    baseline = solve([renewable_resource_capacity_cost, project_delay_cost, makespan_cost])
    assert baseline.soft < 0

    without_delay = solve([renewable_resource_capacity_cost, makespan_cost])
    assert without_delay.medium == 0
    assert without_delay.soft < 0


def test_reweighting_one_constraint_scales_only_that_term():
    base = solve([renewable_resource_capacity_cost, makespan_cost])
    heavier = solve([renewable_resource_capacity_cost, MakespanCost(weight=10)])
    assert heavier.hard == base.hard
    assert heavier.soft < base.soft  # penalty, so more negative


def test_level_can_be_flipped():
    """The makespan is always positive, so on hard it always shows."""
    soft_level = solve([makespan_cost])
    assert soft_level.hard == 0 and soft_level.soft < 0

    hard_level = solve([MakespanCost(level="hard")])
    assert hard_level.hard < 0
    assert hard_level.soft == 0


def test_default_instance_carries_no_overrides():
    assert makespan_cost.weight is None
    assert makespan_cost.level is None
    assert makespan_cost.exponent == 1.0
    for spec in get_constraints():
        assert (spec.weight, spec.level, spec.exponent) == (None, None, 1.0), spec.name
        assert getattr(specs, spec.name) is spec  # the instance is named after the constraint


def _raw():
    schedule = build_schedule()
    pjs.solve(schedule, time_limit_seconds=0.4, random_seed=1)
    return pjs.constraint_costs(schedule), schedule


def test_score_reproduces_the_engine_hard_level():
    raw, solution = _raw()
    assert score(raw).hard == pjs.calculate_score(solution).hard


def test_score_reproduces_the_engine_score():
    """medium_fold is on every entry, so score() equals the folded engine score."""
    raw, solution = _raw()
    assert score(raw) == _engine(pjs.calculate_score(solution))


def test_score_is_additive_over_the_picked_constraints():
    """The total is the sum of the single constraints' scores."""
    raw, _ = _raw()
    picked = get_constraints()
    full = score(raw, picked)
    parts = [score(raw, [spec]) for spec in picked]
    assert full.hard == sum(part.hard for part in parts)
    assert full.soft == pytest.approx(sum(part.soft for part in parts))


def test_score_reweighting_is_linear_without_rescoring():
    """Changing a weight scales its term linearly."""
    raw, _ = _raw()
    base = score(raw, [makespan_cost])
    ten = score(raw, [MakespanCost(weight=10)])
    default_weight = raw[makespan_cost.name]["weight"]
    factor = 10 / default_weight
    if base.hard:
        assert ten.hard == pytest.approx(base.hard * factor, rel=1e-6)
    else:
        assert ten.soft == pytest.approx(base.soft * factor, rel=1e-9)


# (name, default level, default weight), in list_constraints() order. The medium weight is in medium units.
EXPECTED_INFO = [
    ("non_renewable_resource_capacity_cost", "hard", 1.0),
    ("renewable_resource_capacity_cost", "hard", 1.0),
    ("project_delay_cost", "medium", 1.0),
    ("makespan_cost", "soft", 1.0),
]


def test_constraint_info_reports_the_cpp_defaults():
    # disruption_cost is in no default set: it needs a reference plan.
    rows = [row for row in pjs.constraint_info() if row.name != "disruption_cost"]
    assert [row.name for row in rows] == pjs.list_constraints()
    assert [(row.name, row.default_level, row.default_weight) for row in rows] == EXPECTED_INFO
    assert all(row.level_flippable and not row.reward and row.default_enabled for row in rows)


def test_constraint_info_matches_the_raw_cost_metadata():
    raw = pjs.constraint_costs(build_schedule())
    assert list(raw) == pjs.list_constraints()
    # disruption_cost is in no default set: it needs a reference plan.
    for row in pjs.constraint_info():
        if row.name == "disruption_cost":
            continue
        entry = raw[row.name]
        assert (entry["weight"], entry["level"]) == (
            row.default_weight,
            row.default_level,
        )
        assert (entry["level_flippable"], entry["reward"]) == (True, False)
        assert entry["global"] is True  # every project-job constraint is global
        assert len(entry["costs"]) == 1
        assert (entry["name"], entry["label"]) == (row.name, "")
        assert entry["medium_fold"] == {"kind": "into_soft", "unit": float(MEDIUM_UNIT)}


def _engine(score_):
    """The engine-level (hard, soft) of a score: medium folded into soft."""
    return score_.hard, score_.medium * MEDIUM_UNIT + score_.soft


def _late_schedule():
    """SOURCE -> one 3-day job -> SINK, all at delay 0, critical path 1 day: 2 days late, makespan 3, no resource
    use.
    """
    jobs = [
        JobModel(
            id="s",
            project_id="P",
            job_type="SOURCE",
            execution_modes=[ExecutionModeModel(id="ms", duration=0)],
            successor_job_ids=["a"],
        ),
        JobModel(
            id="a", project_id="P", execution_modes=[ExecutionModeModel(id="ma", duration=3)], successor_job_ids=["t"]
        ),
        JobModel(id="t", project_id="P", job_type="SINK", execution_modes=[ExecutionModeModel(id="mt", duration=0)]),
    ]
    allocations = [
        AllocationModel(id=job.id, job_id=job.id, execution_mode_id=job.execution_modes[0].id, delay=0) for job in jobs
    ]
    return ProjectJobScheduleModel(
        projects=[ProjectModel(id="P", release_date=0, critical_path_duration=1)],
        resources=[ResourceModel(id="R", capacity=1, renewable=True)],
        jobs=jobs,
        allocations=allocations,
        delay_range_size=5,
    ).to_core()


def test_weight_none_means_the_component_default():
    """weight=None scores like the explicit default weights."""
    explicit = [type(spec)(weight=weight) for spec, (_, _, weight) in zip(get_constraints(), EXPECTED_INFO)]
    schedule = _late_schedule()
    raw = pjs.constraint_costs(schedule)
    assert score(raw) == score(raw, explicit)
    assert score(raw) == _engine(pjs.calculate_score(schedule))


def test_the_medium_level_folds_into_soft():
    schedule = _late_schedule()
    raw = pjs.constraint_costs(schedule)
    assert {name: entry["costs"] for name, entry in raw.items()} == {
        "non_renewable_resource_capacity_cost": [0.0],
        "renewable_resource_capacity_cost": [0.0],
        "project_delay_cost": [2.0],
        "makespan_cost": [3.0],
    }
    recomputed = pjs.calculate_score(schedule)
    assert (recomputed.hard, recomputed.medium, recomputed.soft) == (0, -2, -3)
    assert score(raw) == (0, -3 - 2 * MEDIUM_UNIT)
    others = [spec for spec in get_constraints() if spec.name != "project_delay_cost"]
    assert score(raw, [*others, ProjectDelayCost(level="hard")]) == (-2, -3)
    assert score(raw, [*others, ProjectDelayCost(level="soft")]) == (0, -5)
    assert score(raw, [*others, ProjectDelayCost(weight=3)]) == (0, -3 - 6 * MEDIUM_UNIT)


def _solve_late(picks):
    schedule = _late_schedule()
    schedule.set_assignment([0, -1, 0])  # the solver places the 3-day job
    pjs.solve(schedule, time_limit_seconds=0.3, random_seed=1, constraints=picks)
    return schedule


def test_the_solver_reports_the_level_the_selection_gives_the_medium_term():
    """On soft, and on hard at one unit per day (not 10^9)."""
    others = [spec for spec in get_constraints() if spec.name != "project_delay_cost"]
    default = _solve_late(get_constraints())
    assert (default.score.hard, default.score.medium, default.score.soft) == (0, -2, -3)
    assert score(pjs.constraint_costs(default)) == _engine(default.score)
    for pick, expected in ((ProjectDelayCost(level="soft"), (0, 0, -5)), (ProjectDelayCost(level="hard"), (-2, 0, -3))):
        picks = [*others, pick]
        schedule = _solve_late(picks)
        assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == expected
        assert score(pjs.constraint_costs(schedule), picks) == (schedule.score.hard, schedule.score.soft)


def _fast_or_slow():
    """Two projects of one job each, FAST (needs the only unit of a non-renewable stock) or SLOW, so at most one is
    fast. P (critical path 0, so its delay is its end day): 1 day or 3. Q (critical path 100, never late): 2
    days or 5. P fast + Q slow: delay 1, makespan 5; P slow + Q fast: delay 3, makespan 3. The modes are in the
    same order, so one swap turns one choice into the other.
    """
    projects, jobs, allocations = [], [], []
    for project, critical_path, fast, slow in (("P", 0, 1, 3), ("Q", 100, 2, 5)):
        projects.append(ProjectModel(id=project, release_date=0, critical_path_duration=critical_path))
        modes = [
            ExecutionModeModel(
                id=f"{project}-fast",
                duration=fast,
                resource_requirements=[ResourceRequirementModel(resource_id="S", requirement=1)],
            ),
            ExecutionModeModel(id=f"{project}-slow", duration=slow),
        ]
        jobs.append(
            JobModel(
                id=f"{project}-job", project_id=project, execution_modes=modes, successor_job_ids=[f"{project}-end"]
            )
        )
        jobs.append(
            JobModel(
                id=f"{project}-end",
                project_id=project,
                job_type="SINK",
                execution_modes=[ExecutionModeModel(id=f"{project}-end-mode", duration=0)],
            )
        )
        allocations.append(AllocationModel(id=f"{project}-job", job_id=f"{project}-job"))
        allocations.append(
            AllocationModel(
                id=f"{project}-end", job_id=f"{project}-end", execution_mode_id=f"{project}-end-mode", delay=0
            )
        )
    return ProjectJobScheduleModel(
        projects=projects,
        resources=[ResourceModel(id="S", capacity=1, renewable=False, project_id="P")],
        jobs=jobs,
        allocations=allocations,
        delay_range_size=3,
    ).to_core()


def test_demoting_the_medium_term_changes_the_trade_off():
    """With the delay on medium P is fast (delay 1, makespan 5). On soft, 3 + 2 * 3 = 9 beats 1 + 2 * 5 = 11."""
    capacity = [non_renewable_resource_capacity_cost, renewable_resource_capacity_cost]
    medium = [*capacity, project_delay_cost, MakespanCost(weight=2)]
    schedule = _fast_or_slow()
    pjs.solve(schedule, time_limit_seconds=0.3, random_seed=1, constraints=medium)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (0, -1, -10)
    assert score(pjs.constraint_costs(schedule), medium) == _engine(schedule.score)

    demoted = [*capacity, ProjectDelayCost(level="soft"), MakespanCost(weight=2)]
    schedule = _fast_or_slow()
    pjs.solve(schedule, time_limit_seconds=0.3, random_seed=1, constraints=demoted)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (0, 0, -9)
    assert score(pjs.constraint_costs(schedule), demoted) == (0, -9)


def _solve_reporting(run, schedule):
    """Solve `schedule` on one start with `run(solver, schedule)` and record every on_new_best score."""
    reported = []
    cfg = pjs.SolverConfig()
    cfg.stop.time_limit_seconds = 0.4
    cfg.run.random_seed = 1
    cfg.run.on_new_best = lambda _step, best: reported.append((best.hard, best.medium, best.soft))
    run(pjs.Solver(cfg), schedule)
    return reported


def test_the_plugin_solve_reports_each_level_unfolded():
    """With project_delay_cost on soft at weight 10^9 the soft total is 2 * 10^9 + 3. It must stay soft in
    schedule.score and in every new best, not decode into medium.
    """
    picks = [
        non_renewable_resource_capacity_cost,
        renewable_resource_capacity_cost,
        ProjectDelayCost(level="soft", weight=MEDIUM_UNIT),
        makespan_cost,
    ]
    schedule = _late_schedule()
    schedule.set_assignment([0, -1, 0])  # the solver places the 3-day job
    reported = _solve_reporting(lambda solver, s: solver.solve_with_constraints(s, picks), schedule)
    final = (schedule.score.hard, schedule.score.medium, schedule.score.soft)
    assert final == (0, 0, -(2 * MEDIUM_UNIT + 3))  # the case a decoded fold would misfile
    assert score(pjs.constraint_costs(schedule), picks) == (final[0], final[2])
    assert reported and all(medium == 0 for _, medium, _ in reported)
    assert reported[-1] == final


@pytest.mark.parametrize(
    "run",
    [
        pytest.param(lambda solver, schedule: solver.solve(schedule), id="default"),
        pytest.param(
            lambda solver, schedule: solver.solve_with_constraints(schedule, get_constraints()),
            id="plugin",
        ),
    ],
)
def test_on_new_best_ends_on_the_final_score(run):
    """New bests improve strictly and end on schedule.score, in its levels."""
    schedule = build_schedule()
    reported = _solve_reporting(run, schedule)
    assert reported[-1] == (schedule.score.hard, schedule.score.medium, schedule.score.soft)
    assert all(earlier < later for earlier, later in pairwise(reported))


# _late_schedule(): one 3-day job, 2 days of project delay (medium), makespan 3 (soft), no resource use. Every
# constraint is global, so the knobs shape each total once. The engine's Score has integer levels, so the
# comparisons use integral weights.


def _zero_budget(schedule, picks):
    """The engine's score of `schedule` as it is under `picks`: a solve without time."""
    before = schedule.assignment()
    config = pjs.SolverConfig()
    config.stop.time_limit_seconds = 0
    pjs.Solver(config).solve_with_constraints(schedule, picks)
    assert schedule.assignment() == before
    return _engine(schedule.score)


REPEAT = [MakespanCost(), MakespanCost(weight=2, exponent=2)]


def test_naming_a_constraint_twice_scores_both_picks():
    """Each pick of a constraint is scored on its own, and the picks add up."""
    picks = [ProjectDelayCost(), MakespanCost(weight=10), MakespanCost()]
    assert _zero_budget(_late_schedule(), picks) == (0, -2 * MEDIUM_UNIT - 11 * 3)
    assert get_constraints([MakespanCost(), MakespanCost()]) == [MakespanCost(), MakespanCost()]
    schedule = build_schedule()
    pjs.solve(schedule, time_limit_seconds=0.3, random_seed=1, constraints=[*get_constraints(), *REPEAT])
    assert score(pjs.constraint_costs(schedule), [*get_constraints(), *REPEAT]) == pytest.approx(
        _engine(schedule.score)
    )


def test_a_repeated_pick_by_hand():
    """The makespan plus twice its square: 3 + 2 x 3^2 = 21."""
    raw = pjs.constraint_costs(_late_schedule(), REPEAT)
    assert list(raw) == ["makespan_cost", "makespan_cost#2"]
    first, second = raw.values()
    assert first["costs"] == second["costs"] == [3.0]
    assert first["global"] and "units" not in first
    assert (first["weight"], first["exponent"], second["weight"], second["exponent"]) == (1.0, 1.0, 2.0, 2.0)
    assert first["name"] == second["name"] == "makespan_cost"
    assert second["default_weight"] == 1.0
    assert second["medium_fold"] == {"kind": "into_soft", "unit": float(MEDIUM_UNIT)}
    expected = (0, -(3 + 2 * 3**2))
    assert expected == (0, -21)
    assert score(raw, REPEAT) == expected
    # The default costs have the name once; the second pick reads the same raw costs.
    assert score(pjs.constraint_costs(_late_schedule()), REPEAT) == expected
    assert _zero_budget(_late_schedule(), REPEAT) == expected


def test_identical_picks_count_twice():
    picks = [MakespanCost(), MakespanCost()]
    assert score(pjs.constraint_costs(_late_schedule()), picks) == (0, -6.0)
    assert _zero_budget(_late_schedule(), picks) == (0, -6.0)
    assert list(pjs.constraint_costs(_late_schedule(), picks)) == ["makespan_cost", "makespan_cost#2"]


def test_the_keys_follow_the_pick_order_of_each_name():
    picks = [
        MakespanCost(weight=1),
        ProjectDelayCost(),
        MakespanCost(weight=2),
        NonRenewableResourceCapacityCost(),
        MakespanCost(weight=3),
    ]
    raw = pjs.constraint_costs(_late_schedule(), picks)
    assert {key: entry["weight"] for key, entry in raw.items()} == {
        "non_renewable_resource_capacity_cost": 1.0,
        "project_delay_cost": 1.0,
        "makespan_cost": 1.0,
        "makespan_cost#2": 2.0,
        "makespan_cost#3": 3.0,
    }
    assert [key for key in raw if key.startswith("makespan")] == ["makespan_cost", "makespan_cost#2", "makespan_cost#3"]
    expected = (0, -2 * MEDIUM_UNIT - 18)
    assert score(raw, picks) == expected
    assert _zero_budget(_late_schedule(), picks) == expected


def test_a_repeated_medium_pick_adds_up():
    picks = [ProjectDelayCost(), ProjectDelayCost(weight=2)]
    assert score(pjs.constraint_costs(_late_schedule()), picks) == (0, -6 * MEDIUM_UNIT)
    schedule = _late_schedule()
    _zero_budget(schedule, picks)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (0, -6, 0)
    mixed = [ProjectDelayCost(), ProjectDelayCost(level="hard"), ProjectDelayCost(level="soft", offset=1)]
    assert score(pjs.constraint_costs(_late_schedule(), mixed), mixed) == (-2, -2 * MEDIUM_UNIT - 1)
    schedule = _late_schedule()
    _zero_budget(schedule, mixed)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (-2, -2, -1)


@pytest.mark.parametrize(
    ("pick", "expected"),
    [
        # Each total is shaped once: makespan 3, delay 2, resources 0.
        (MakespanCost(offset=1), (0, -2.0)),
        (MakespanCost(offset=5), (0, 0.0)),
        (MakespanCost(offset=5, clip=False), (0, 2.0)),  # a makespan under day 5 is rewarded
        (MakespanCost(offset=-1), (0, -4.0)),  # a negative offset adds to a non-zero total
        (MakespanCost(offset=1, exponent=3), (0, -8.0)),
        (MakespanCost(offset=5, exponent=3, clip=False), (0, 8.0)),  # (3 - 5)^3
        (ProjectDelayCost(offset=1), (0, -1 * MEDIUM_UNIT)),
        (ProjectDelayCost(offset=4, clip=False), (0, 2 * MEDIUM_UNIT)),
        # On soft: hard refuses the literal formula with an offset.
        (ProjectDelayCost(offset=4, clip=False, level="soft"), (0, 2.0)),
        (ProjectDelayCost(offset=1, level="hard"), (-1, 0.0)),  # hard takes the threshold
        (RenewableResourceCapacityCost(level="soft", offset=1, clip=False), (0, 1.0)),  # once, not per day
        (RenewableResourceCapacityCost(offset=-2), (0, 0.0)),  # a raw 0 stays 0 under the threshold
        (RenewableResourceCapacityCost(level="soft", offset=-2, clip=False), (0, -2.0)),
        (NonRenewableResourceCapacityCost(level="soft", weight=4, offset=0.5, clip=False), (0, 2.0)),
    ],
)
def test_offsets_by_hand_on_both_paths(pick, expected):
    """Threshold sign(x) max(0, |x| - offset)^e and literal (x - offset)^e by hand: the mirror and the engine
    agree.
    """
    assert score(pjs.constraint_costs(_late_schedule()), [pick]) == expected
    raw = pjs.constraint_costs(_late_schedule(), [pick])
    entry = next(iter(raw.values()))
    assert (entry["offset"], entry["clip"]) == (float(pick.offset), pick.clip)
    assert score(raw, [pick]) == expected
    assert _zero_budget(_late_schedule(), [pick]) == expected


def test_offset_zero_reproduces_the_plain_scores():
    """With offset 0 both modes give the plain shaping."""
    plain = replace_default(get_constraints(), "makespan_cost", MakespanCost(exponent=2))
    shifted = [type(spec)(exponent=spec.exponent, offset=0.0, clip=False) for spec in plain]
    raw, solved = _raw()
    assert score(raw, shifted) == score(raw, plain)
    engines = [_zero_budget(solved, picks) for picks in (plain, shifted)]
    assert engines[0] == engines[1] == score(raw, plain)
    for entry in raw.values():
        assert (entry["offset"], entry["clip"]) == (0.0, True)
        assert "units" not in entry


SELECTIONS = {
    "repeat": [*get_constraints(), *REPEAT, ProjectDelayCost(weight=2, exponent=2)],
    "repeat-and-offsets": [
        NonRenewableResourceCapacityCost(),
        NonRenewableResourceCapacityCost(level="soft", offset=1, clip=False),  # hard refuses the literal formula
        NonRenewableResourceCapacityCost(offset=1),
        RenewableResourceCapacityCost(),
        RenewableResourceCapacityCost(offset=-1),
        ProjectDelayCost(),
        ProjectDelayCost(offset=5, exponent=2),
        ProjectDelayCost(offset=-2, clip=False, level="soft", weight=3),
        MakespanCost(offset=20),
        MakespanCost(offset=40, clip=False, weight=2),
    ],
}


@pytest.mark.parametrize("picks", list(SELECTIONS.values()), ids=list(SELECTIONS))
def test_score_matches_the_engine_for_repeats_and_offsets(picks):
    raw, solved = _raw()
    engine = _zero_budget(solved, picks)
    python = score(pjs.constraint_costs(solved, picks), picks)
    assert python.hard == engine[0]
    assert python.soft == pytest.approx(engine[1])
    assert score(raw, picks) == python  # the default costs score the repeats too


@pytest.mark.parametrize("picks", list(SELECTIONS.values()), ids=list(SELECTIONS))
def test_full_assert_solves_with_repeats_and_offsets(picks):
    schedule = build_schedule()
    config = pjs.SolverConfig()
    config.run.full_assert = True
    config.run.random_seed = 3
    config.run.parallel_solver_count = 1
    config.stop.step_limit = 2000
    config.stop.time_limit_seconds = 30
    pjs.Solver(config).solve_with_constraints(schedule, picks)
    raw = pjs.constraint_costs(schedule, picks)
    assert len(raw) == len(picks)
    python = score(raw, picks)
    engine = _engine(schedule.score)
    assert python.hard == engine[0]
    assert python.soft == pytest.approx(engine[1])
    assert score(pjs.constraint_costs(schedule), picks) == python


def test_a_soft_constraint_can_move_to_medium():
    """With twice the makespan on medium next to the delay, 3 + 2 * 3 = 9 beats 1 + 2 * 5 = 11. At the default
    levels the delay alone decides.
    """
    capacity = [non_renewable_resource_capacity_cost, renewable_resource_capacity_cost]
    picks = [*capacity, project_delay_cost, MakespanCost(level=Level.MEDIUM, weight=2)]
    schedule = _fast_or_slow()
    pjs.solve(schedule, time_limit_seconds=0.3, random_seed=1, constraints=picks)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (0, -9, 0)
    assert score(pjs.constraint_costs(schedule), picks) == _engine(schedule.score)


def test_core_refuses_an_unknown_level_like_the_python_base():
    pick = SimpleNamespace(name="makespan_cost", weight=None, level="firm", exponent=1.0)
    with pytest.raises(ValueError, match="level must be 'hard', 'medium' or 'soft', not 'firm'"):
        pjs.solve(build_schedule(), time_limit_seconds=0.1, constraints=[pick])
    with pytest.raises(ValueError, match="level must be 'hard', 'medium' or 'soft', not 'firm'"):
        pjs.constraint_costs(_late_schedule(), [pick])


def test_a_pick_without_level_is_refused():
    """A duck-typed pick without `level` is refused on every path."""
    pick = SimpleNamespace(name="makespan_cost", weight=None, exponent=1.0)
    with pytest.raises(AttributeError, match="level"):
        pjs.solve(build_schedule(), time_limit_seconds=0.1, constraints=[pick])
    with pytest.raises(AttributeError, match="level"):
        pjs.constraint_costs(_late_schedule(), [pick])
    with pytest.raises(AttributeError, match="level"):
        score(pjs.constraint_costs(_late_schedule()), [pick])


@pytest.mark.parametrize(
    ("picks", "expected"),
    [
        # _late_schedule(): makespan 3, delay 2, resources 0; every total shaped once.
        ([MakespanCost(level="medium")], (0, -3 * MEDIUM_UNIT)),
        ([MakespanCost(level=Level.HARD)], (-3, 0)),
        ([MakespanCost(level=Level.MEDIUM, weight=2)], (0, -6 * MEDIUM_UNIT)),  # weight in medium units
        ([RenewableResourceCapacityCost(level="medium", offset=1, clip=False)], (0, MEDIUM_UNIT)),
        ([ProjectDelayCost(level=Level.SOFT, weight=2)], (0, -4)),
        ([NonRenewableResourceCapacityCost(level="soft", offset=2, clip=False)], (0, 2)),
        # Each pick on its own level: the makespan on soft, beyond day 1 on medium, 2 x beyond day 2 on hard,
        # and 2 x (3 - 5) = -4 on soft, a reward.
        (
            [
                MakespanCost(),
                MakespanCost(level="medium", offset=1),
                MakespanCost(level="hard", weight=2, offset=2),
                MakespanCost(level="soft", weight=2, offset=5, clip=False),
            ],
            (-2, -2 * MEDIUM_UNIT - 3 + 4),
        ),
        (
            [
                ProjectDelayCost(),
                ProjectDelayCost(level=Level.HARD, weight=3, offset=1),
                ProjectDelayCost(level=Level.SOFT, offset=5, clip=False),
            ],
            (-3, -2 * MEDIUM_UNIT + 3),
        ),
    ],
)
def test_levels_by_hand_on_both_paths(picks, expected):
    """A pick's level moves its term; the weight is in units of that level."""
    assert score(pjs.constraint_costs(_late_schedule()), picks) == expected
    raw = pjs.constraint_costs(_late_schedule(), picks)
    for pick, key in zip(picks, instance_keys(picks)):
        assert raw[key]["level"] == (pick.level or raw[key]["default_level"]), key
    assert score(raw, picks) == expected
    assert _zero_budget(_late_schedule(), picks) == expected


def test_a_repeat_on_medium_reports_its_level_unfolded():
    picks = [ProjectDelayCost(level="soft"), MakespanCost(), MakespanCost(level="medium")]
    schedule = _late_schedule()
    _zero_budget(schedule, picks)
    assert (schedule.score.hard, schedule.score.medium, schedule.score.soft) == (0, -3, -5)


def test_a_repeat_is_checked_on_its_own_level():
    """The second pick's level is checked like the first's, on both paths."""
    pick = SimpleNamespace(name="makespan_cost", weight=None, level="firm", exponent=1.0)
    with pytest.raises(ValueError, match="constraint 'makespan_cost': level must be 'hard', 'medium' or 'soft'"):
        _zero_budget(_late_schedule(), [MakespanCost(), pick])
    with pytest.raises(ValueError, match="constraint 'makespan_cost': level must be 'hard', 'medium' or 'soft'"):
        score(pjs.constraint_costs(_late_schedule()), [MakespanCost(), pick])


HARD_REFUSAL = (
    "constraint {q}: clip=False with a non-zero offset cannot be hard, because hard 0 must mean no "
    "violation; use clip=True (a threshold) or another level"
)


def _refusal(call):
    with pytest.raises(ValueError) as refused:
        call()
    return str(refused.value)


@pytest.mark.parametrize("offset", [2.5, -2.5])
@pytest.mark.parametrize(
    "pick",
    [
        lambda offset: RenewableResourceCapacityCost(offset=offset, clip=False),  # the default level, hard
        lambda offset: RenewableResourceCapacityCost(level="hard", offset=offset, clip=False),
        lambda offset: NonRenewableResourceCapacityCost(offset=offset, clip=False),  # hard by default
        lambda offset: MakespanCost(level="hard", offset=offset, clip=False),
        lambda offset: ProjectDelayCost(level=Level.HARD, offset=offset, clip=False),
    ],
    ids=[
        "renewable-default-hard",
        "renewable-level-hard",
        "non-renewable-default-hard",
        "makespan-moved-to-hard",
        "delay-moved-to-hard",
    ],
)
def test_the_literal_offset_is_refused_on_hard_on_every_path(pick, offset):
    """A positive offset would turn an unused capacity into a reward that cancels another hard violation; a
    negative one would charge a schedule without any. The engine and the `score()` mirror refuse it with the
    same message.
    """
    spec = pick(offset)
    message = HARD_REFUSAL.format(q=repr(spec.name))
    repeated = [type(spec)(), spec]  # a refused repeat next to its accepted first instance
    assert _refusal(lambda: pjs.solve(build_schedule(), time_limit_seconds=0.1, constraints=[spec])) == message
    assert _refusal(lambda: _zero_budget(_late_schedule(), repeated)) == message
    assert _refusal(lambda: pjs.constraint_costs(_late_schedule(), [spec])) == message
    assert _refusal(lambda: pjs.constraint_costs(_late_schedule(), repeated)) == message
    assert _refusal(lambda: score(pjs.constraint_costs(_late_schedule()), [spec])) == message
    assert _refusal(lambda: score(pjs.constraint_costs(_late_schedule()), repeated)) == message


@pytest.mark.parametrize("offset", [3.0, -3.0])
def test_the_same_literal_pick_on_soft_is_accepted(offset):
    """(0 - offset) on the renewable total, on soft; medium folds into soft here, so it takes the literal formula
    too.
    """
    pick = RenewableResourceCapacityCost(level="soft", offset=offset, clip=False)
    expected = (0, offset)
    assert score(pjs.constraint_costs(_late_schedule()), [pick]) == expected
    raw = pjs.constraint_costs(_late_schedule(), [pick])
    entry = raw["renewable_resource_capacity_cost"]
    assert (entry["level"], entry["clip"]) == ("soft", False)
    assert score(raw, [pick]) == expected
    assert _zero_budget(_late_schedule(), [pick]) == expected
    schedule = build_schedule()
    full = [RenewableResourceCapacityCost(), pick]
    pjs.solve(schedule, time_limit_seconds=0.2, random_seed=1, constraints=full)
    assert score(pjs.constraint_costs(schedule), full) == pytest.approx(_engine(schedule.score))
    medium = RenewableResourceCapacityCost(level="medium", offset=offset, clip=False)
    assert score(pjs.constraint_costs(_late_schedule()), [medium]) == (0, offset * MEDIUM_UNIT)
    assert _zero_budget(_late_schedule(), [medium]) == (0, offset * MEDIUM_UNIT)


@pytest.mark.parametrize(
    ("pick", "expected"),
    [
        # _late_schedule(): the project delay of 2 days, moved to hard.
        (ProjectDelayCost(level="hard", offset=1), (-1, 0.0)),  # clip=True on hard: a threshold
        (ProjectDelayCost(level="hard", offset=-1), (-3, 0.0)),  # adds 1 to the non-zero total
        (ProjectDelayCost(level="hard", clip=False), (-2, 0.0)),  # clip=False with offset 0: plain
        (ProjectDelayCost(level="hard", offset=0.0, clip=False), (-2, 0.0)),
        (RenewableResourceCapacityCost(offset=-1), (0, 0.0)),  # no overload: a threshold adds nothing to 0
    ],
)
def test_the_allowed_combinations_on_hard(pick, expected):
    assert score(pjs.constraint_costs(_late_schedule()), [pick]) == expected
    assert _zero_budget(_late_schedule(), [pick]) == expected


def test_the_refusal_comes_after_every_knob_of_a_duck_typed_pick():
    """The check runs after all knobs of a pick are read: the level it ends on decides."""
    moved = SimpleNamespace(
        name="renewable_resource_capacity_cost", weight=None, level="soft", exponent=1.0, offset=1.0, clip=False
    )
    assert _zero_budget(_late_schedule(), [moved]) == (0, 1.0)
    kept = SimpleNamespace(
        name="renewable_resource_capacity_cost", weight=None, level=None, exponent=1.0, offset=1.0, clip=False
    )
    message = HARD_REFUSAL.format(q="'renewable_resource_capacity_cost'")
    assert _refusal(lambda: _zero_budget(_late_schedule(), [kept])) == message
    assert _refusal(lambda: pjs.constraint_costs(_late_schedule(), [kept])) == message
    assert _refusal(lambda: score(pjs.constraint_costs(_late_schedule()), [kept])) == message
