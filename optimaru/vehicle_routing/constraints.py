"""Constraint assembly specs — an API for picking the cost function declaratively.

`Solver(cfg).solve(plan)` scores on the default constraints, the list `get_constraints()`
returns; the per-vehicle route-policy constraints cost 0 while their parameter is 0. The
travel distance, enclosing-circle radius, route duration and latency are opt-in
objectives with default weight 0.
This module picks the constraints instead: pick constraints, change weights, change
levels, shape the cost, and pass the list to `solve_with_constraints`.

A constraint list reads one way: one class call per constraint::

    import optimaru.vehicle_routing as vrp
    from optimaru.vehicle_routing.constraints import (
        TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost, get_constraints,
    )

    solver = vrp.Solver(cfg)
    solver.solve_with_constraints(plan, get_constraints())      # the defaults as-is
    solver.solve_with_constraints(plan, [                       # picked
        VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``vehicle_capacity_cost``
is ``VehicleCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the C++ component default (``vrp.constraint_info()``
               lists them).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels. ``UnassignedVisitsCost`` is the one
               **medium** constraint (folded into the engine's soft level as
               ``medium * 10^9``): ``level="hard"`` charges one hard unit per
               penalty minute, ``level="soft"`` one soft unit per penalty minute,
               and a ``weight`` is in units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per vehicle for the route constraints and on the total
               for the global ``UnassignedVisitsCost``. 2.0 = squared, so
               concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a vehicle below the offset — an idle
               one (cost 0) included — lowers the penalty. The unassigned pool is
               no vehicle: a route constraint never charges it. With an offset it
               is refused on hard (``VehicleCapacityCost`` by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. Travel time plus the cube of every second beyond
two hours of driving per vehicle::

    solver.solve_with_constraints(plan, [
        VehicleCapacityCost(),
        UnassignedVisitsCost(),
        TravelTimeCost(),
        TravelTimeCost(weight=1e-9, exponent=3, offset=7200),
    ])

``vrp.constraint_costs(plan, picks)`` keys the second pick ``"travel_time_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``VehicleCapacityCost`` -> ``vehicle_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`vrp.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

`parallel_solver_count` applies to every solve: every start scores on its own copy
of the constraints (in C++, only the `Solver::solve` overload that takes one caller-owned
calculator stays a single start). Details are in the comments of `cpp/vrp/solver.hpp`.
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
from ._constraints.vehicle_capacities_cost import VehicleCapacitiesCost
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.vehicle_break_cost import VehicleBreakCost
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
from ._constraints.vehicle_fixed_cost import VehicleFixedCost
from ._constraints.visit_order_cost import VisitOrderCost
from ._constraints.backhaul_order_cost import BackhaulOrderCost
from ._constraints.visit_group_cost import VisitGroupCost
from ._constraints.profile_forbidden_visit_cost import ProfileForbiddenVisitCost
from ._constraints.profile_preferred_visit_cost import ProfilePreferredVisitCost
from ._constraints.unassigned_visits_cost import UnassignedVisitsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.workload_balance_cost import WorkloadBalanceCost
from ._constraints.incompatible_visits_cost import IncompatibleVisitsCost
from ._constraints.max_route_distance_cost import MaxRouteDistanceCost
from ._constraints.max_continuous_driving_cost import MaxContinuousDrivingCost
from ._constraints.territory_cost import TerritoryCost
from ._constraints.driver_consistency_cost import DriverConsistencyCost
from ._constraints.soft_deadline_cost import SoftDeadlineCost
from ._constraints.max_waiting_time_cost import MaxWaitingTimeCost
from ._constraints.vehicle_overtime_cost import VehicleOvertimeCost
from ._constraints.emission_cost import EmissionCost
from ._constraints.route_compactness_cost import RouteCompactnessCost
from ._constraints.last_in_first_out_cost import LastInFirstOutCost
from ._constraints.visit_time_gap_cost import VisitTimeGapCost
from ._constraints.visit_position_cost import VisitPositionCost
from ._constraints.visit_vehicle_cost import VisitVehicleCost
from ._constraints.direct_sequence_cost import DirectSequenceCost
from ._constraints.synchronized_arrival_cost import SynchronizedArrivalCost
from ._constraints.min_stops_cost import MinStopsCost
from ._constraints.group_contiguity_cost import GroupContiguityCost
from ._constraints.zone_switch_cost import ZoneSwitchCost
from ._constraints.waiting_time_cost import WaitingTimeCost
from ._constraints.max_continuous_work_cost import MaxContinuousWorkCost
from ._constraints.max_time_in_vehicle_cost import MaxTimeInVehicleCost
from ._constraints.planned_arrival_deviation_cost import PlannedArrivalDeviationCost
from ._constraints.min_route_duration_cost import MinRouteDurationCost
from ._constraints.max_visits_per_type_cost import MaxVisitsPerTypeCost
from ._constraints.required_companion_cost import RequiredCompanionCost
from ._constraints.load_distance_cost import LoadDistanceCost
from ._constraints.deadhead_cost import DeadheadCost
from ._constraints.max_vehicles_used_cost import MaxVehiclesUsedCost
from ._constraints.fleet_makespan_cost import FleetMakespanCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "BackhaulOrderCost",
    "Constraint",
    "DeadheadCost",
    "DirectSequenceCost",
    "DisruptionCost",
    "DriverConsistencyCost",
    "EmissionCost",
    "EnclosingCircleRadiusCost",
    "FleetMakespanCost",
    "GroupContiguityCost",
    "IncompatibleVisitsCost",
    "LastInFirstOutCost",
    "LatencyCost",
    "Level",
    "LoadDistanceCost",
    "MaxContinuousDrivingCost",
    "MaxContinuousWorkCost",
    "MaxEndTimeCost",
    "MaxRouteDistanceCost",
    "MaxRouteDurationCost",
    "MaxRouteRadiusCost",
    "MaxStopsCost",
    "MaxTimeInVehicleCost",
    "MaxTravelTimeCost",
    "MaxVehiclesUsedCost",
    "MaxVisitsPerTypeCost",
    "MaxWaitingTimeCost",
    "MinCapacityUtilizationCost",
    "MinRouteDurationCost",
    "MinStopsCost",
    "PlannedArrivalDeviationCost",
    "ProfileForbiddenVisitCost",
    "ProfilePreferredVisitCost",
    "RequiredCompanionCost",
    "RouteCompactnessCost",
    "RouteDurationCost",
    "Score",
    "SoftDeadlineCost",
    "SynchronizedArrivalCost",
    "TerritoryCost",
    "TravelDistanceCost",
    "TravelTimeCost",
    "UnassignedVisitsCost",
    "VehicleBreakCost",
    "VehicleCapacitiesCost",
    "VehicleCapacityCost",
    "VehicleFixedCost",
    "VehicleMaxEndTimeCost",
    "VehicleOvertimeCost",
    "VisitGroupCost",
    "VisitOrderCost",
    "VisitPositionCost",
    "VisitTimeGapCost",
    "VisitVehicleCost",
    "WaitingTimeCost",
    "WorkloadBalanceCost",
    "ZoneSwitchCost",
    "backhaul_order_cost",
    "deadhead_cost",
    "direct_sequence_cost",
    "disruption_cost",
    "driver_consistency_cost",
    "emission_cost",
    "enclosing_circle_radius_cost",
    "enterprise_constraints",
    "fleet_makespan_cost",
    "get_constraints",
    "group_contiguity_cost",
    "incompatible_visits_cost",
    "last_in_first_out_cost",
    "latency_cost",
    "load_distance_cost",
    "max_continuous_driving_cost",
    "max_continuous_work_cost",
    "max_end_time_cost",
    "max_route_distance_cost",
    "max_route_duration_cost",
    "max_route_radius_cost",
    "max_stops_cost",
    "max_time_in_vehicle_cost",
    "max_travel_time_cost",
    "max_vehicles_used_cost",
    "max_visits_per_type_cost",
    "max_waiting_time_cost",
    "min_capacity_utilization_cost",
    "min_route_duration_cost",
    "min_stops_cost",
    "planned_arrival_deviation_cost",
    "profile_forbidden_visit_cost",
    "profile_preferred_visit_cost",
    "required_companion_cost",
    "route_compactness_cost",
    "route_duration_cost",
    "score",
    "soft_deadline_cost",
    "synchronized_arrival_cost",
    "territory_cost",
    "travel_distance_cost",
    "travel_time_cost",
    "unassigned_visits_cost",
    "vehicle_break_cost",
    "vehicle_capacities_cost",
    "vehicle_capacity_cost",
    "vehicle_fixed_cost",
    "vehicle_max_end_time_cost",
    "vehicle_overtime_cost",
    "visit_group_cost",
    "visit_order_cost",
    "visit_position_cost",
    "visit_time_gap_cost",
    "visit_vehicle_cost",
    "waiting_time_cost",
    "workload_balance_cost",
    "zone_switch_cost",
]


#: Ready-made default instances (``vehicle_capacity_cost`` is ``VehicleCapacityCost()``).
vehicle_capacity_cost = VehicleCapacityCost()
vehicle_capacities_cost = VehicleCapacitiesCost()
max_end_time_cost = MaxEndTimeCost()
vehicle_break_cost = VehicleBreakCost()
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
vehicle_fixed_cost = VehicleFixedCost()
visit_order_cost = VisitOrderCost()
backhaul_order_cost = BackhaulOrderCost()
visit_group_cost = VisitGroupCost()
profile_forbidden_visit_cost = ProfileForbiddenVisitCost()
profile_preferred_visit_cost = ProfilePreferredVisitCost()
unassigned_visits_cost = UnassignedVisitsCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints, then the two globals).
_DEFAULTS = (
    vehicle_capacity_cost,
    vehicle_capacities_cost,
    max_end_time_cost,
    vehicle_break_cost,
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
    vehicle_fixed_cost,
    visit_order_cost,
    backhaul_order_cost,
    profile_forbidden_visit_cost,
    profile_preferred_visit_cost,
    visit_group_cost,
    unassigned_visits_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


workload_balance_cost = WorkloadBalanceCost()
incompatible_visits_cost = IncompatibleVisitsCost()
max_route_distance_cost = MaxRouteDistanceCost()
max_continuous_driving_cost = MaxContinuousDrivingCost()
territory_cost = TerritoryCost()
driver_consistency_cost = DriverConsistencyCost()
soft_deadline_cost = SoftDeadlineCost()
max_waiting_time_cost = MaxWaitingTimeCost()
vehicle_overtime_cost = VehicleOvertimeCost()
emission_cost = EmissionCost()
route_compactness_cost = RouteCompactnessCost()
last_in_first_out_cost = LastInFirstOutCost()
visit_time_gap_cost = VisitTimeGapCost()
visit_position_cost = VisitPositionCost()
visit_vehicle_cost = VisitVehicleCost()
direct_sequence_cost = DirectSequenceCost()
synchronized_arrival_cost = SynchronizedArrivalCost()
min_stops_cost = MinStopsCost()
group_contiguity_cost = GroupContiguityCost()
zone_switch_cost = ZoneSwitchCost()
waiting_time_cost = WaitingTimeCost()
max_continuous_work_cost = MaxContinuousWorkCost()
max_time_in_vehicle_cost = MaxTimeInVehicleCost()
planned_arrival_deviation_cost = PlannedArrivalDeviationCost()
min_route_duration_cost = MinRouteDurationCost()
max_visits_per_type_cost = MaxVisitsPerTypeCost()
required_companion_cost = RequiredCompanionCost()
load_distance_cost = LoadDistanceCost()
deadhead_cost = DeadheadCost()
max_vehicles_used_cost = MaxVehiclesUsedCost()
fleet_makespan_cost = FleetMakespanCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, every registered constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (pass
    None for the defaults); a constraint named several times is scored once per
    pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `vrp.constraint_costs(plan)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = vrp.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])
        score(raw, [TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)])

    No solver and no search are involved. The arithmetic matches the engine —
    each evaluated unit (a vehicle; the global's total) contributes ``weight *
    shape(cost, exponent, offset, clip)`` and hard contributions are **rounded
    per unit** before summing (the same order as the engine's applyRaw;
    rounding the total afterwards gives different values). A second pick of a
    constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints` — and ``profile_forbidden_visit_cost`` at its
    defaults besides when ``costs`` holds one more instance of it than the picks
    (`with_always_on`): every solve scores it hard on a plan with forbidden visits,
    and `vrp.constraint_costs` reports that instance. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft): the medium level
    (``unassigned_visits_cost``) is folded into soft as ``medium * 10^9``, the
    ``medium_fold`` every entry of ``costs`` carries. To compare with the split
    levels of `plan.score`, fold the same way first.
    """
    return score_costs(costs, with_always_on(get_constraints(constraints), costs, ProfileForbiddenVisitCost))
