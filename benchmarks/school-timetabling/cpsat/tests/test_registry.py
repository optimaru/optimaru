"""Constraint catalog assembly: the default configuration, replaced entries and refused knobs."""

import pytest
from helpers import NO_WEIGHTS, course, make_problem, slot, teacher

from school_timetabling_cpsat.model.domain.solution import SolveStatus
from school_timetabling_cpsat.model.solver.config import SolverConfig
from school_timetabling_cpsat.model.solver.registry import (
    CONSTRAINT_TYPE_BY_NAME,
    ENGINE_DEFAULTS,
    UNASSIGNED_WEIGHT,
    TeacherGapCost,
    UnassignedLessonsCost,
    default_constraints,
    merge,
)
from school_timetabling_cpsat.model.solver.solver import solve


def _solve(problem, *, constraints=None):
    config = SolverConfig(time_limit_seconds=5.0, num_workers=4, weights=NO_WEIGHTS)
    return solve(problem, config, constraints=constraints)


# default registry equivalence


def test_explicit_default_constraints_match_default_solve():
    """Injecting the default configuration explicitly gives exactly the default solve result."""
    problem = make_problem(
        [course(periods_per_week=2, max_periods_per_day=2, fixed_slots=frozenset({slot(0, 1), slot(0, 5)}))],
        [teacher()],
        days=1,
        periods=5,
    )
    config = SolverConfig(time_limit_seconds=5.0, num_workers=4)

    implicit = solve(problem, config)
    explicit = solve(problem, config, constraints=default_constraints(config.weights))

    assert explicit.status == implicit.status
    assert explicit.lessons == implicit.lessons
    assert explicit.penalties == implicit.penalties
    assert explicit.objective_value == implicit.objective_value


# relaxing unassigned_lessons_cost (hard <-> soft)


def test_unassigned_lessons_cost_can_be_relaxed_into_a_penalty():
    """The same constraint with level="soft" allows unassigned lessons and counts them as a penalty."""
    # 3 periods but only 2 periods a day -> impossible as hard, 1 period unassigned when relaxed
    problem = make_problem([course(periods_per_week=3, max_periods_per_day=3)], [teacher()], days=1, periods=2)

    assert _solve(problem).status == SolveStatus.INFEASIBLE

    relaxed = merge(default_constraints(NO_WEIGHTS), UnassignedLessonsCost(level="soft", weight=100))
    timetable = _solve(problem, constraints=relaxed)
    assert timetable.status.has_solution
    assert len(timetable.lessons) == 2
    assert timetable.penalties["unassigned_lessons_cost"] == 1
    assert timetable.objective_value == 100


def test_relaxed_unassigned_lessons_default_to_weight_one():
    """weight=None is the engine default, 1, on either level, not the partial-timetabling weight.

    Pass weight=UNASSIGNED_WEIGHT (10000) for partial timetabling: at 1 a lesson is dropped to
    save a single teacher gap (20)."""
    assert UnassignedLessonsCost(level="soft").effective_weight == 1
    assert UnassignedLessonsCost(level="soft", weight=UNASSIGNED_WEIGHT).effective_weight == UNASSIGNED_WEIGHT == 10_000


def test_merge_replaces_in_place_and_appends_new_names():
    """merge replaces same-named entries in place and appends only new names."""
    *base, last = default_constraints()
    merged = merge(base, UnassignedLessonsCost(level="soft"), last)

    assert [c.name for c in merged] == [*[c.name for c in base], last.name]
    assert merged[0] == UnassignedLessonsCost(level="soft")


#: Hard constraints this CP-SAT model states as model constraints, without a penalty form. The
#: engine can demote them (level_flippable), this path refuses level="soft".
_STRUCTURAL_ON_CPSAT = (
    "class_conflict_cost",
    "teacher_conflict_cost",
    "disallowed_slot_cost",
    "room_capacity_cost",
    "course_max_periods_per_day_cost",
    "block_adjacency_cost",
    "teacher_max_periods_cost",
    "teacher_max_consecutive_periods_cost",
)


def _solve_with(override):
    problem = make_problem([course(periods_per_week=1)], [teacher()], days=1, periods=2)
    return _solve(problem, constraints=merge(default_constraints(NO_WEIGHTS), override))


@pytest.mark.parametrize("name", _STRUCTURAL_ON_CPSAT)
def test_structural_hard_constraints_refuse_soft_on_cpsat(name):
    assert ENGINE_DEFAULTS[name].level_flippable, "the engine demotes it; only CP-SAT refuses"
    with pytest.raises(ValueError, match="enforces it structurally, so level='soft' is not supported"):
        _solve_with(CONSTRAINT_TYPE_BY_NAME[name](level="soft"))


def test_a_constraint_that_is_never_flippable_refuses_soft():
    """parallel_groups_cost refuses level="soft" in the engine too."""
    with pytest.raises(ValueError, match="is always hard"):
        _solve_with(CONSTRAINT_TYPE_BY_NAME["parallel_groups_cost"](level="soft"))


@pytest.mark.parametrize(
    ("constraint", "message"),
    [
        (TeacherGapCost(exponent=2.0), "exponent 2.0 is not supported by CP-SAT"),
        (TeacherGapCost(weight=2.5), "CP-SAT needs an integer weight"),
    ],
    ids=["exponent", "non-integer-weight"],
)
def test_knobs_a_linear_integer_objective_cannot_honour_raise(constraint, message):
    with pytest.raises(ValueError, match=message):
        _solve_with(constraint)
