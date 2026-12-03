"""Minimal-disruption replanning: `DisruptionCost` with a reference timetable, and `disruption()`."""

import copy

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling.constraints import DisruptionCost, get_constraints
from optimaru.school_timetabling.models import TimetableRequest, TimetableResultModel

from .conftest import demo_problem, solve_dict


def _slots(result: dict, course_id: str) -> list[tuple[int, int]]:
    return sorted((x["slot"]["day"], x["slot"]["period"]) for x in result["lessons"] if x["course_id"] == course_id)


def _times(result: dict) -> list[tuple[str, int, int]]:
    return sorted((x["course_id"], x["slot"]["day"], x["slot"]["period"]) for x in result["lessons"])


def _grown() -> dict:
    """The demo school with a fifth period on Friday and a new one-period course of C1 there."""
    problem = demo_problem()
    problem["calendar"]["periods_per_day"]["4"] = 5
    course = copy.deepcopy(next(c for c in problem["courses"] if c["id"] == "C1-ENG"))
    course.update(id="C1-ENG2", periods_per_week=1)
    problem["courses"].append(course)
    return problem


@pytest.fixture(scope="module")
def reference() -> dict:
    return solve_dict(demo_problem(), time_limit_seconds=2.0, random_seed=1, stop_at_first_feasible=True)


def test_the_report_counts_the_periods_at_another_time(reference):
    request = TimetableRequest(model_input=demo_problem())
    assert st.disruption(request, reference, reference) == (0, {}, None)
    # The earliest Korean period and the latest Math period of C1 trade times: two periods
    # moved, however the courses' other periods sit around them.
    korean, math = _slots(reference, "C1-KOR")[0], _slots(reference, "C1-MATH")[-1]
    swapped = copy.deepcopy(reference)
    for lesson in swapped["lessons"]:
        at = (lesson["slot"]["day"], lesson["slot"]["period"])
        if (lesson["course_id"], at) in {("C1-KOR", korean), ("C1-MATH", math)}:
            day, period = math if at == korean else korean
            lesson["slot"] = {"day": day, "period": period}
    report = st.disruption(request, swapped, TimetableResultModel.model_validate(reference))
    assert report.changed == 2
    assert report.by_unit == {korean: 1, math: 1}
    dropped = {"lessons": [x for x in reference["lessons"] if x["course_id"] != "C1-SCI"]}
    assert st.disruption(request, dropped, reference).changed == 3  # its three periods are unassigned


@pytest.mark.parametrize("as_model", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_times_of_a_grown_problem(reference, as_model):
    given = TimetableResultModel.model_validate(reference) if as_model else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve_dict(_grown(), constraints=picks, time_limit_seconds=0.5, random_seed=2, initial_solution=reference)
    assert [x for x in _times(kept) if x[0] != "C1-ENG2"] == _times(reference)
    assert _slots(kept, "C1-ENG2") == [(4, 5)]
    assert st.disruption(TimetableRequest(model_input=_grown()), kept, reference).changed == 0
