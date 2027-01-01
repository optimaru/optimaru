"""The ``constraints=`` path of solve() and solve_request(), and partial timetabling."""

import random

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling.constraints import (
    UNASSIGNED_LESSONS_SOFT_WEIGHT,
    TeacherGapCost,
    UnassignedLessonsCost,
    list_constraints,
)

from .._picks import replace_default, without
from .conftest import DEMO_STEPS, solve_dict

# The default weights of the soft constraints.
DEFAULT_WEIGHTS = {
    "teacher_gap_cost": 20,
    "teacher_workday_cost": 3,
    "teacher_free_day_cost": 30,
    "class_gap_cost": 10,
    "avoided_period_cost": 5,
    "non_preferred_period_cost": 1,
}


def _tiny_table() -> "st.Timetable":
    """1 day x 4 periods, one teacher and one class, lessons in periods 1 and 3: teacher_gap_cost 1,
    teacher_workday_cost 1, class_gap_cost 1, everything else 0.
    """
    lessons = [st.Lesson(f"L{k}", 0, k, [0]) for k in range(2)]
    table = st.Timetable([0, 0, 0, 0], [1, 2, 3, 4], lessons)
    table.teacher_count = 1
    table.class_count = 1
    table.teacher_max_per_day = [6]
    table.teacher_max_per_week = [-1]
    table.teacher_max_consecutive = [4]
    table.teacher_preferred_free_days = [0]
    table.course_daily_limit = [1, 1]
    table.set_assignment([0, 2])  # periods 1 and 3 -> one gap between them
    return table


def _weighted(penalties: dict[str, int], weights: dict[str, int]) -> float:
    return float(sum(weights[name] * count for name, count in penalties.items()))


def test_list_constraints_matches_core_registry():
    names = list_constraints()
    assert names == list(st.CONSTRAINT_NAMES) == st._core.list_constraints()  # a list, like the other packages
    assert len(names) == 17  # fixed_slots_cost / parallel_groups_cost included
    assert [spec.name for spec in st.get_constraints()] == names


def test_default_assembly_matches_the_full_recompute(problem):
    """The default assembly equals the full recompute on random assignments."""
    converted = st.convert_problem(problem)
    st.prepare(converted.table)
    calculator = st.default_calculator()  # all 17, the component default weights
    rng = random.Random(42)
    slot_count = converted.table.slot_count()
    lesson_count = len(converted.table.lessons)
    for _ in range(30):
        converted.table.set_assignment([rng.randrange(-1, slot_count) for _ in range(lesson_count)])
        mono = st.calculate_score(converted.table)
        plugin = calculator.score(converted.table)
        assert (plugin.hard, plugin.soft) == (mono.hard, mono.soft)


def test_plugin_solve_default_assembly_parity(problem):
    """Hard 0, and the penalties and the objective match the full recompute."""
    result = solve_dict(
        problem,
        constraints=st.get_constraints(),
        time_limit_seconds=20.0,
        random_seed=7,
        stop_at_first_feasible=True,
    )
    assert result["status"] == "FEASIBLE"
    assert result["notes"] == []
    assert len(result["lessons"]) == 40

    # The result, written onto a fresh conversion, has the same score.
    converted = st.convert_problem(problem)
    st.inject_solution(converted, result["lessons"])
    rescore = st.calculate_score(converted.table)
    costs = st.constraint_costs(converted.table)
    assert rescore.hard == 0
    assert {name: int(sum(costs[name]["costs"])) for name in DEFAULT_WEIGHTS} == result["penalties"]
    assert result["objective_value"] == _weighted(result["penalties"], DEFAULT_WEIGHTS) == -rescore.soft


def test_weight_override_applies_to_score_and_result(problem):
    """A changed weight reaches the calculator's score and the result."""
    # teacher_gap_cost is 1, so the weight is the cost.
    table = _tiny_table()
    default_soft = st.default_calculator().score(table).soft

    doubled = st.DecomposedCalculator(
        replace_default(st.get_constraints(), "teacher_gap_cost", TeacherGapCost(weight=40))
    )
    score = doubled.score(table)
    assert score.hard == 0
    assert score.soft == default_soft - 20  # gap 1 x (40 - 20)
    totals = {t["name"]: t for t in doubled.constraint_totals()}
    assert totals["teacher_gap_cost"]["cost"] == 40.0
    assert totals["teacher_gap_cost"]["level"] == "soft"
    assert totals["teacher_gap_cost"]["label"] == ""

    spec_list = st.DecomposedCalculator([TeacherGapCost(weight=40)])
    assert spec_list.score(table).soft == -40.0

    # objective_value uses the changed weight.
    result = solve_dict(
        problem,
        constraints=replace_default(st.get_constraints(), "teacher_gap_cost", TeacherGapCost(weight=40)),
        time_limit_seconds=20.0,
        random_seed=7,
        stop_at_first_feasible=True,
    )
    assert result["status"] == "FEASIBLE"
    effective = dict(DEFAULT_WEIGHTS, teacher_gap_cost=40)
    assert result["objective_value"] == _weighted(result["penalties"], effective)


