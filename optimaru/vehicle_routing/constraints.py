"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `vrp.solve(plan)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.vehicle_routing as vrp
    from optimaru.vehicle_routing.constraints import (
        TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost, get_constraints,
    )

    vrp.solve(plan, constraints=get_constraints())      # the defaults
    vrp.solve(plan, constraints=[                       # picked
        VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`vrp.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a ``weight`` is in units
of the level in effect. A unit is a vehicle, an idle one included; UnassignedVisitsCost and VisitGroupCost have
one total. VehicleCapacitiesCost and VehicleBreakCost evaluate only the vehicles that list capacities or breaks.
A vehicle limit costs nothing while its parameter is 0. TravelDistanceCost, EnclosingCircleRadiusCost,
RouteDurationCost and LatencyCost have weight 0 by default.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Travel time,
plus the cube of every second beyond two hours of driving per vehicle::

    vrp.solve(plan, constraints=[
        VehicleCapacityCost(),
        UnassignedVisitsCost(),
        TravelTimeCost(),
        TravelTimeCost(weight=1e-9, exponent=3, offset=7200),
    ])

``vrp.constraint_costs(plan, picks)`` has the second pick under ``"travel_time_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select, with_always_on
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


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
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `vrp.constraint_costs(plan)` returns. Fetch it once and rescore it with other weights::

        raw = vrp.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])
        score(raw, [TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)])

    The result equals the engine's: each vehicle contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per unit. Only the listed constraints are scored (None = the defaults), plus the
    always-on ``profile_forbidden_visit_cost`` when ``costs`` has one more instance of it than the picks.
    Unknown names raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per
    unit.
    """
    return score_costs(costs, with_always_on(get_constraints(constraints), costs, ProfileForbiddenVisitCost))
