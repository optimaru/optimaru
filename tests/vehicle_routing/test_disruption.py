"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru.vehicle_routing import disruption
from optimaru.vehicle_routing.constraints import DisruptionCost, get_constraints
from optimaru.vehicle_routing.models import (
    RoutePlanRequest,
    disruption_reference,
    explain_request,
    recommend_request,
    solve_request,
    with_initial_solution,
)

from .test_initial_solution import problem, routes, solution_of

REFERENCE = {"v": ["a", "b", "c"], "w": ["d", "e"]}


def test_the_report_counts_the_visits_that_left_their_vehicle_and_the_reordered_ones():
    request = problem()
    reference = solution_of(REFERENCE)
    assert disruption(request, reference, reference) == (0, {}, 0)
    moved = solution_of({"v": ["a", "c"], "w": ["b", "d", "e"]})
    # b left v; c now follows a, b starts w and d follows b.
    assert disruption(request, moved, reference) == (1, {"v": 1}, 3)
    # e is now unassigned: changed, but not reordered.
    dropped = solution_of({"v": ["a", "b", "c"], "w": ["d"]}, unassigned=["e"])
    assert disruption(request, dropped, reference) == (1, {"w": 1}, 0)


def test_what_the_request_no_longer_has_drops_out_of_the_reference():
    request = problem()
    data = request.model_dump()
    data["model_input"]["vehicles"] = [v for v in data["model_input"]["vehicles"] if v["id"] == "v"]
    data["model_input"]["visits"] = [v for v in data["model_input"]["visits"] if v["id"] != "b"]
    durations = data["model_input"]["profiles"]["default"]["durations"]
    data["model_input"]["profiles"]["default"]["durations"] = {
        a: {b: t for b, t in row.items() if b != "b"} for a, row in durations.items() if a != "b"
    }
    smaller = RoutePlanRequest.model_validate(data)
    earlier = solution_of(REFERENCE)  # names vehicle w and visit b, which `smaller` lacks
    disruption_reference(smaller, earlier)  # no ValueError
    kept = solution_of({"v": ["a", "c", "d", "e"]})
    assert disruption(smaller, kept, earlier).changed == 0  # d and e had nowhere to stay
    assert disruption(smaller, solution_of({"v": ["c", "d", "e"]}, unassigned=["a"]), earlier).changed == 1


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_routes(as_dict):
    request = problem(time_limit_seconds=30)
    reference = solution_of(REFERENCE)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1e6)]
    kept = solve_request(request.model_copy(update={"random_seed": 3}), constraints=picks)
    now = routes(kept)
    assert all(set(route) <= set(now[vehicle]) for vehicle, route in REFERENCE.items())  # f is new
    assert disruption(request, kept, reference).changed == 0


def test_recommend_and_explain_count_against_a_reference():
    moved = solution_of({"v": ["a", "c"], "w": ["b", "d", "e"]}, unassigned=["f"])
    request = with_initial_solution(problem(), moved)
    picks = [*get_constraints(), DisruptionCost(reference=solution_of(REFERENCE), weight=1e6)]
    assert recommend_request(request, "b", constraints=picks)[0]["list"] == "v"
    assert explain_request(request, constraints=picks)["placed"][0]["id"] == "b"  # the one that moved gains most
