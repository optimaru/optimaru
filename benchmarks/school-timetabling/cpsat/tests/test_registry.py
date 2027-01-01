"""Constraint catalog (plugins) assembly: default-configuration equivalence + custom-constraint examples.

Custom constraints are outside validate.validate_timetable's scope, so these
tests check the resulting timetable directly.
"""

from dataclasses import dataclass

import pytest
from helpers import NO_WEIGHTS, course, make_problem, slot, teacher
from ortools.sat.python import cp_model

from school_timetabling_cpsat.model.domain.entities import ClassGroup
from school_timetabling_cpsat.model.domain.enums import Weekday
from school_timetabling_cpsat.model.domain.solution import SolveStatus
from school_timetabling_cpsat.model.solver.config import ObjectiveWeights, SolverConfig
from school_timetabling_cpsat.model.solver.registry import (
    CONSTRAINT_TYPE_BY_NAME,
    ENGINE_DEFAULTS,
    UNASSIGNED_WEIGHT,
    Constraint,
    TeacherGapCost,
    UnassignedLessonsCost,
    default_constraints,
    merge,
)
from school_timetabling_cpsat.model.solver.solver import solve
from school_timetabling_cpsat.model.solver.variables import TimetableVariables
from school_timetabling_cpsat.model.validate import validate_timetable

# custom plugin examples


@dataclass(frozen=True)
class NoLateFriday:
    """Custom hard example: the given teacher has no lessons from period late_from on Fridays.

    Returns no penalty expression (None), so it acts purely as a hard constraint.
    """

    teacher_id: str
    late_from: int = 5
    name: str = "no_late_friday"

    def build(self, model: cp_model.CpModel, variables: TimetableVariables) -> None:
        for (teacher_id, timeslot), busy in variables.teacher_busy.items():
            if teacher_id == self.teacher_id and timeslot.day == Weekday.FRI and timeslot.period >= self.late_from:
                model.add(busy == 0)


@dataclass(frozen=True)
class FirstPeriodLoad:
    """Custom soft example: counts the total lessons placed in period 1 as a penalty."""

    name: str = "first_period_load"

    def build(self, model: cp_model.CpModel, variables: TimetableVariables) -> cp_model.LinearExpr | None:
        first = [var for (_course_id, timeslot), var in variables.x.items() if timeslot.period == 1]
        return cp_model.LinearExpr.sum(first) if first else None


@dataclass(frozen=True)
class WeightedFirstPeriodLoad(FirstPeriodLoad):
    """Custom soft example that carries its own weight."""

    weight: int = 1


def _solve(problem, *, weights=NO_WEIGHTS, constraints=None):
    config = SolverConfig(time_limit_seconds=5.0, num_workers=4, weights=weights)
    return solve(problem, config, constraints=constraints)


def _with(weights, *extra):
    """Puts custom constraints on top of the default configuration."""
    return (*default_constraints(weights), *extra)


def _friday_only_problem(periods_per_week: int):
    """A one-class problem with Mon–Thu fully blocked, so only Friday (6 periods) is available."""
    unavailable = frozenset(slot(day, period) for day in range(4) for period in range(1, 7))
    return make_problem(
        [course(periods_per_week=periods_per_week, max_periods_per_day=periods_per_week)],
        [teacher()],
        class_groups=[ClassGroup(id="C1", name="C1", grade=1, unavailable=unavailable)],
        days=5,
        periods=6,
    )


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


def test_examples_satisfy_the_protocol():
    """Hard or soft, they satisfy the same single protocol."""
    assert isinstance(NoLateFriday("T1"), Constraint)
    assert isinstance(FirstPeriodLoad(), Constraint)
    assert all(isinstance(constraint, Constraint) for constraint in default_constraints())


# custom hard injection


def test_custom_hard_blocks_late_friday_slots():
    """With 3 periods to place only on Friday, the custom hard constraint blocks period 5 and later."""
    problem = _friday_only_problem(periods_per_week=3)
    baseline = _solve(problem)
    assert baseline.status.has_solution  # without it, periods up to 6 are free

    timetable = _solve(problem, constraints=_with(NO_WEIGHTS, NoLateFriday("T1")))
    assert timetable.status.has_solution
    assert validate_timetable(problem, timetable) == []  # the 10 default hard constraints still hold
    assert all(lesson.slot.day == Weekday.FRI for lesson in timetable.lessons)
    assert all(lesson.slot.period < 5 for lesson in timetable.lessons)


