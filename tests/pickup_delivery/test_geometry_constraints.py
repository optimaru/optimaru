"""Geometry constraints, with expected values by hand. tests/engine/score_test.cpp tests the geometry itself."""

import math

import pytest

import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import EnclosingCircleRadiusCost, score

EARTH_RADIUS = 6_371_000.0


def _plan(points, *, depot=(0.0, 0.0), max_route_radius=0.0):
    locations = [pdp.Location(*depot), *(pdp.Location(*point) for point in points)]
    nodes = []
    deliveries = []
    for delivery_index in range(len(points) // 2):
        pickup = 2 * delivery_index
        dropoff = pickup + 1
        nodes.append(pdp.Node(f"P{delivery_index}", pickup + 1, 0, 100_000, 0, delivery_index, True))
        nodes.append(pdp.Node(f"D{delivery_index}", dropoff + 1, 0, 100_000, 0, delivery_index, False))
        deliveries.append(pdp.Delivery(str(delivery_index), pickup, pickup + 1, 1))
    vehicle = pdp.Vehicle("V", 100, 0, max_route_radius_meters=max_route_radius)
    vehicle.node_indices = list(range(len(nodes)))
    plan = pdp.PdpRoutePlan("geometry", locations, [vehicle], nodes, deliveries)
    plan.rebuild_unassigned_pool()
    return plan


def _cost(plan, name="enclosing_circle_radius_cost"):
    return sum(pdp.constraint_costs(plan)[name]["costs"])


def test_depot_radius_is_distinct_and_weight_exponent_are_manual():
    plan = _plan([(0.0, 1.0), (0.0, 1.001)], max_route_radius=1.0)
    radius = EARTH_RADIUS * math.radians(0.0005)
    assert _cost(plan) == pytest.approx(radius)
    assert _cost(plan, "max_route_radius_cost") > 100_000

    raw = pdp.constraint_costs(plan)
    shaped = score(raw, [EnclosingCircleRadiusCost(weight=3, exponent=2)])
    assert shaped.hard == 0
    assert shaped.soft == pytest.approx(-3 * radius**2)
