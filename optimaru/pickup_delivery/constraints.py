"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `pdp.solve(plan)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.pickup_delivery as pdp
    from optimaru.pickup_delivery.constraints import (
        PairedRequestCost, TravelTimeCost, UnassignedRequestsCost, VehicleCapacityCost,
        get_constraints,
    )

    pdp.solve(plan, constraints=get_constraints())      # the defaults
    pdp.solve(plan, constraints=[                       # picked
        VehicleCapacityCost(), PairedRequestCost(), UnassignedRequestsCost(),
        TravelTimeCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`pdp.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a ``weight`` is in units
of the level in effect. A unit is a vehicle, an idle one included; RequiredVehicleCost and SquaredOrderAgeCost
also evaluate the unassigned requests as one more unit. PairedRequestCost, SameVehicleCost,
PickupBeforeDropoffCost, RequestGroupCost and UnassignedRequestsCost have one total; the first three never count
the same request twice. A constraint on an input the plan does not set costs nothing. TravelDistanceCost,
EnclosingCircleRadiusCost, RouteDurationCost, LatencyCost and SquaredOrderAgeCost have weight 0 by default.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Travel time,
plus the square of every second beyond two hours of driving per vehicle::

    pdp.solve(plan, constraints=[
        *get_constraints(),
        TravelTimeCost(weight=0.001, exponent=2, offset=7200),
    ])

``pdp.constraint_costs(plan, picks)`` has the second pick under ``"travel_time_cost#2"``.

The moves of whole requests always keep the plan's time windows, capacity and vehicle limits, whatever level
these are scored on. With one of them soft or left out, only the moves of single stops try plans that break it.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select, with_always_on
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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

# The default set, in list_constraints() order (unit constraints, then the globals).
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


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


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
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([VehicleCapacityCost(), UnassignedRequestsCost(), TravelTimeCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `pdp.constraint_costs(plan)` returns. Fetch it once and rescore it with other weights::

        raw = pdp.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [VehicleCapacityCost(), UnassignedRequestsCost(), TravelTimeCost(weight=10)])
        score(raw, [TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults), plus the
    always-on ``profile_forbidden_request_cost`` when ``costs`` has one more instance of it than the picks.
    Unknown names raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per
    unit.
    """
    return score_costs(costs, with_always_on(get_constraints(constraints), costs, ProfileForbiddenRequestCost))
