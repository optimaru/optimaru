"""Every constraint of `optimaru.vehicle_routing`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.backhaul_order_cost import BackhaulOrderCost
from ._constraints.deadhead_cost import DeadheadCost
from ._constraints.direct_sequence_cost import DirectSequenceCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.driver_consistency_cost import DriverConsistencyCost
from ._constraints.emission_cost import EmissionCost
from ._constraints.enclosing_circle_radius_cost import EnclosingCircleRadiusCost
from ._constraints.fleet_makespan_cost import FleetMakespanCost
from ._constraints.group_contiguity_cost import GroupContiguityCost
from ._constraints.incompatible_visits_cost import IncompatibleVisitsCost
from ._constraints.last_in_first_out_cost import LastInFirstOutCost
from ._constraints.latency_cost import LatencyCost
from ._constraints.load_distance_cost import LoadDistanceCost
from ._constraints.max_continuous_driving_cost import MaxContinuousDrivingCost
from ._constraints.max_continuous_work_cost import MaxContinuousWorkCost
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.max_route_distance_cost import MaxRouteDistanceCost
from ._constraints.max_route_duration_cost import MaxRouteDurationCost
from ._constraints.max_route_radius_cost import MaxRouteRadiusCost
from ._constraints.max_stops_cost import MaxStopsCost
from ._constraints.max_time_in_vehicle_cost import MaxTimeInVehicleCost
from ._constraints.max_travel_time_cost import MaxTravelTimeCost
from ._constraints.max_vehicles_used_cost import MaxVehiclesUsedCost
from ._constraints.max_visits_per_type_cost import MaxVisitsPerTypeCost
from ._constraints.max_waiting_time_cost import MaxWaitingTimeCost
from ._constraints.min_capacity_utilization_cost import MinCapacityUtilizationCost
from ._constraints.min_route_duration_cost import MinRouteDurationCost
from ._constraints.min_stops_cost import MinStopsCost
from ._constraints.planned_arrival_deviation_cost import PlannedArrivalDeviationCost
from ._constraints.profile_forbidden_visit_cost import ProfileForbiddenVisitCost
from ._constraints.profile_preferred_visit_cost import ProfilePreferredVisitCost
from ._constraints.required_companion_cost import RequiredCompanionCost
from ._constraints.route_compactness_cost import RouteCompactnessCost
from ._constraints.route_duration_cost import RouteDurationCost
from ._constraints.soft_deadline_cost import SoftDeadlineCost
from ._constraints.synchronized_arrival_cost import SynchronizedArrivalCost
from ._constraints.territory_cost import TerritoryCost
from ._constraints.travel_distance_cost import TravelDistanceCost
from ._constraints.travel_time_cost import TravelTimeCost
from ._constraints.unassigned_visits_cost import UnassignedVisitsCost
from ._constraints.vehicle_break_cost import VehicleBreakCost
from ._constraints.vehicle_capacities_cost import VehicleCapacitiesCost
from ._constraints.vehicle_capacity_cost import VehicleCapacityCost
from ._constraints.vehicle_fixed_cost import VehicleFixedCost
from ._constraints.vehicle_max_end_time_cost import VehicleMaxEndTimeCost
from ._constraints.vehicle_overtime_cost import VehicleOvertimeCost
from ._constraints.visit_group_cost import VisitGroupCost
from ._constraints.visit_order_cost import VisitOrderCost
from ._constraints.visit_position_cost import VisitPositionCost
from ._constraints.visit_time_gap_cost import VisitTimeGapCost
from ._constraints.visit_vehicle_cost import VisitVehicleCost
from ._constraints.waiting_time_cost import WaitingTimeCost
from ._constraints.workload_balance_cost import WorkloadBalanceCost
from ._constraints.zone_switch_cost import ZoneSwitchCost

__all__ = [
    "BackhaulOrderCost",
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
    "fleet_makespan_cost",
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

backhaul_order_cost = BackhaulOrderCost()
deadhead_cost = DeadheadCost()
direct_sequence_cost = DirectSequenceCost()
disruption_cost = DisruptionCost()
driver_consistency_cost = DriverConsistencyCost()
emission_cost = EmissionCost()
enclosing_circle_radius_cost = EnclosingCircleRadiusCost()
fleet_makespan_cost = FleetMakespanCost()
group_contiguity_cost = GroupContiguityCost()
incompatible_visits_cost = IncompatibleVisitsCost()
last_in_first_out_cost = LastInFirstOutCost()
latency_cost = LatencyCost()
load_distance_cost = LoadDistanceCost()
max_continuous_driving_cost = MaxContinuousDrivingCost()
max_continuous_work_cost = MaxContinuousWorkCost()
max_end_time_cost = MaxEndTimeCost()
max_route_distance_cost = MaxRouteDistanceCost()
max_route_duration_cost = MaxRouteDurationCost()
max_route_radius_cost = MaxRouteRadiusCost()
max_stops_cost = MaxStopsCost()
max_time_in_vehicle_cost = MaxTimeInVehicleCost()
max_travel_time_cost = MaxTravelTimeCost()
max_vehicles_used_cost = MaxVehiclesUsedCost()
max_visits_per_type_cost = MaxVisitsPerTypeCost()
max_waiting_time_cost = MaxWaitingTimeCost()
min_capacity_utilization_cost = MinCapacityUtilizationCost()
min_route_duration_cost = MinRouteDurationCost()
min_stops_cost = MinStopsCost()
planned_arrival_deviation_cost = PlannedArrivalDeviationCost()
profile_forbidden_visit_cost = ProfileForbiddenVisitCost()
profile_preferred_visit_cost = ProfilePreferredVisitCost()
required_companion_cost = RequiredCompanionCost()
route_compactness_cost = RouteCompactnessCost()
route_duration_cost = RouteDurationCost()
soft_deadline_cost = SoftDeadlineCost()
synchronized_arrival_cost = SynchronizedArrivalCost()
territory_cost = TerritoryCost()
travel_distance_cost = TravelDistanceCost()
travel_time_cost = TravelTimeCost()
unassigned_visits_cost = UnassignedVisitsCost()
vehicle_break_cost = VehicleBreakCost()
vehicle_capacities_cost = VehicleCapacitiesCost()
vehicle_capacity_cost = VehicleCapacityCost()
vehicle_fixed_cost = VehicleFixedCost()
vehicle_max_end_time_cost = VehicleMaxEndTimeCost()
vehicle_overtime_cost = VehicleOvertimeCost()
visit_group_cost = VisitGroupCost()
visit_order_cost = VisitOrderCost()
visit_position_cost = VisitPositionCost()
visit_time_gap_cost = VisitTimeGapCost()
visit_vehicle_cost = VisitVehicleCost()
waiting_time_cost = WaitingTimeCost()
workload_balance_cost = WorkloadBalanceCost()
zone_switch_cost = ZoneSwitchCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
