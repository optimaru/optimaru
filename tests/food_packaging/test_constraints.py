"""Constraint spot checks: re-verifies the hand-computed cases of the C++ tests through _core.

Per-constraint values are read from `constraint_costs()` (the raw cost per unit, summed
here), the only per-constraint surface."""

import pytest

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import get_constraints

BIG = 1_000_000_000
PA_S, PA_L, PB = 0, 1, 2  # the three products of the test matrix (A large keeps the matrix shape)


def make_schedule(operator_count, lines, loose_jobs=(), pooled_jobs=()):
    """Build a schedule with a fixed three-product cleaning matrix.

    lines: [(operator_index, [(product, duration, ideal_end, max_end), ...])]
    """
    products = [fp.Product("1", "Product A small"), fp.Product("2", "Product A large"), fp.Product("3", "Product B")]
    cleanup = [
        0, 0, 40,  # previous: A small
        5, 0, 40,  # previous: A large
        60, 60, 0,  # previous: B
    ]  # fmt: skip
    jobs = []
    core_lines = []

    def add_job(spec):
        product, duration, ideal, max_end = spec
        index = len(jobs)
        jobs.append(fp.Job(str(index), f"job{index}", product, duration, 0, ideal, max_end))
        return index

    for operator_index, specs in lines:
        indices = [add_job(spec) for spec in specs]
        core_lines.append(fp.Line(str(len(core_lines)), f"Line {len(core_lines)}", 0, operator_index, indices))
    for spec in loose_jobs:
        add_job(spec)
    pool = [add_job(spec) for spec in pooled_jobs]
    operators = [fp.Operator(f"Operator {o + 1}") for o in range(operator_count)]
    return fp.PackagingSchedule(0, 14 * 24 * 60, products, cleanup, operators, core_lines, jobs, pool)


def raw_total(schedule, name):
    """The raw cost of one constraint, summed over its units (lines, then the pool)."""
    return sum(fp.constraint_costs(schedule)[name]["costs"])


def test_max_end_time_cost():
    # J1 fits 200 exactly; J2 ends at 350, 100 minutes late against maxEnd 250.
    schedule = make_schedule(1, [(0, [(PA_S, 200, BIG, 200), (PA_S, 150, BIG, 250)])])
    assert fp.calculate_score(schedule) == fp.Score(-100, 0, -(350 * 350))
    assert raw_total(schedule, "max_end_time_cost") == 100


def test_cleanup_chain_shadows():
    # B -> A small cleaning 60 minutes: J1 cleans [100,160) then produces 160..260.
    schedule = make_schedule(1, [(0, [(PB, 100, BIG, BIG), (PA_S, 100, BIG, BIG)])])
    schedule.update_shadow_variables()
    j1 = schedule.jobs[1]
    assert j1.line_index == 0
    assert (j1.start_cleaning_minute, j1.start_production_minute, j1.end_minute) == (100, 160, 260)
    j0 = schedule.jobs[0]
    assert (j0.start_cleaning_minute, j0.start_production_minute, j0.end_minute) == (0, 0, 100)


def test_operator_cleaning_conflict_cost():
    # Lines 0/1 share operator 0: cleaning windows [10,70) and [30,90) overlap 40 minutes.
    schedule = make_schedule(
        2,
        [
            (0, [(PB, 10, BIG, BIG), (PA_S, 100, BIG, BIG)]),
            (0, [(PB, 30, BIG, BIG), (PA_S, 100, BIG, BIG)]),
            (1, [(PB, 5, BIG, BIG), (PA_S, 100, BIG, BIG)]),
        ],
    )
    assert raw_total(schedule, "operator_cleaning_conflict_cost") == 40
    assert raw_total(schedule, "squared_makespan_cost") == 170 * 170 + 190 * 190 + 165 * 165


def test_unassigned_jobs_cost():
    # Both loose jobs (outside any list) and jobs in the pool count as unassigned.
    schedule = make_schedule(
        1,
        [(0, [(PA_S, 100, BIG, BIG)])],
        loose_jobs=[(PA_S, 200, BIG, BIG)],
        pooled_jobs=[(PB, 50, BIG, BIG)],
    )
    assert fp.calculate_score(schedule) == fp.Score(0, -250, -(100 * 100))
    assert raw_total(schedule, "unassigned_jobs_cost") == 250


def test_squared_makespan_cost():
    # Line 0: 100 minutes. Line 1: ends at 200 + cleaning 40 + 1000 = 1240.
    schedule = make_schedule(
        2,
        [(0, [(PA_S, 100, BIG, BIG)]), (1, [(PA_S, 200, BIG, BIG), (PB, 1000, BIG, BIG)])],
        loose_jobs=[(PA_S, 6000, BIG, BIG)],
    )
    assert fp.calculate_score(schedule) == fp.Score(0, -6000, -(100 * 100 + 1240 * 1240))


