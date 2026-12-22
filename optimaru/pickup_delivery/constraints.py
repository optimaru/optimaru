"""Constraint assembly specs — an API for picking the cost function declaratively.

`Solver(cfg).solve(plan)` scores a plan on the default constraints; a constraint about a
vehicle limit, a pinned stop, a required vehicle, a group or a profile's request lists
costs 0 while the plan sets none. Travel distance, route duration, latency, the
enclosing-circle radius and the squared order age are opt-in objectives with default
weight 0. With this module you pick constraints, change weights, change levels, shape the
cost, and pass the list to `solve_with_constraints`.

A constraint list reads one way: one class call per constraint::

    import optimaru.pickup_delivery as pdp
    from optimaru.pickup_delivery.constraints import (
        PairedRequestCost, TravelTimeCost, UnassignedRequestsCost, VehicleCapacityCost,
        get_constraints,
    )

    solver = pdp.Solver(cfg)
    solver.solve_with_constraints(plan, get_constraints())      # the defaults as-is
    solver.solve_with_constraints(plan, [                       # picked
        VehicleCapacityCost(), PairedRequestCost(), UnassignedRequestsCost(),
        TravelTimeCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``vehicle_capacity_cost``
is ``VehicleCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the C++ component default (``pdp.constraint_info()``
               lists them).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels. ``UnassignedRequestsCost`` is the one
               **medium** constraint (folded into the engine's soft level as
               ``medium * 10^9``): ``level="hard"`` charges one hard unit per
               minute, ``level="soft"`` one soft unit per minute, and a
               ``weight`` is in units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per vehicle for the route constraints and on the total
               for the four request-level (global) ones. 2.0 = squared, so
               concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a vehicle below the offset — an idle
               one (cost 0) included — lowers the penalty. The unassigned pool is
               no vehicle: a route constraint never charges it, except
               ``RequiredVehicleCost`` and ``SquaredOrderAgeCost``, which price
               the requests waiting there and so count the pool as a unit. With
               an offset it is refused on hard (``VehicleCapacityCost`` by
               default), because hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. Travel time plus the square of every second
beyond two hours of driving per vehicle::

    solver.solve_with_constraints(plan, [
        *get_constraints(),
        TravelTimeCost(weight=0.001, exponent=2, offset=7200),
    ])

``pdp.constraint_costs(plan, picks)`` keys the second pick ``"travel_time_cost#2"``.

The three coupling constraints (`paired_request_cost`, `same_vehicle_cost`,
`pickup_before_dropoff_cost`) are cut so they never overlap — each situation is
valued by exactly one term.

Names (`name`) are the C++ component names in snake_case
(``VehicleCapacityCost`` -> ``vehicle_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`pdp.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

`parallel_solver_count` applies with a list too: every start scores on its own copy
of the picks (in C++, only the `Solver::solve` overload that takes one caller-owned
calculator stays a single start). The request-level move/ruin operators read
the plan, not the calculator, so they still run. They only propose placements that keep
the plan's time windows, capacity and vehicle limits, whatever level a selection scores
those on: with one of them soft or left out, the engine's stop moves are what try plans
that break it.
"""

