"""Every constraint of `optimaru.pickup_delivery`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.direct_shipment_cost import DirectShipmentCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.driver_consistency_cost import DriverConsistencyCost
from ._constraints.emission_cost import EmissionCost
from ._constraints.enclosing_circle_radius_cost import EnclosingCircleRadiusCost
from ._constraints.first_in_first_out_cost import FirstInFirstOutCost
from ._constraints.incompatible_requests_cost import IncompatibleRequestsCost
from ._constraints.last_in_first_out_cost import LastInFirstOutCost
from ._constraints.latency_cost import LatencyCost
from ._constraints.max_continuous_driving_cost import MaxContinuousDrivingCost
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.max_ride_time_cost import MaxRideTimeCost
from ._constraints.max_route_distance_cost import MaxRouteDistanceCost
from ._constraints.max_route_duration_cost import MaxRouteDurationCost
from ._constraints.max_route_radius_cost import MaxRouteRadiusCost
from ._constraints.max_stops_cost import MaxStopsCost
from ._constraints.max_travel_time_cost import MaxTravelTimeCost
from ._constraints.max_waiting_time_cost import MaxWaitingTimeCost
from ._constraints.min_capacity_utilization_cost import MinCapacityUtilizationCost
from ._constraints.min_stops_cost import MinStopsCost
from ._constraints.paired_request_cost import PairedRequestCost
from ._constraints.pickup_before_dropoff_cost import PickupBeforeDropoffCost
from ._constraints.pinned_stops_cost import PinnedStopsCost
from ._constraints.profile_forbidden_request_cost import ProfileForbiddenRequestCost
from ._constraints.profile_preferred_request_cost import ProfilePreferredRequestCost
from ._constraints.request_group_cost import RequestGroupCost
from ._constraints.request_vehicle_cost import RequestVehicleCost
from ._constraints.required_vehicle_cost import RequiredVehicleCost
from ._constraints.route_duration_cost import RouteDurationCost
from ._constraints.same_vehicle_cost import SameVehicleCost
from ._constraints.separate_vehicle_requests_cost import SeparateVehicleRequestsCost
from ._constraints.soft_deadline_cost import SoftDeadlineCost
from ._constraints.squared_order_age_cost import SquaredOrderAgeCost
from ._constraints.territory_cost import TerritoryCost
from ._constraints.travel_distance_cost import TravelDistanceCost
from ._constraints.travel_time_cost import TravelTimeCost
from ._constraints.unassigned_requests_cost import UnassignedRequestsCost
from ._constraints.vehicle_capacity_cost import VehicleCapacityCost
from ._constraints.vehicle_fixed_cost import VehicleFixedCost
from ._constraints.vehicle_max_end_time_cost import VehicleMaxEndTimeCost
from ._constraints.vehicle_overtime_cost import VehicleOvertimeCost
from ._constraints.waiting_time_cost import WaitingTimeCost
from ._constraints.workload_balance_cost import WorkloadBalanceCost

__all__ = [
    "DirectShipmentCost",
    "DisruptionCost",
    "DriverConsistencyCost",
    "EmissionCost",
    "EnclosingCircleRadiusCost",
    "FirstInFirstOutCost",
    "IncompatibleRequestsCost",
    "LastInFirstOutCost",
    "LatencyCost",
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
    "first_in_first_out_cost",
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

direct_shipment_cost = DirectShipmentCost()
disruption_cost = DisruptionCost()
driver_consistency_cost = DriverConsistencyCost()
emission_cost = EmissionCost()
enclosing_circle_radius_cost = EnclosingCircleRadiusCost()
first_in_first_out_cost = FirstInFirstOutCost()
incompatible_requests_cost = IncompatibleRequestsCost()
last_in_first_out_cost = LastInFirstOutCost()
latency_cost = LatencyCost()
max_continuous_driving_cost = MaxContinuousDrivingCost()
max_end_time_cost = MaxEndTimeCost()
max_ride_time_cost = MaxRideTimeCost()
max_route_distance_cost = MaxRouteDistanceCost()
max_route_duration_cost = MaxRouteDurationCost()
max_route_radius_cost = MaxRouteRadiusCost()
max_stops_cost = MaxStopsCost()
max_travel_time_cost = MaxTravelTimeCost()
max_waiting_time_cost = MaxWaitingTimeCost()
min_capacity_utilization_cost = MinCapacityUtilizationCost()
min_stops_cost = MinStopsCost()
paired_request_cost = PairedRequestCost()
pickup_before_dropoff_cost = PickupBeforeDropoffCost()
pinned_stops_cost = PinnedStopsCost()
profile_forbidden_request_cost = ProfileForbiddenRequestCost()
profile_preferred_request_cost = ProfilePreferredRequestCost()
request_group_cost = RequestGroupCost()
request_vehicle_cost = RequestVehicleCost()
required_vehicle_cost = RequiredVehicleCost()
route_duration_cost = RouteDurationCost()
same_vehicle_cost = SameVehicleCost()
separate_vehicle_requests_cost = SeparateVehicleRequestsCost()
soft_deadline_cost = SoftDeadlineCost()
squared_order_age_cost = SquaredOrderAgeCost()
territory_cost = TerritoryCost()
travel_distance_cost = TravelDistanceCost()
travel_time_cost = TravelTimeCost()
unassigned_requests_cost = UnassignedRequestsCost()
vehicle_capacity_cost = VehicleCapacityCost()
vehicle_fixed_cost = VehicleFixedCost()
vehicle_max_end_time_cost = VehicleMaxEndTimeCost()
vehicle_overtime_cost = VehicleOvertimeCost()
waiting_time_cost = WaitingTimeCost()
workload_balance_cost = WorkloadBalanceCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