def test_missing_cleanup_raises():
    schedule = make_schedule(1, [(0, [(PB, 100, BIG, BIG), (PA_S, 100, BIG, BIG)])])
    cleanup = schedule.cleanup_minutes
    cleanup[PB * 3 + PA_S] = -1  # remove the entry for the pair
    schedule.cleanup_minutes = cleanup
    with pytest.raises(ValueError, match="Cleanup duration"):
        fp.calculate_score(schedule)


def test_operator_helpers():
    # The shared cleaning windows of lines 0/1 overlap 58 minutes; hill climbing separates them to 0.
    schedule = make_schedule(
        2,
        [
            (0, [(PB, 10, BIG, BIG), (PA_S, 100, BIG, BIG)]),
            (0, [(PB, 12, BIG, BIG), (PA_S, 100, BIG, BIG)]),
            (1, [(PB, 300, BIG, BIG), (PA_S, 100, BIG, BIG)]),
        ],
    )
    assert raw_total(schedule, "operator_cleaning_conflict_cost") == 58
    assert fp.improve_operator_assignment(schedule) is True
    assert raw_total(schedule, "operator_cleaning_conflict_cost") == 0


def _with_missing_pair(schedule):
    cleanup = schedule.cleanup_minutes
    cleanup[PB * 3 + PA_S] = -1  # B may never be followed by A small
    schedule.cleanup_minutes = cleanup
    return schedule


def test_missing_cleanup_raises_on_every_score_path():
    # The constraint path used to read the missing entry as -1 minute of cleaning.
    schedule = _with_missing_pair(make_schedule(1, [(0, [(PB, 100, BIG, BIG), (PA_S, 100, BIG, BIG)])]))
    with pytest.raises(ValueError, match="Cleanup duration"):
        fp.calculate_score(schedule)
    with pytest.raises(ValueError, match="Cleanup duration"):
        fp.constraint_costs(schedule)


@pytest.mark.parametrize("constraints", [None, "default"])
def test_solve_refuses_a_missing_pair_it_could_meet(constraints):
    picks = get_constraints() if constraints else None
    # A fine order to start from: the search could still put A small after B.
    schedule = _with_missing_pair(make_schedule(1, [(0, [(PA_S, 100, BIG, BIG), (PB, 100, BIG, BIG)])]))
    with pytest.raises(ValueError, match="Cleanup duration"):
        fp.solve(schedule, time_limit_seconds=0.2, random_seed=1, constraints=picks)
    # Scoring the fine order stays allowed.
    assert fp.calculate_score(schedule).hard == 0


def test_inputs_changed_after_a_score_are_prepared_again():
    schedule = make_schedule(1, [(0, [(PA_S, 100, BIG, BIG)])], loose_jobs=[(PA_S, 50, BIG, BIG)])
    assert fp.calculate_score(schedule) == fp.Score(0, -50, -(100 * 100))
    # A list naming a job that does not exist was read out of bounds before.
    lines = schedule.lines
    lines[0].jobs = [0, 7]
    schedule.lines = lines
    for call in (fp.calculate_score, fp.constraint_costs, fp.improve_operator_assignment):
        with pytest.raises(ValueError, match="out of range"):
            call(schedule)
    with pytest.raises(ValueError, match="out of range"):
        schedule.update_shadow_variables()
    # A job added after the first score is scored, not read past the old tables.
    lines[0].jobs = [0, 2]
    schedule.lines = lines
    schedule.jobs = [*schedule.jobs, fp.Job("2", "job2", PA_S, 30, 0, BIG, BIG)]
    assert fp.calculate_score(schedule) == fp.Score(0, -50, -(130 * 130))
    assert raw_total(schedule, "squared_makespan_cost") == 130 * 130
    assert fp.recommend_placements(schedule, "1")


def test_pins_set_after_a_solve_hold_in_the_next_one():
    specs = [(PA_S, 60, BIG, BIG)] * 6
    schedule = make_schedule(2, [(0, []), (1, [])], loose_jobs=specs)
    fp.solve(schedule, time_limit_seconds=0.2, random_seed=1)
    # Everything on line 0 and pinned there: far from the best, so a search that
    # ignored the pins would move it.
    jobs = schedule.jobs
    for job in jobs:
        job.pinned = True
    schedule.jobs = jobs
    lines = schedule.lines
    lines[0].jobs, lines[1].jobs = [0, 1, 2, 3, 4, 5], []
    schedule.lines = lines
    schedule.unassigned_jobs = []
    for picks in (None, get_constraints()):
        fp.solve(schedule, time_limit_seconds=0.2, random_seed=2, constraints=picks)
        assert [list(line.jobs) for line in schedule.lines] == [[0, 1, 2, 3, 4, 5], []]


def test_magnitudes_that_could_overflow_are_refused():
    schedule = make_schedule(1, [(0, [(PA_S, 2**31, BIG, BIG), (PA_S, 1, BIG, BIG)])])
    with pytest.raises(ValueError, match="2\\^31 minutes"):
        fp.calculate_score(schedule)
    schedule = make_schedule(1, [(0, [(PA_S, 100, 2**40 + 1, BIG)])])
    with pytest.raises(ValueError, match="2\\^40 minutes"):
        fp.calculate_score(schedule)