def test_constraint_totals_follow_the_catalog_order():
    table = _tiny_table()
    calculator = st.default_calculator()
    calculator.score(table)
    assert [t["name"] for t in calculator.constraint_totals()] == list_constraints()
    assert list(calculator.constraint_costs(table)) == list_constraints()


def test_drop_component(problem):
    """A constraint left out is not scored and has weight 0 in the result."""
    assembly = without(st.get_constraints(), "teacher_workday_cost")
    assert len(assembly) == 16  # 17 defaults (the two structural constraints included) - 1
    assert "teacher_gap_cost" in {spec.name for spec in assembly}

    table = _tiny_table()
    calculator = st.DecomposedCalculator(assembly)
    score = calculator.score(table)
    names = {t["name"] for t in calculator.constraint_totals()}
    assert "teacher_workday_cost" not in names
    # Without the workday: 1 x 3 less.
    assert score.soft == st.default_calculator().score(table).soft + 3

    result = solve_dict(
        problem,
        constraints=assembly,
        time_limit_seconds=20.0,
        random_seed=7,
        stop_at_first_feasible=True,
    )
    assert result["status"] == "FEASIBLE"
    effective = dict(DEFAULT_WEIGHTS, teacher_workday_cost=0)
    assert result["objective_value"] == _weighted(result["penalties"], effective)


def _over_constrained(problem: dict) -> dict:
    """The demo school without Friday: 20 weekly periods per class, 16 cells."""
    problem["calendar"]["periods_per_day"]["4"] = 0
    return problem


def test_relaxed_unassigned_lessons_return_a_partial_timetable(problem):
    problem = _over_constrained(problem)
    relaxed = replace_default(
        st.get_constraints(),
        "unassigned_lessons_cost",
        UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT),
    )

    strict = solve_dict(problem, solver_parameters=DEMO_STEPS, random_seed=7)
    partial = solve_dict(problem, constraints=relaxed, solver_parameters=DEMO_STEPS, random_seed=7)

    # Hard: the periods that do not fit stay hard violations.
    assert strict["status"] == "INFEASIBLE"
    assert len(strict["lessons"]) == 40, "with unassigned_lessons_cost hard the search gives every lesson a slot"

    # Soft: the status leaves the unassigned lessons out.
    assert partial["status"] == "FEASIBLE"
    assert 0 < len(partial["lessons"]) < 40
    assert partial["penalties"]["unassigned_lessons_cost"] == 40 - len(partial["lessons"])
    assert partial["objective_value"] == _weighted(
        partial["penalties"], dict(DEFAULT_WEIGHTS, unassigned_lessons_cost=10_000)
    )
    # 2 classes x 16 cells = 32 at most.
    assert len(partial["lessons"]) <= 32


def test_relaxed_unassigned_lessons_do_not_unassign_what_fits(problem):
    """Where everything fits, the soft unassigned_lessons_cost drops no lesson. Without `stop_at_first_feasible`,
    which would return a timetable without lessons (hard 0).
    """
    result = solve_dict(
        problem,
        constraints=replace_default(
            st.get_constraints(), "unassigned_lessons_cost", UnassignedLessonsCost(level="soft", weight=10_000)
        ),
        solver_parameters=DEMO_STEPS,
        random_seed=7,
    )
    assert result["status"] == "FEASIBLE"
    assert len(result["lessons"]) == 40
    assert result["penalties"]["unassigned_lessons_cost"] == 0
    assert result["notes"] == []


def test_unassigned_lessons_stay_hard_without_the_override(problem):
    """A selection with a hard unassigned_lessons_cost counts unassigned lessons as a failed search."""
    problem = _over_constrained(problem)
    result = solve_dict(
        problem,
        constraints=replace_default(st.get_constraints(), "teacher_gap_cost", TeacherGapCost(weight=40)),
        solver_parameters=DEMO_STEPS,
        random_seed=7,
    )
    assert result["status"] == "INFEASIBLE"
    assert len(result["lessons"]) == 40
    assert "unassigned_lessons_cost" not in result["penalties"]


