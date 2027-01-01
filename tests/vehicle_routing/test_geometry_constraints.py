"""Geometry constraints, with expected values by hand. tests/engine/score_test.cpp tests the geometry itself."""

import math

import pytest

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import EnclosingCircleRadiusCost, score

EARTH_RADIUS = 6_371_000.0


def _plan(points, *, depot=(0.0, 0.0), max_route_radius_meters=0.0):
    locations = [vrp.Location(*depot), *(vrp.Location(*point) for point in points)]
    visits = [vrp.Visit(str(i), str(i), i + 1, 1, 0, 100_000, 0) for i in range(len(points))]
    vehicle = vrp.Vehicle("V", 100, 0, max_route_radius_meters=max_route_radius_meters)
    vehicle.visit_indices = list(range(len(points)))
    plan = vrp.VehicleRoutePlan("geometry", locations, [vehicle], visits)
    plan.rebuild_unassigned_pool()
    return plan


def _cost(plan, name="enclosing_circle_radius_cost"):
    return sum(vrp.constraint_costs(plan)[name]["costs"])


@pytest.mark.parametrize("points", [[], [(1.0, 1.0)], [(1.0, 1.0), (1.0, 1.0)]])
def test_zero_radius_for_fewer_than_two_distinct_points(points):
    assert _cost(_plan(points)) == pytest.approx(0.0)


def test_enclosing_circle_is_not_depot_radius_and_shaping_is_exact():
    # The visits are ~111 m apart near 1°E, the depot is ~111 km away: only max_route_radius_cost sees the
    # depot.
    plan = _plan([(0.0, 1.0), (0.0, 1.001)], max_route_radius_meters=1.0)
    radius = EARTH_RADIUS * math.radians(0.0005)
    assert _cost(plan) == pytest.approx(radius)
    assert _cost(plan, "max_route_radius_cost") > 100_000

    raw = vrp.constraint_costs(plan)
    shaped = score(raw, [EnclosingCircleRadiusCost(weight=2, exponent=2)])
    assert shaped.hard == 0
    assert shaped.soft == pytest.approx(-2 * radius**2)