from .._constraint import (
    Constraint,
    Level,
    Score,
    adopt_spec_classes,
    score_costs,
    select,
    with_always_on,
)
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import ListDisruption as ListDisruption
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.vehicle_capacity_cost import VehicleCapacityCost
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.travel_time_cost import TravelTimeCost
from ._constraints.travel_distance_cost import TravelDistanceCost
from ._constraints.max_travel_time_cost import MaxTravelTimeCost
from ._constraints.max_route_duration_cost import MaxRouteDurationCost
from ._constraints.vehicle_max_end_time_cost import VehicleMaxEndTimeCost
from ._constraints.max_stops_cost import MaxStopsCost
from ._constraints.max_route_radius_cost import MaxRouteRadiusCost
from ._constraints.enclosing_circle_radius_cost import EnclosingCircleRadiusCost
from ._constraints.min_capacity_utilization_cost import MinCapacityUtilizationCost
from ._constraints.route_duration_cost import RouteDurationCost
from ._constraints.latency_cost import LatencyCost
from ._constraints.squared_order_age_cost import SquaredOrderAgeCost
from ._constraints.vehicle_fixed_cost import VehicleFixedCost
from ._constraints.pinned_stops_cost import PinnedStopsCost
from ._constraints.required_vehicle_cost import RequiredVehicleCost
from ._constraints.profile_forbidden_request_cost import ProfileForbiddenRequestCost
from ._constraints.profile_preferred_request_cost import ProfilePreferredRequestCost
from ._constraints.paired_request_cost import PairedRequestCost
from ._constraints.same_vehicle_cost import SameVehicleCost
from ._constraints.pickup_before_dropoff_cost import PickupBeforeDropoffCost
from ._constraints.request_group_cost import RequestGroupCost
from ._constraints.unassigned_requests_cost import UnassignedRequestsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.max_ride_time_cost import MaxRideTimeCost
from ._constraints.last_in_first_out_cost import LastInFirstOutCost
from ._constraints.incompatible_requests_cost import IncompatibleRequestsCost
from ._constraints.workload_balance_cost import WorkloadBalanceCost
from ._constraints.max_waiting_time_cost import MaxWaitingTimeCost
from ._constraints.vehicle_overtime_cost import VehicleOvertimeCost
from ._constraints.emission_cost import EmissionCost
from ._constraints.territory_cost import TerritoryCost
from ._constraints.separate_vehicle_requests_cost import SeparateVehicleRequestsCost
from ._constraints.direct_shipment_cost import DirectShipmentCost
from ._constraints.first_in_first_out_cost import FirstInFirstOutCost
from ._constraints.soft_deadline_cost import SoftDeadlineCost
from ._constraints.max_route_distance_cost import MaxRouteDistanceCost
from ._constraints.max_continuous_driving_cost import MaxContinuousDrivingCost
from ._constraints.driver_consistency_cost import DriverConsistencyCost
from ._constraints.min_stops_cost import MinStopsCost
from ._constraints.waiting_time_cost import WaitingTimeCost
from ._constraints.request_vehicle_cost import RequestVehicleCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DirectShipmentCost",
    "DisruptionCost",
    "DriverConsistencyCost",
    "EmissionCost",
    "EnclosingCircleRadiusCost",
    "FirstInFirstOutCost",
    "IncompatibleRequestsCost",
    "LastInFirstOutCost",
    "LatencyCost",
    "Level",
    "MaxContinuousDrivingCost",
    "MaxEndTimeCost",
    "MaxRideTimeCost",
    "MaxRouteDistanceCost",
    "MaxRouteDurationCost",
    "MaxRouteRadiusCost",
    "MaxStopsCost",
    "MaxTravelTimeCost",
    "MaxWaitingTimeCost",
    "MinCapacityUtilizationCost",
    "MinStopsCost",
    "PairedRequestCost",
    "PickupBeforeDropoffCost",
    "PinnedStopsCost",
    "ProfileForbiddenRequestCost",
    "ProfilePreferredRequestCost",
    "RequestGroupCost",
    "RequestVehicleCost",
    "RequiredVehicleCost",
    "RouteDurationCost",
    "SameVehicleCost",
    "Score",
    "SeparateVehicleRequestsCost",
    "SoftDeadlineCost",
    "SquaredOrderAgeCost",
    "TerritoryCost",
    "TravelDistanceCost",
    "TravelTimeCost",
    "UnassignedRequestsCost",
    "VehicleCapacityCost",
    "VehicleFixedCost",
    "VehicleMaxEndTimeCost",
    "VehicleOvertimeCost",
    "WaitingTimeCost",
    "WorkloadBalanceCost",
    "direct_shipment_cost",
    "disruption_cost",
    "driver_consistency_cost",
    "emission_cost",
    "enclosing_circle_radius_cost",
    "enterprise_constraints",
    "first_in_first_out_cost",
    "get_constraints",
    "incompatible_requests_cost",
    "last_in_first_out_cost",
    "latency_cost",
    "max_continuous_driving_cost",
    "max_end_time_cost",
    "max_ride_time_cost",
    "max_route_distance_cost",
    "max_route_duration_cost",
    "max_route_radius_cost",
    "max_stops_cost",
    "max_travel_time_cost",
    "max_waiting_time_cost",
    "min_capacity_utilization_cost",
    "min_stops_cost",
    "paired_request_cost",
    "pickup_before_dropoff_cost",
    "pinned_stops_cost",
    "profile_forbidden_request_cost",
    "profile_preferred_request_cost",
    "request_group_cost",
    "request_vehicle_cost",
    "required_vehicle_cost",
    "route_duration_cost",
    "same_vehicle_cost",
    "score",
    "separate_vehicle_requests_cost",
    "soft_deadline_cost",
    "squared_order_age_cost",
    "territory_cost",
    "travel_distance_cost",
    "travel_time_cost",
    "unassigned_requests_cost",
    "vehicle_capacity_cost",
    "vehicle_fixed_cost",
    "vehicle_max_end_time_cost",
    "vehicle_overtime_cost",
    "waiting_time_cost",
    "workload_balance_cost",
]