def test_custom_hard_makes_overfull_friday_infeasible():
    """5 Friday periods become impossible under the custom hard constraint (periods 1–4 only)."""
    problem = _friday_only_problem(periods_per_week=5)
    assert _solve(problem).status.has_solution  # possible without it

    infeasible = _solve(problem, constraints=_with(NO_WEIGHTS, NoLateFriday("T1")))
    assert infeasible.status == SolveStatus.INFEASIBLE
    assert infeasible.lessons == ()


# custom soft injection


def test_custom_soft_steers_away_from_first_period():
    """A period-1 penalty pushes lessons to period 2 and later, and the penalty is reported as 0."""
    problem = make_problem([course(periods_per_week=2, max_periods_per_day=2)], [teacher()], days=1, periods=3)
    weights = ObjectiveWeights(**dict.fromkeys(NO_WEIGHTS.model_dump(), 0), first_period_load=1)

    timetable = _solve(problem, weights=weights, constraints=_with(weights, FirstPeriodLoad()))
    assert timetable.status.has_solution
    assert {lesson.slot.period for lesson in timetable.lessons} == {2, 3}
    assert timetable.penalties["first_period_load"] == 0
    # Default terms are reported as well (terms with nothing to count are omitted as before).
    assert {"teacher_gap_cost", "teacher_workday_cost", "class_gap_cost"} <= set(timetable.penalties)


def test_custom_soft_counts_forced_first_period():
    """A lesson fixed to period 1 counts as custom penalty 1."""
    problem = make_problem(
        [course(periods_per_week=1, fixed_slots=frozenset({slot(0, 1)}))],
        [teacher()],
        days=1,
        periods=3,
    )
    weights = ObjectiveWeights(**dict.fromkeys(NO_WEIGHTS.model_dump(), 0), first_period_load=1)

    timetable = _solve(problem, weights=weights, constraints=_with(weights, FirstPeriodLoad()))
    assert timetable.status.has_solution
    assert timetable.penalties["first_period_load"] == 1
    assert timetable.objective_value == 1


def test_unspecified_custom_weight_defaults_to_one():
    """A custom term without a weight enters the objective with weight 1."""
    problem = make_problem([course(periods_per_week=2, max_periods_per_day=2)], [teacher()], days=1, periods=3)

    timetable = _solve(problem, constraints=_with(NO_WEIGHTS, FirstPeriodLoad()))
    assert timetable.status.has_solution
    assert {lesson.slot.period for lesson in timetable.lessons} == {2, 3}
    assert timetable.penalties["first_period_load"] == 0


# weight mapping


def test_weight_for_declared_extra_and_unknown_names():
    weights = ObjectiveWeights(first_period_load=2)
    assert weights.weight_for("teacher_gap_cost") == 20  # declared fields keep their defaults
    assert weights.weight_for("first_period_load") == 2  # a custom term given as an extra
    assert weights.weight_for("unknown_term") == 1  # an unspecified custom term is 1


def test_invalid_extra_weight_rejected():
    with pytest.raises(ValueError, match="non-negative integer"):
        ObjectiveWeights(first_period_load=-1)
    with pytest.raises(ValueError, match="non-negative integer"):
        ObjectiveWeights(first_period_load="heavy")


def test_instance_weight_wins_over_objective_weights():
    """When a constraint instance carries a weight, that is the source."""
    problem = make_problem(
        [course(periods_per_week=1, fixed_slots=frozenset({slot(0, 1)}))], [teacher()], days=1, periods=3
    )
    weights = ObjectiveWeights(**dict.fromkeys(NO_WEIGHTS.model_dump(), 0), first_period_load=1)

    # ObjectiveWeights says 1, but the instance carries 5.
    timetable = _solve(problem, weights=weights, constraints=_with(weights, WeightedFirstPeriodLoad(weight=5)))
    assert timetable.penalties["first_period_load"] == 1
    assert timetable.objective_value == 5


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
    base = default_constraints()
    merged = merge(base, UnassignedLessonsCost(level="soft"), NoLateFriday("T1"))

    assert [c.name for c in merged] == [*[c.name for c in base], "no_late_friday"]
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