def test_unknown_or_invalid_constraint_raises(problem):
    with pytest.raises(ValueError, match="unknown constraint"):
        st.constraints.spec_named("teacher_gap_costs")
    with pytest.raises(ValueError, match="unknown constraint"):
        st.DecomposedCalculator().add("no_such_constraint")
    with pytest.raises(ValueError, match="canonical"):
        solve_dict(problem, mode="quickstart", constraints=st.get_constraints())
    with pytest.raises(ValueError, match="must not be empty"):
        solve_dict(problem, constraints=[], time_limit_seconds=0.1)


def test_a_plain_list_may_pick_a_constraint_twice(problem):
    """The picks add up: objective_value has weight 20 + 4 for the teacher gaps."""
    picks = [*st.get_constraints(), TeacherGapCost(), TeacherGapCost(weight=4)]
    result = solve_dict(problem, constraints=picks, time_limit_seconds=5.0, random_seed=7, stop_at_first_feasible=True)
    assert result["status"] == "FEASIBLE"
    effective = dict(DEFAULT_WEIGHTS, teacher_gap_cost=20 + 20 + 4)
    assert result["objective_value"] == pytest.approx(_weighted(result["penalties"], effective))


def test_one_hard_instance_keeps_unassigned_lessons_hard(problem):
    """One hard pick of unassigned_lessons_cost is enough: no lesson is left out."""
    picks = [
        *without(st.get_constraints(), "unassigned_lessons_cost"),
        UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT),
        UnassignedLessonsCost(),
    ]
    result = solve_dict(_over_constrained(problem), constraints=picks, solver_parameters=DEMO_STEPS, random_seed=7)
    assert result["status"] == "INFEASIBLE"
    assert len(result["lessons"]) == 40, "one hard instance: the search gives every lesson a slot"
    assert "unassigned_lessons_cost" not in result["penalties"]
    # Both soft: an unplaced period costs the sum of the weights.
    soft_twice = [
        *without(st.get_constraints(), "unassigned_lessons_cost"),
        UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT),
        UnassignedLessonsCost(level="soft", weight=1),
    ]
    partial = solve_dict(
        _over_constrained(problem), constraints=soft_twice, solver_parameters=DEMO_STEPS, random_seed=7
    )
    assert partial["status"] == "FEASIBLE"
    unassigned = partial["penalties"]["unassigned_lessons_cost"]
    assert unassigned > 0
    rest = {name: count for name, count in partial["penalties"].items() if name != "unassigned_lessons_cost"}
    assert partial["objective_value"] == pytest.approx(
        _weighted(rest, DEFAULT_WEIGHTS) + (UNASSIGNED_LESSONS_SOFT_WEIGHT + 1) * unassigned
    )


def test_soft_weights_need_not_be_integers(problem):
    """A fractional weight reaches objective_value as given."""
    result = solve_dict(
        problem,
        constraints=replace_default(st.get_constraints(), "teacher_gap_cost", TeacherGapCost(weight=2.5)),
        time_limit_seconds=5.0,
        random_seed=7,
        stop_at_first_feasible=True,
    )
    effective = dict(DEFAULT_WEIGHTS, teacher_gap_cost=2.5)
    assert result["objective_value"] == pytest.approx(_weighted(result["penalties"], effective))


def test_structural_constraints_assemble_like_any_other(problem):
    """fixed_slots_cost and parallel_groups_cost can be picked, cost 0 and stay hard."""
    assembly = st.get_constraints([st.constraints.fixed_slots_cost, st.constraints.parallel_groups_cost])
    assert [spec.name for spec in assembly] == ["fixed_slots_cost", "parallel_groups_cost"]
    converted = st.convert_problem(problem)
    calculator = st.DecomposedCalculator(assembly)
    assert calculator.score(converted.table).hard == 0
    assert {t["name"]: t["cost"] for t in calculator.constraint_totals()} == {
        "fixed_slots_cost": 0.0,
        "parallel_groups_cost": 0.0,
    }
    result = solve_dict(problem, constraints=st.get_constraints(), solver_parameters=DEMO_STEPS, random_seed=7)
    assert result["status"] in ("FEASIBLE", "INFEASIBLE")
