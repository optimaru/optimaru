"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru.pickup_delivery import disruption
from optimaru.pickup_delivery.constraints import DisruptionCost, get_constraints
from optimaru.pickup_delivery.models import (
    DeliveryModel,
    DepotModel,
    PdpInput,
    PdpRequest,
    PdpSolution,
    PdpStop,
    StopModel,
    TravelProfile,
    VehicleModel,
    solve_request,
)

PLACES = {"v": 0, "w": 0, "ap": 100, "ad": 200, "bp": 300, "bd": 400, "cp": 500, "cd": 600, "ep": 150, "ed": 250}
# Not what a solve finds by itself: both vehicles start at 0 and one would take the line in order.
REFERENCE = {"v": ["cp", "ap", "cd", "ad"], "w": ["bp", "bd"]}


def _stop(name: str) -> StopModel:
    return StopModel(id=name, location=(37.5, 127.0), max_end_time=10**7, service_duration=60)


def _request(requests: str = "abc", seed: int = 1) -> PdpRequest:
    """Everything sits on a line."""
    order = ["v", "w", *(f"{name}{end}" for name in requests for end in "pd")]
    return PdpRequest(
        time_limit_seconds=0.3,
        random_seed=seed,
        model_input=PdpInput(
            depots=[DepotModel(id=name, location=(37.5, 127.0)) for name in "vw"],
            vehicles=[VehicleModel(id=name, capacity=5, start_depot=name, max_stops=0) for name in "vw"],
            deliveries=[
                DeliveryModel(id=name, demand=1, pickup=_stop(f"{name}p"), dropoff=_stop(f"{name}d"))
                for name in requests
            ],
            profiles={
                "default": TravelProfile(durations={a: {b: abs(PLACES[a] - PLACES[b]) for b in order} for a in order})
            },
        ),
    )


def _solution(routes: dict[str, list[str]], unassigned=()) -> PdpSolution:
    def planned(name: str) -> PdpStop:
        return PdpStop(stop_id=name, delivery_id=name[0], pickup=name.endswith("p"), arrival_time=0)

    return PdpSolution(
        routes={vehicle: [planned(name) for name in route] for vehicle, route in routes.items()},
        unassigned=list(unassigned),
        score="0hard/0medium/0soft",
        feasible=True,
        total_driving_seconds=0,
    )


def _vehicle_of(solution: PdpSolution) -> dict[str, str]:
    return {stop.stop_id: vehicle for vehicle, stops in solution.routes.items() for stop in stops}


def test_the_report_counts_the_stops_that_left_their_vehicle():
    request, reference = _request(), _solution(REFERENCE)
    assert disruption(request, reference, reference) == (0, {}, 0)
    moved = _solution({"v": ["cp", "cd"], "w": ["ap", "bp", "ad", "bd"]})
    report = disruption(request, moved, reference)
    assert report.changed == 2  # ap and ad left v
    assert report.by_unit == {"v": 2}
    # Only cp keeps its predecessor (the start of v): cd now follows cp, ap starts w, bp
    # follows ap, ad follows bp and bd follows ad.
    assert report.reordered == 5
    dropped = _solution({"v": ["ap", "ad"], "w": ["bp", "bd"]}, unassigned=["c"])
    # cp, cd unassigned (their predecessors changed too); ap first now, ad after it
    assert disruption(request, dropped, reference) == (2, {"v": 2}, 4)


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_vehicles_of_a_grown_request(as_dict):
    reference = _solution(REFERENCE)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve_request(_request("abce", seed=2), constraints=picks)  # e is new: it never counts
    before, after = _vehicle_of(reference), _vehicle_of(kept)
    assert {stop: after.get(stop) for stop in before} == before
    assert {"ep", "ed"} <= after.keys()
    assert disruption(_request("abce"), kept, reference).changed == 0


def test_routing_a_request_the_reference_left_unassigned_costs_nothing():
    reference = _solution({"v": ["ap", "ad"], "w": ["bp", "bd"]}, unassigned=["c"])
    picks = [*get_constraints(), DisruptionCost(reference=reference, weight=1000)]
    kept = solve_request(_request(), constraints=picks)
    assert kept.unassigned == []
    assert disruption(_request(), kept, reference).changed == 0
