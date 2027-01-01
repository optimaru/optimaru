"""The engine checks the assignment and the coordinates before it uses them."""

import math

import pytest

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import get_constraints

from .._settings import step_limited


def problem(consumer_location=(51.5, -0.1)):
    facilities = [
        fl.Facility("f0", fl.Location(51.50, -0.10), 100, 10),
        fl.Facility("f1", fl.Location(51.51, -0.11), 200, 10),
    ]
    consumers = [fl.Consumer("c0", fl.Location(*consumer_location), 1), fl.Consumer("c1", fl.Location(51.52, -0.12), 1)]
    return fl.FacilityLocationProblem(facilities, consumers)


def test_set_assignment_refuses_a_facility_out_of_range():
    p = problem()
    for bad in (2, 5, -2):
        with pytest.raises(ValueError, match="consumer c1: facility .* out of range -1..1"):
            p.set_assignment([0, bad])
    assert p.assignment() == [-1, -1]


def test_a_facility_out_of_range_is_refused_wherever_it_is_read():
    p = problem()
    consumers = p.consumers
    consumers[0].facility = 5  # written past set_assignment
    p.consumers = consumers
    calls = [
        lambda: p.total_cost(),
        lambda: p.used_facility_count(),
        lambda: p.total_distance_meters(),
        lambda: fl.calculate_score(p),
        lambda: fl.constraint_costs(p),
        lambda: fl.recommend_placements(p, "c1"),
        lambda: fl.solve(p, config=step_limited(fl, 10_000)),
        lambda: fl.solve(p, config=step_limited(fl, 10_000), constraints=get_constraints()),
    ]
    for call in calls:
        with pytest.raises(ValueError, match="consumer c0: facility 5 is out of range -1..1"):
            call()


@pytest.mark.parametrize("coordinate", [math.nan, math.inf, 1e300])
def test_a_coordinate_that_is_no_distance_is_refused(coordinate):
    with pytest.raises(ValueError, match="finite numbers"):
        fl.Location(coordinate, 0.0).distance_to(fl.Location(0.0, 0.0))
    p = problem(consumer_location=(coordinate, -0.1))
    with pytest.raises(ValueError, match="finite numbers"):
        fl.calculate_score(p)
    with pytest.raises(ValueError, match="finite numbers"):
        fl.solve(p, time_limit_seconds=0.1)