#: Ready-made default instances (``vehicle_capacity_cost`` is ``VehicleCapacityCost()``).
vehicle_capacity_cost = VehicleCapacityCost()
max_end_time_cost = MaxEndTimeCost()
travel_time_cost = TravelTimeCost()
travel_distance_cost = TravelDistanceCost()
max_travel_time_cost = MaxTravelTimeCost()
max_route_duration_cost = MaxRouteDurationCost()
vehicle_max_end_time_cost = VehicleMaxEndTimeCost()
max_stops_cost = MaxStopsCost()
max_route_radius_cost = MaxRouteRadiusCost()
enclosing_circle_radius_cost = EnclosingCircleRadiusCost()
min_capacity_utilization_cost = MinCapacityUtilizationCost()
route_duration_cost = RouteDurationCost()
latency_cost = LatencyCost()
squared_order_age_cost = SquaredOrderAgeCost()
vehicle_fixed_cost = VehicleFixedCost()
pinned_stops_cost = PinnedStopsCost()
required_vehicle_cost = RequiredVehicleCost()
profile_forbidden_request_cost = ProfileForbiddenRequestCost()
profile_preferred_request_cost = ProfilePreferredRequestCost()
paired_request_cost = PairedRequestCost()
same_vehicle_cost = SameVehicleCost()
pickup_before_dropoff_cost = PickupBeforeDropoffCost()
request_group_cost = RequestGroupCost()
unassigned_requests_cost = UnassignedRequestsCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints, then the five globals).
_DEFAULTS = (
    vehicle_capacity_cost,
    max_end_time_cost,
    travel_time_cost,
    travel_distance_cost,
    max_travel_time_cost,
    max_route_duration_cost,
    vehicle_max_end_time_cost,
    max_stops_cost,
    max_route_radius_cost,
    enclosing_circle_radius_cost,
    min_capacity_utilization_cost,
    route_duration_cost,
    latency_cost,
    squared_order_age_cost,
    vehicle_fixed_cost,
    pinned_stops_cost,
    required_vehicle_cost,
    profile_forbidden_request_cost,
    profile_preferred_request_cost,
    paired_request_cost,
    same_vehicle_cost,
    pickup_before_dropoff_cost,
    request_group_cost,
    unassigned_requests_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


max_ride_time_cost = MaxRideTimeCost()
last_in_first_out_cost = LastInFirstOutCost()
incompatible_requests_cost = IncompatibleRequestsCost()
workload_balance_cost = WorkloadBalanceCost()
max_waiting_time_cost = MaxWaitingTimeCost()
vehicle_overtime_cost = VehicleOvertimeCost()
emission_cost = EmissionCost()
territory_cost = TerritoryCost()
separate_vehicle_requests_cost = SeparateVehicleRequestsCost()
direct_shipment_cost = DirectShipmentCost()
first_in_first_out_cost = FirstInFirstOutCost()
soft_deadline_cost = SoftDeadlineCost()
max_route_distance_cost = MaxRouteDistanceCost()
max_continuous_driving_cost = MaxContinuousDrivingCost()
driver_consistency_cost = DriverConsistencyCost()
min_stops_cost = MinStopsCost()
waiting_time_cost = WaitingTimeCost()
request_vehicle_cost = RequestVehicleCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, every registered constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([VehicleCapacityCost(), UnassignedRequestsCost(), TravelTimeCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (pass
    None for the defaults); a constraint named several times is scored once per
    pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `pdp.constraint_costs(plan)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = pdp.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [VehicleCapacityCost(), UnassignedRequestsCost(), TravelTimeCost(weight=10)])
        score(raw, [TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)])

    No solver and no search are involved. The arithmetic matches the engine —
    each evaluated unit (a vehicle, the pool too for the two constraints that
    price it; a global's total) contributes ``weight * shape(cost, exponent,
    offset, clip)`` and hard contributions are **rounded per unit** before
    summing (the same order as the engine's applyRaw; rounding the total
    afterwards gives different values). A second pick of a constraint reads the
    same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints` — and ``profile_forbidden_request_cost`` at
    its defaults besides when ``costs`` holds one more instance of it than the
    picks (`with_always_on`): every solve scores it hard on a plan with forbidden
    requests, and `pdp.constraint_costs` reports that instance. Unknown names
    raise ValueError.

    The returned value is the **engine-level** (hard, soft): the medium level
    (``unassigned_requests_cost``) is folded into soft as ``medium * 10^9``, the
    ``medium_fold`` every entry of ``costs`` carries. To compare with the split
    levels of `plan.score`, fold the same way first.
    """
    return score_costs(costs, with_always_on(get_constraints(constraints), costs, ProfileForbiddenRequestCost))
