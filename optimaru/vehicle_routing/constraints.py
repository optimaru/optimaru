"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`Solver(cfg).solve(plan)`) enables the four core constraints and
`vehicle_max_end_time_cost`; the per-vehicle route-policy constraints cost 0 while their
parameter is 0, and the others are not scored there. The
travel distance, enclosing-circle radius, route duration and latency are opt-in
objectives with default weight 0.
This module is the alternative path next to it: pick constraints, change weights, change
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

`parallel_solver_count` applies on the plugin path: every start scores on its own copy
of the picks (in C++, only the `Solver::solve` overload that takes one caller-owned
calculator stays a single start). The driving-time-guided selection does not apply there.
Details are in the comments of `cpp/vrp/solver.hpp`.
"""

from dataclasses import dataclass

from .._constraint import (
    Constraint,
    EnterpriseConstraint,
    Level,
    ListDisruption,
    Score,
    score_costs,
    select,
    with_always_on,
)
from .._constraint import enterprise_constraints as _enterprise_constraints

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


class VehicleCapacityCost(Constraint):
    """Demand loaded beyond what the vehicle can carry. Default: hard, weight 1."""

    name = "vehicle_capacity_cost"
    label_en = "Vehicle capacity"
    label_ko = "차량 용량"
    description_en = (
        "The summed demand of a vehicle's visits above its capacity; when some load is picked up "
        "on the route (`picked_up_at`), the most the vehicle carries at any one point instead. One "
        "unit of cost is one unit of demand over capacity; 0 means no vehicle is overloaded."
    )
    description_ko = (
        "차량이 맡은 방문지의 수요 합이 차량 용량을 넘는 만큼을 더합니다. 경로 중에 싣는 짐이 있으면"
        "(`picked_up_at`) 수요 합 대신 경로 중 한 시점에 가장 많이 실은 양을 봅니다. 용량을 넘은 수요 "
        "1단위가 비용 1이며, 0이면 어떤 차량도 용량을 넘지 않습니다."
    )


class VehicleCapacitiesCost(Constraint):
    """Demand loaded beyond the vehicle's extra capacity dimensions. Default: hard, weight 1.

    ``Vehicle.capacities`` against ``Visit.demands`` (weight, volume, ...), beside the one
    dimension of `VehicleCapacityCost`. Evaluates only the vehicles that list capacities.
    Engine-only (no CP-SAT plugin)."""

    name = "vehicle_capacities_cost"
    label_en = "Vehicle capacities"
    label_ko = "차량 추가 용량"
    description_en = (
        "For each extra capacity dimension of a vehicle (weight, volume, ...), the summed demand "
        "of its visits above that capacity (the most carried at any one point when some load is "
        "picked up on the route), added over the dimensions. One unit of cost is one unit of "
        "demand over a capacity; 0 means no vehicle is overloaded in any dimension."
    )
    description_ko = (
        "차량의 추가 용량 차원(무게, 부피 등)마다 차량이 맡은 방문지의 수요 합(경로 중에 싣는 짐이 "
        "있으면 한 시점에 가장 많이 실은 양)이 그 용량을 넘는 만큼을 모든 차원에 걸쳐 더합니다. 용량을 "
        "넘은 수요 1단위가 비용 1이며, 0이면 어떤 차량도 어느 차원에서도 용량을 넘지 않습니다."
    )


class MaxEndTimeCost(Constraint):
    """Minutes (rounded up) by which a visit's service ends after its time window. Default: hard, weight 1.

    Measured from **arrival** + service duration, not service start. A visit with several
    windows (``time_windows``) is late against the last when its arrival meets no window's end.
    The vehicle's own end time is `VehicleMaxEndTimeCost`."""

    name = "max_end_time_cost"
    label_en = "Time window end"
    label_ko = "시간창 마감"
    description_en = (
        "Minutes, rounded up, by which a visit's service (arrival + service duration) finishes after "
        "its time window closes (`max_end_time`, or with several `time_windows` the last one's end "
        "when it meets none). One unit of cost is one late minute at one visit; 0 means every visit "
        "finishes in time."
    )
    description_ko = (
        "방문지의 서비스 종료 시각(도착 시각 + 서비스 시간)이 시간창 마감(`max_end_time`, 시간창이 "
        "여럿(`time_windows`)이면 어느 시간창에도 맞추지 못했을 때 마지막 시간창의 마감)을 넘은 시간을 "
        "분 단위로 올림해 더합니다. 한 방문지에서 늦은 1분이 비용 1이며, 0이면 모든 방문지가 제시간에 "
        "끝납니다."
    )


class VehicleBreakCost(Constraint):
    """Minutes (rounded up) by which a driver's break starts after its latest start. Default: hard, weight 1.

    The route takes each of ``Vehicle.breaks`` inside its window wherever it can; this
    counts the breaks it reaches too late. Evaluates only the vehicles that list breaks.
    Engine-only (no CP-SAT plugin)."""

    name = "vehicle_break_cost"
    label_en = "Driver breaks"
    label_ko = "운전자 휴게"
    description_en = (
        "The minutes, rounded up, by which each break of a vehicle's driver starts after its "
        "latest start. One unit of cost is one minute late; 0 means every break the routes take "
        "starts in its window."
    )
    description_ko = (
        "차량 운전자의 휴게가 가장 늦은 시작 시각보다 늦게 시작한 시간을 분 단위로 올림해 더합니다. "
        "1분 늦을 때마다 비용 1이며, 0이면 경로가 넣은 모든 휴게가 제 시간대 안에서 시작합니다."
    )


class TravelTimeCost(Constraint):
    """Driving seconds per vehicle, start depot -> visits (-> end depot). Default: soft, weight 1.

    An idle vehicle drives nothing, so it costs nothing."""

    name = "travel_time_cost"
    label_en = "Travel time"
    label_ko = "운행 시간"
    description_en = (
        "Each vehicle's driving seconds from its `start_depot` through its visits, plus the leg to its "
        "`end_depot` when it has one. One unit of cost is one second of driving; "
        "0 means no vehicle drives."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 방문지들을 거쳐 가는 운행 시간(초)을 더합니다. 도착 "
        "차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 운행 1초가 비용 1이며, 0이면 아무 차량도 운행하지 "
        "않습니다."
    )


class TravelDistanceCost(Constraint):
    """Driving meters per vehicle, start depot -> visits (-> end depot). Default: soft, weight 0 (opt-in).

    Read from the distance matrix of the vehicle's travel profile, each meter priced at the
    vehicle's ``unit_distance_cost`` (1 by default); an idle vehicle drives nothing.
    Its move previews walk the candidate route (``travel_time_cost`` answers from prefix sums),
    so weighing it in slows the search on long routes."""

    name = "travel_distance_cost"
    label_en = "Travel distance"
    label_ko = "운행 거리"
    description_en = (
        "Each vehicle's driving meters from its `start_depot` through its visits, plus the leg to its "
        "`end_depot` when it has one, from the distances of the vehicle's travel profile, times the "
        "vehicle's `unit_distance_cost`. One unit of cost is one meter at the default "
        "`unit_distance_cost` of 1; 0 means no vehicle drives. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 방문지들을 거쳐 가는 운행 거리(미터)를 차량의 이동 "
        "프로필 거리로 더합니다. 도착 차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 차량마다 "
        "운행 거리에 그 차량의 `unit_distance_cost`(미터당 비용)를 곱하며, 기본값 1에서는 1미터가 비용 "
        "1입니다. 0이면 아무 차량도 운행하지 않습니다. 기본 가중치가 0이므로 쓰려면 가중치를 직접 지정해야 "
        "합니다."
    )


class MaxTravelTimeCost(Constraint):
    """Seconds of driving above ``Vehicle.max_travel_time``. Default: hard, weight 1."""

    name = "max_travel_time_cost"
    label_en = "Maximum travel time"
    label_ko = "최대 운행 시간"
    description_en = (
        "Driving seconds above the vehicle's `max_travel_time` (the leg to the `end_depot` counts when "
        "there is one). One unit of cost is one second over the limit; 0 means every vehicle "
        "is within its limit or has none."
    )
    description_ko = (
        "차량의 운행 시간이 `max_travel_time`을 넘은 시간(초)을 더합니다. 도착 차고지(`end_depot`)가 "
        "있으면 그곳까지의 구간도 셉니다. 한도를 넘은 1초가 비용 1이며, 0이면 모든 차량이 "
        "한도 안에 있거나 한도가 없습니다."
    )


class MaxRouteDurationCost(Constraint):
    """Seconds of working time, waits and service included, above the limit. Default: hard, weight 1."""

    name = "max_route_duration_cost"
    label_en = "Maximum route duration"
    label_ko = "최대 경로 소요 시간"
    description_en = (
        "Seconds by which a route's duration (departure to route end, waiting and service included; "
        "the leg to the `end_depot` when there is one) exceeds the vehicle's `max_route_duration`. "
        "One unit of cost is one second over the limit; 0 means every route is within its limit or has none."
    )
    description_ko = (
        "출발부터 경로가 끝날 때까지 걸린 시간(대기와 서비스 포함, 도착 차고지(`end_depot`)가 있으면 "
        "그곳까지)이 차량의 `max_route_duration`을 넘은 시간(초)을 더합니다. 한도를 넘은 1초가 비용 "
        "1이며, 0이면 모든 경로가 한도 안에 있거나 한도가 없습니다."
    )


class VehicleMaxEndTimeCost(Constraint):
    """Seconds by which the route end passes ``Vehicle.max_end_time``. Default: hard, weight 1.

    A visit's own time window is `MaxEndTimeCost`."""

    name = "vehicle_max_end_time_cost"
    label_en = "Vehicle end time"
    label_ko = "차량 운행 종료 시각"
    description_en = (
        "Seconds by which a route ends (the last visit's departure, or the arrival at the "
        "`end_depot` when there is one) after the vehicle's `max_end_time`. One unit of cost is one second late; "
        "0 means every vehicle finishes in time or has no end time."
    )
    description_ko = (
        "경로가 끝나는 시각(마지막 방문지를 떠나는 시각, 도착 차고지(`end_depot`)가 있으면 그곳에 "
        "도착한 시각)이 차량의 `max_end_time`을 넘은 시간(초)을 더합니다. 늦은 1초가 비용 1이며, 0이면 "
        "모든 차량이 제시간에 끝나거나 종료 시각 제한이 없습니다."
    )


class MaxStopsCost(Constraint):
    """Visits per vehicle above ``Vehicle.max_stops``. Default: hard, weight 1."""

    name = "max_stops_cost"
    label_en = "Maximum stops"
    label_ko = "최대 방문 수"
    description_en = (
        "Visits on a route above the vehicle's `max_stops`. One unit of cost is one visit over the "
        "cap; 0 means every vehicle is within its cap or has none."
    )
    description_ko = (
        "차량이 맡은 방문지 수가 `max_stops`를 넘는 만큼을 더합니다. 넘은 방문 1회가 비용 1이며, 0이면 "
        "모든 차량이 한도 안에 있거나 한도가 없습니다."
    )


class MaxRouteRadiusCost(Constraint):
    """Meters of route radius from the vehicle's start depot above the limit. Default: hard, weight 1."""

    name = "max_route_radius_cost"
    label_en = "Maximum route radius"
    label_ko = "최대 경로 반경"
    description_en = (
        "Meters by which the farthest visit's straight-line distance from the vehicle's `start_depot` exceeds "
        "`max_route_radius_meters`. One unit of cost is one meter beyond the radius; 0 means every "
        "visit is inside it or no radius is set."
    )
    description_ko = (
        "출발 차고지(`start_depot`)에서 가장 먼 방문지까지의 직선거리가 `max_route_radius_meters`를 넘은 거리(미터)를 "
        "더합니다. "
        "반경을 벗어난 1미터가 비용 1이며, 0이면 모든 방문지가 반경 안에 있거나 반경이 설정되지 않았습니다."
    )


class EnclosingCircleRadiusCost(Constraint):
    """Radius (meters) of the minimum circle enclosing a route's visits. Default: soft, weight 0 (opt-in).

    Unlike ``max_route_radius_cost``, which measures from the start depot, no depot is
    not one of the circle's points. Give it a weight to prefer compact routes."""

    name = "enclosing_circle_radius_cost"
    label_en = "Enclosing circle radius"
    label_ko = "경로 최소 포함 원 반지름"
    description_en = (
        "Radius in meters of the smallest circle enclosing each route's visits (the depots excluded), "
        "to prefer compact routes. One unit of cost is one meter; 0 for a route with fewer than two "
        "visits. Opt-in: the default weight is 0."
    )
    description_ko = (
        "경로마다 방문지(차고지 제외)를 모두 담는 가장 작은 원의 반지름(미터)을 더해, 방문지가 좁은 "
        "범위에 모인 경로를 선호하게 합니다. 1미터가 비용 1이며, 방문지가 둘 미만인 경로는 0입니다. 기본 "
        "가중치가 0이므로 쓰려면 가중치를 직접 지정해야 합니다."
    )


class MinCapacityUtilizationCost(Constraint):
    """Shortfall of used vehicles below the target minimum load. Default: soft, weight 1."""

    name = "min_capacity_utilization_cost"
    label_en = "Minimum capacity utilization"
    label_ko = "최소 적재율"
    description_en = (
        "For each used vehicle, how far the summed demand of its visits falls short of "
        "`capacity * min_load_ratio`. One unit of cost is one unit of demand short; 0 means every used "
        "vehicle reaches its target or has none."
    )
    description_ko = (
        "운행하는 차량마다 맡은 방문지의 수요 합이 `capacity * min_load_ratio` 목표에 못 미치는 양을 "
        "더합니다. 모자란 수요 1단위가 비용 1이며, 0이면 운행하는 모든 차량이 목표를 채우거나 목표가 "
        "없습니다."
    )


class RouteDurationCost(Constraint):
    """Total route time including waits and service. Default: soft, weight 0 (opt-in)."""

    name = "route_duration_cost"
    label_en = "Route duration"
    label_ko = "경로 소요 시간"
    description_en = (
        "Each used vehicle's working time from departure to route end, waiting and service included "
        "(the leg to the `end_depot` when there is one). One unit of cost is one second; 0 means no "
        "vehicle is used. Opt-in: the default weight is 0."
    )
    description_ko = (
        "운행하는 차량마다 출발부터 경로가 끝날 때까지의 시간(대기와 서비스 포함, 도착 차고지(`end_depot`)가 "
        "있으면 그곳까지)을 더합니다. 1초가 비용 1이며, 운행하는 차량이 없으면 0입니다. 기본 "
        "가중치가 0이므로 쓰려면 가중치를 직접 지정해야 합니다."
    )


class LatencyCost(Constraint):
    """Sum of the times taken to reach each visit. Default: soft, weight 0 (opt-in)."""

    name = "latency_cost"
    label_en = "Latency"
    label_ko = "누적 도착 시간"
    description_en = (
        "The time from each vehicle's departure to its arrival at every visit, summed over the visits. "
        "One unit of cost is one second; 0 means no visit is served. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량이 출발한 뒤 각 방문지에 도착하기까지 걸린 시간을 모든 방문지에 대해 더합니다. 1초가 비용 "
        "1이며, 방문하는 곳이 없으면 0입니다. 기본 가중치가 0이므로 쓰려면 가중치를 직접 지정해야 "
        "합니다."
    )


class VehicleFixedCost(Constraint):
    """Fixed cost of every vehicle used at least once. Default: soft, weight 1."""

    name = "vehicle_fixed_cost"
    label_en = "Vehicle fixed cost"
    label_ko = "차량 고정비"
    description_en = (
        "Adds `Vehicle.fixed_cost` for every vehicle that serves at least one visit. One unit of cost "
        "is one unit of fixed cost; 0 means no vehicle with a fixed cost is used."
    )
    description_ko = (
        "방문지를 하나라도 맡은 차량마다 `Vehicle.fixed_cost`를 더합니다. 고정비 1단위가 비용 1이며, "
        "0이면 고정비가 있는 차량을 하나도 쓰지 않습니다."
    )


class VisitOrderCost(Constraint):
    """Visits served before one they have to come after. Default: hard, weight 1000.

    `after` on a visit names visits of its group that are served earlier on the route:
    a partial order on the group. Engine-only (no CP-SAT plugin)."""

    name = "visit_order_cost"
    label_en = "Visit order"
    label_ko = "방문 순서"
    description_en = (
        "Pairs of visits on one route that are served the wrong way round: a visit before one that "
        "its `after` says it follows. One unit of cost is one such pair; 0 means every route keeps "
        "the order. A pair whose visits ride different vehicles is priced by `visit_group_cost`."
    )
    description_ko = (
        "한 경로에서 순서가 뒤바뀐 방문지 쌍을 셉니다. `after`에 적힌 방문지보다 먼저 방문한 경우입니다. "
        "순서를 어긴 쌍마다 비용 1을 더하며, 0이면 모든 경로가 순서를 지킵니다. 두 방문지가 서로 다른 차량에 배정되면 "
        "`visit_group_cost`에서 비용을 계산합니다."
    )


class BackhaulOrderCost(Constraint):
    """Backhauls served before a delivery of their trip on a rear-loaded vehicle. Default: hard, weight 1000.

    Only vehicles with `backhauls_last` are counted: there every `backhaul` visit of a trip
    comes after the visits that deliver a load from the depot. Engine-only (no CP-SAT plugin)."""

    name = "backhaul_order_cost"
    label_en = "Backhauls last"
    label_ko = "회수는 배송 뒤에"
    description_en = (
        "On a vehicle with `backhauls_last` (a rear-loaded truck), pairs of a `backhaul` visit and a visit "
        "that delivers a load from the depot, in one trip, with the backhaul served first: what it "
        "collected would block what is still to be unloaded. One unit of cost is one such pair; 0 means "
        "every such vehicle serves its deliveries before its backhauls in each trip. A reload stop starts "
        "a new trip; pickup-and-delivery visits and visits with nothing to unload are not counted."
    )
    description_ko = (
        "`backhauls_last`인 차량(뒷문으로만 싣고 내리는 차량)에서, 한 운행 안의 회수 방문지(`backhaul`)와 "
        "출발지에서 실은 짐을 내리는 배송 방문지 쌍 가운데 회수를 먼저 한 쌍을 셉니다. 먼저 실은 회수 짐이 "
        "아직 내릴 짐을 막기 때문입니다. 그런 쌍마다 비용 1을 더하며, 0이면 그런 차량이 운행마다 배송을 모두 "
        "마친 뒤에 회수합니다. 재적재 지점에서 새 운행이 시작되고, 픽업 배송 방문지와 내릴 짐이 없는 방문지는 "
        "세지 않습니다."
    )


class VisitGroupCost(Constraint):
    """Grouped visits that are apart from the rest of their group. Default: hard, weight 1000.

    The visits of a `group` are one job: they ride one vehicle together, or all wait.
    A global constraint, since a group spans routes. Engine-only (no CP-SAT plugin)."""

    name = "visit_group_cost"
    label_en = "Visit group"
    label_ko = "방문지 묶음"
    description_en = (
        "Visits that are not where most of their `group` is: on another vehicle, or left unassigned "
        "while the others ride (or riding while the others wait). Each such visit adds 1 to the cost; "
        "0 means every group rides one vehicle together or waits together."
    )
    description_ko = (
        "같은 묶음(`group`)의 방문지 가운데 묶음의 다수와 떨어져 있는 방문지를 셉니다. 다른 차량에 "
        "배정됐거나, 나머지는 배정됐는데 혼자 미배정이거나 그 반대인 방문지 하나가 비용 1이며, 0이면 모든 "
        "묶음이 한 차량에 함께 배정되거나 함께 미배정으로 남습니다."
    )


class ProfileForbiddenVisitCost(Constraint):
    """Visits served by a vehicle whose profile forbids them. Default: hard, weight 1000; always on.

    `TravelProfile.forbidden_visits` names the visits a vehicle on the profile may not
    serve. Every solve scores this constraint hard, listed or not: on a plan with forbidden
    visits, a selection without a hard instance of it at a weight above 0 gets one at its
    defaults, beside any softer or weight-0 pick, which scores as picked but does not
    switch the rule off (on a plan without forbidden visits nothing is added). Leaving
    a visit unassigned costs only medium, so one that no vehicle may serve waits.
    Engine-only (no CP-SAT plugin)."""

    name = "profile_forbidden_visit_cost"
    label_en = "Forbidden visits"
    label_ko = "차량별 방문 제한"
    description_en = (
        "Visits served by a vehicle whose travel profile lists them in `forbidden_visits`, such as a "
        "job that needs a skill the technician lacks. Each such visit adds 1 to the cost; 0 means "
        "every vehicle serves only visits it may. Always scored, even when a constraint list leaves it out."
    )
    description_ko = (
        "이동 프로필의 `forbidden_visits`에 들어 있는 방문지를 그 프로필의 차량이 맡은 경우를 셉니다. "
        "기사에게 없는 기술이 필요한 작업 같은 경우입니다. 위반한 방문지마다 비용 1을 더하며, 0이면 모든 "
        "차량이 맡을 수 있는 방문지만 맡습니다. 제약 조건 목록에서 생략해도 항상 적용됩니다."
    )


class ProfilePreferredVisitCost(Constraint):
    """Preferred visits served by a vehicle whose profile does not prefer them. Default: soft, weight 600.

    `TravelProfile.preferred_visits` names the visits that should go to a vehicle on the
    profile. A visit some vehicle's profile prefers costs one unit when a vehicle whose
    profile does not prefer it serves it; an unassigned visit is left to
    `unassigned_visits_cost`. At weight 600 against `travel_time_cost`'s 1 per driving
    second, a vehicle that does not prefer a visit takes it only when that saves more than
    ten minutes of driving. A request whose vehicles drive on a profile with preferred visits
    needs this constraint among its constraints (ValueError otherwise); a profile no vehicle
    drives on prefers nothing. Engine-only (no CP-SAT plugin)."""

    name = "profile_preferred_visit_cost"
    label_en = "Preferred visits"
    label_ko = "선호 방문지"
    description_en = (
        "Visits that some vehicle's travel profile lists in `preferred_visits` but that a vehicle "
        "whose profile does not prefer them serves. Each such visit adds 1 to the cost; 0 means every "
        "preferred visit rides a vehicle that prefers it, or stays unassigned. The default weight, 600, "
        "trades one such visit for ten minutes of driving."
    )
    description_ko = (
        "어느 차량의 이동 프로필에든 `preferred_visits`로 지정된 방문지를 해당 방문지를 선호하지 않는 차량에 "
        "배정하면 방문지마다 비용 1을 더합니다. 비용이 0이면 각 선호 방문지가 해당 방문지를 선호하는 차량에 "
        "배정되었거나 미배정 상태입니다. 기본 가중치에서는 방문지 하나의 가중 비용이 주행 시간 10분의 비용과 같습니다."
    )


class UnassignedVisitsCost(Constraint):
    """Penalty minutes of visits left off every route. Default: medium, weight 1.

    The per-visit penalty defaults to the service time in whole minutes
    (`Visit.unassigned_penalty`); it is penalty minutes, not a count. Unassigned
    visits belong to no unit, so this is a global constraint. The weight is in
    medium units; the domain folds the medium level into the engine soft level
    as `medium * 10^9`."""

    name = "unassigned_visits_cost"
    label_en = "Unassigned visits"
    label_ko = "미배정 방문지"
    description_en = (
        "The unassigned penalty (`unassigned_penalty_minutes`, by default the service time in whole "
        "minutes) of every visit left off all routes, on the medium level. One unit of cost is one "
        "penalty minute; 0 means no visit with a penalty is left out."
    )
    description_ko = (
        "어느 경로에도 들어가지 않은 방문지마다 미배정 페널티(`unassigned_penalty_minutes`, 기본값은 "
        "서비스 시간을 분 단위로 내림한 값)를 미디엄 수준에서 더합니다. 페널티 1분이 비용 1이며, "
        "0이면 페널티가 있는 방문지가 하나도 빠지지 않았습니다."
    )


class DisruptionCost(ListDisruption):
    """Visits on another vehicle than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `RouteSolution` (or its dict), matched by
    vehicle and visit id: per vehicle, the visits its reference route held that left it (to another
    vehicle, or unassigned). ``predecessor_weight`` adds that much per visit whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Visits routed on another vehicle than in the reference plan, or left unassigned, counted at the vehicle "
        "they left; with predecessor_weight, also that much per visit whose predecessor (the visit before it, or "
        "the depot) changed. Visits the reference does not route never count; 0 means every route keeps its "
        "reference visits."
    )
    description_ko = (
        "기준 계획과 다른 차량에 배정되었거나 미배정으로 남은 방문지의 수로, 방문지가 떠난 차량에서 "
        "셉니다. predecessor_weight를 주면 바로 앞 방문지(또는 출발지)가 바뀐 방문지마다 "
        "그만큼 더합니다. 기준 계획에서 경로에 없던 방문지는 세지 않으며, 0이면 모든 경로가 기준 "
        "계획의 방문지를 그대로 유지합니다."
    )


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


@dataclass(frozen=True)
class WorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of one measure of work across the vehicles. Default: soft, weight 1."""

    name = "workload_balance_cost"
    label_en = "Workload balance"
    label_ko = "업무량 균형"
    description_en = (
        "The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration "
        "or driving time (seconds), driving distance (meters), stops, or load. One unit of cost is one unit of "
        "that measure; 0 means every counted vehicle does the same amount of work."
    )
    description_ko = (
        "대상 차량 가운데 가장 바쁜 차량과 가장 한가한 차량의 차이를 고른 기준으로 잽니다: 경로 시간이나 운전 시간(초), "
        "운전 거리(미터), 방문 수, 적재량. 그 기준의 1이 비용 1이며, 0이면 대상 차량의 업무량이 모두 같습니다."
    )
    kinds = {
        "measure": ("route_duration", "travel_time", "travel_distance", "stops", "load"),
        "vehicles": "indices",
        "used_only": "flag",
    }
    measure: str = "route_duration"
    vehicles: tuple[int, ...] | None = None  # positions in plan.vehicles; None = every vehicle
    used_only: bool = True  # leave out the vehicles that serve no visit


@dataclass(frozen=True)
class IncompatibleVisitsCost(EnterpriseConstraint):
    """Enterprise: pairs of visits that must not ride the same vehicle. Default: hard, weight 1."""

    name = "incompatible_visits_cost"
    label_en = "Incompatible visits"
    label_ko = "동승 불가 방문"
    description_en = (
        "Pairs of visits that must not be served by the same vehicle, such as food and chemicals, or two "
        "customers who must not share a truck. One unit of cost is one listed pair on one route; 0 means no "
        "route holds both visits of a pair."
    )
    description_ko = (
        "같은 차량이 함께 맡으면 안 되는 방문의 쌍입니다(예: 식품과 화학 제품, 한 차에 실을 수 없는 두 고객). "
        "한 경로에 쌍 하나가 함께 있으면 비용 1이며, 0이면 어느 경로에도 쌍의 두 방문이 함께 없습니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (visit, visit): positions in plan.visits


@dataclass(frozen=True)
class MaxRouteDistanceCost(EnterpriseConstraint):
    """Enterprise: driving distance beyond a per-vehicle limit. Default: hard, weight 1."""

    name = "max_route_distance_cost"
    label_en = "Maximum route distance"
    label_ko = "최대 경로 거리"
    description_en = (
        "Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its "
        "own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it."
    )
    description_ko = (
        "차량이 거리 한도를 넘겨 달린 미터입니다. 한도는 모든 차량에 같은 max_meters이거나 per_vehicle에 적은 차량별 "
        "값입니다. 1미터 초과가 비용 1이며, 0이면 모든 경로가 한도 안에 있습니다."
    )
    kinds = {"max_meters": "amount", "per_vehicle": "index_numbers"}
    default_level = "hard"
    max_meters: float | None = None  # None = no limit for the vehicles per_vehicle leaves out
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, meters)


@dataclass(frozen=True)
class MaxContinuousDrivingCost(EnterpriseConstraint):
    """Enterprise: driving without a long enough rest. Default: hard, weight 1."""

    name = "max_continuous_driving_cost"
    label_en = "Continuous driving limit"
    label_ko = "연속 운전 제한"
    description_en = (
        "Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds "
        "(a break, or waiting at a stop). The defaults are four and a half hours and 45 minutes. One unit of "
        "cost is one second over; 0 means no driver drives longer than the limit without resting."
    )
    description_ko = (
        "마지막으로 min_rest_seconds 이상 쉰 뒤(휴게 또는 방문지 대기) max_driving_seconds를 넘겨 운전한 초입니다. "
        "기본값은 4시간 30분과 45분입니다. 1초 초과가 비용 1이며, 0이면 아무도 쉬지 않고 한도보다 오래 운전하지 않습니다."
    )
    kinds = {"max_driving_seconds": "positive", "min_rest_seconds": "positive"}
    default_level = "hard"
    max_driving_seconds: float = 16200.0
    min_rest_seconds: float = 2700.0


@dataclass(frozen=True)
class TerritoryCost(EnterpriseConstraint):
    """Enterprise: visits served outside the vehicle's territories. Default: soft, weight 1."""

    name = "territory_cost"
    label_en = "Territory"
    label_ko = "담당 구역"
    description_en = (
        "Visits served by a vehicle whose territories do not include the visit's zone. A visit without a zone, "
        "or a vehicle without territories, is never counted. One unit of cost is one such visit; 0 means every "
        "vehicle stays in its own territories."
    )
    description_ko = (
        "방문의 구역이 차량의 담당 구역에 없는데 그 차량이 맡은 방문을 셉니다. 구역이 없는 방문이나 담당 구역이 없는 "
        "차량은 세지 않습니다. 그런 방문 하나가 비용 1이며, 0이면 모든 차량이 자기 구역 안에서만 일합니다."
    )
    kinds = {"visit_zones": "index_labels", "vehicle_zones": "index_labels"}
    visit_zones: tuple[tuple[int, str], ...] = ()  # (visit, zone)
    vehicle_zones: tuple[tuple[int, str], ...] = ()  # (vehicle, zone); a vehicle may have several


@dataclass(frozen=True)
class DriverConsistencyCost(EnterpriseConstraint):
    """Enterprise: visits served by a different vehicle than last time. Default: soft, weight 1."""

    name = "driver_consistency_cost"
    label_en = "Driver consistency"
    label_ko = "담당 기사 유지"
    description_en = (
        "Visits served by another vehicle than the one listed for them in previous_vehicle, so that customers "
        "keep the driver they know. One unit of cost is one such visit; 0 means every listed visit keeps its "
        "vehicle."
    )
    description_ko = (
        "previous_vehicle에 적힌 차량이 아닌 다른 차량이 맡은 방문을 셉니다. 고객이 익숙한 기사를 계속 만나게 합니다. "
        "그런 방문 하나가 비용 1이며, 0이면 적힌 방문이 모두 같은 차량에 남습니다."
    )
    kinds = {"previous_vehicle": "index_pairs"}
    previous_vehicle: tuple[tuple[int, int], ...] = ()  # (visit, vehicle)


@dataclass(frozen=True)
class SoftDeadlineCost(EnterpriseConstraint):
    """Enterprise: lateness past a soft deadline, weighted per visit. Default: soft, weight 1."""

    name = "soft_deadline_cost"
    label_en = "Soft deadline"
    label_ko = "희망 도착 기한"
    description_en = (
        "Seconds a visit starts after its soft deadline (seconds on the plan's clock, like the time windows), "
        "times the visit's priority in priorities (1 when not listed). Unlike a time window, being late is "
        "allowed but costs. One unit of cost is one weighted second late; 0 means every deadline is met."
    )
    description_ko = (
        "방문이 희망 기한(시간 창과 같은 기준의 초) 뒤에 시작한 초에 priorities의 우선순위(없으면 1)를 곱합니다. "
        "시간 창과 달리 늦어도 되지만 비용이 듭니다. 가중한 1초 지연이 비용 1이며, 0이면 모든 기한을 지킵니다."
    )
    kinds = {"deadlines": "index_numbers", "priorities": "index_numbers"}
    deadlines: tuple[tuple[int, float], ...] = ()  # (visit, seconds)
    priorities: tuple[tuple[int, float], ...] = ()  # (visit, multiplier)


@dataclass(frozen=True)
class MaxWaitingTimeCost(EnterpriseConstraint):
    """Enterprise: waiting before a time window opens, beyond a limit. Default: soft, weight 1."""

    name = "max_waiting_time_cost"
    label_en = "Waiting time limit"
    label_ko = "대기 시간 제한"
    description_en = (
        "Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. One unit "
        "of cost is one second over; 0 means no stop makes the driver wait longer than the limit."
    )
    description_ko = (
        "방문지에서 시간 창이 열리기를 기다린 시간 가운데 방문마다 max_seconds를 넘긴 초입니다. 1초 초과가 비용 1이며, "
        "0이면 어느 방문지에서도 한도보다 오래 기다리지 않습니다."
    )
    kinds = {"max_seconds": "amount"}
    max_seconds: float = 1800.0


@dataclass(frozen=True)
class VehicleOvertimeCost(EnterpriseConstraint):
    """Enterprise: route time past the end of the regular shift. Default: soft, weight 1."""

    name = "vehicle_overtime_cost"
    label_en = "Overtime"
    label_ko = "초과 근무"
    description_en = (
        "Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every "
        "vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of "
        "overtime; 0 means every route ends within regular hours."
    )
    description_ko = (
        "경로가 기사의 정규 근무 종료(모든 차량에 같은 regular_end_seconds 또는 per_vehicle의 차량별 값) 뒤에 끝난 "
        "초입니다. 따로 수당이 드는 초과 근무입니다. 1초가 비용 1이며, 0이면 모든 경로가 정규 시간 안에 끝납니다."
    )
    kinds = {"regular_end_seconds": "amount", "per_vehicle": "index_numbers"}
    regular_end_seconds: float | None = None  # None = no regular end for the vehicles per_vehicle leaves out
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, seconds)


@dataclass(frozen=True)
class EmissionCost(EnterpriseConstraint):
    """Enterprise: the carbon emitted on the routes. Default: soft, weight 1."""

    name = "emission_cost"
    label_en = "Carbon emission"
    label_ko = "탄소 배출"
    description_en = (
        "Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or "
        "grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit "
        "of cost is one gram; 0 means nothing is driven."
    )
    description_ko = (
        "경로가 배출하는 CO2 그램입니다. 달린 미터에 차량의 미터당 그램(per_vehicle 또는 grams_per_meter)을 곱하고, "
        "실은 양에 비례해 만재 시 load_factor만큼 늘립니다. 1그램이 비용 1이며, 0이면 아무것도 달리지 않습니다."
    )
    kinds = {"grams_per_meter": "amount", "per_vehicle": "index_numbers", "load_factor": "amount"}
    grams_per_meter: float = 0.2
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, grams per meter)
    load_factor: float = 0.0  # 0.25 = a full vehicle emits 25 % more per meter


@dataclass(frozen=True)
class RouteCompactnessCost(EnterpriseConstraint):
    """Enterprise: how far each visit lies from the middle of its route. Default: soft, weight 1."""

    name = "route_compactness_cost"
    label_en = "Route compactness"
    label_ko = "경로 밀집도"
    description_en = (
        "Meters, in a straight line, between each visit and the centre of the visits on its route, so that "
        "routes cover tight areas that do not overlap. One unit of cost is one meter; 0 means every route "
        "serves a single place."
    )
    description_ko = (
        "방문마다 같은 경로 방문들의 중심까지의 직선 거리(미터)를 더합니다. 경로가 겹치지 않는 좁은 지역을 맡게 합니다. "
        "1미터가 비용 1이며, 0이면 모든 경로가 한 곳만 방문합니다."
    )


@dataclass(frozen=True)
class LastInFirstOutCost(EnterpriseConstraint):
    """Enterprise: loads that are not on top when they are unloaded. Default: hard, weight 1."""

    name = "last_in_first_out_cost"
    label_en = "Last in, first out"
    label_ko = "후입선출 적재"
    description_en = (
        "Visits whose load, picked up at an earlier visit of their group (picked_up_at), is not the last load "
        "still on board when it is delivered, so that a rear-loaded vehicle never has to move other loads to "
        "reach it. One unit of cost is one such delivery; 0 means every load comes off in reverse loading order."
    )
    description_ko = (
        "같은 그룹의 앞선 방문(picked_up_at)에서 실은 짐을 내릴 때, 그 짐이 차에 남은 짐 가운데 마지막에 실은 것이 아닌 "
        "방문을 셉니다. 뒤에서 싣는 차량이 다른 짐을 옮기지 않고 꺼낼 수 있게 합니다. 그런 하차 하나가 비용 1이며, "
        "0이면 모든 짐이 실은 순서의 반대로 내려집니다."
    )
    default_level = "hard"


@dataclass(frozen=True)
class VisitTimeGapCost(EnterpriseConstraint):
    """Enterprise: a visit that starts too soon or too long after another. Default: hard, weight 1."""

    name = "visit_time_gap_cost"
    label_en = "Time between visits"
    label_ko = "방문 간 시간 간격"
    description_en = (
        "For each listed pair (first, second), the seconds by which the second visit's service starts outside "
        "the allowed gap after the first: no sooner than min_gap_seconds and, when set, no later than "
        "max_gap_seconds, counted from the end of the first visit's service (from its start with from_end "
        "off). The two visits may be on different vehicles; a pair with an unassigned visit is not counted. "
        "One unit of cost is one second outside the gap; 0 means every pair keeps its gap."
    )
    description_ko = (
        "pairs에 적은 쌍(먼저, 나중)마다 나중 방문의 서비스 시작이 허용 간격을 벗어난 초입니다. 먼저 방문의 서비스가 "
        "끝난 때(from_end를 끄면 시작한 때)부터 min_gap_seconds 이상, max_gap_seconds를 정했으면 그 이하여야 합니다. "
        "두 방문은 다른 차량에 있어도 되며, 배정되지 않은 방문이 있는 쌍은 세지 않습니다. 벗어난 1초가 비용 1이며, "
        "0이면 모든 쌍이 간격을 지킵니다."
    )
    kinds = {"pairs": "index_pairs", "min_gap_seconds": "amount", "max_gap_seconds": "amount", "from_end": "flag"}
    default_level = "hard"
    ordered = (("min_gap_seconds", "max_gap_seconds"),)
    pairs: tuple[tuple[int, int], ...] = ()  # (first, second) positions in plan.visits
    min_gap_seconds: float = 0.0
    max_gap_seconds: float | None = None  # None = no latest start
    from_end: bool = True  # count from the end of the first visit's service


@dataclass(frozen=True)
class VisitPositionCost(EnterpriseConstraint):
    """Enterprise: visits that must open or close their route and do not. Default: hard, weight 1."""

    name = "visit_position_cost"
    label_en = "First and last stops"
    label_ko = "첫 방문·마지막 방문 지정"
    description_en = (
        "Visits listed in first that are not the first stop of their route, and visits listed in last that are "
        "not the last stop, such as a pickup that must come before everything else or a drop at the end of the "
        "day. Reload stops are not counted as stops. One unit of cost is one such visit; 0 means every listed "
        "visit that is served opens or closes its route as asked."
    )
    description_ko = (
        "first에 적었는데 경로의 첫 방문이 아닌 방문과, last에 적었는데 마지막 방문이 아닌 방문을 셉니다. 무엇보다 먼저 "
        "들러야 하는 수거나 하루 끝에 들르는 납품에 씁니다. 재적재 정지는 방문으로 세지 않습니다. 그런 방문 하나가 "
        "비용 1이며, 0이면 배정된 지정 방문이 모두 경로의 처음이나 끝에 있습니다."
    )
    kinds = {"first": "indices", "last": "indices"}
    default_level = "hard"
    first: tuple[int, ...] = ()  # positions in plan.visits
    last: tuple[int, ...] = ()


@dataclass(frozen=True)
class VisitVehicleCost(EnterpriseConstraint):
    """Enterprise: what it costs to serve a visit with a given vehicle. Default: soft, weight 1."""

    name = "visit_vehicle_cost"
    label_en = "Visit-vehicle cost"
    label_ko = "방문-차량 배정 비용"
    description_en = (
        "The sum of the listed costs (visit, vehicle, cost) over the visits served by that vehicle: a fee per "
        "order, a technician's ranking for a customer, or any graded preference. A pair that is not listed "
        "costs nothing. One unit of cost is one unit of the listed cost; 0 means no visit is on a vehicle it "
        "has a cost with."
    )
    description_ko = (
        "costs에 적은 (방문, 차량, 비용) 가운데 그 차량이 그 방문을 맡은 것의 비용을 더합니다. 주문당 수수료, 고객별 "
        "기사 순위 같은 단계가 있는 선호에 씁니다. 적지 않은 조합은 비용이 없습니다. 적은 비용의 1이 비용 1이며, "
        "0이면 비용이 적힌 차량에 오른 방문이 없습니다."
    )
    kinds = {"costs": "index_pair_numbers"}
    costs: tuple[tuple[int, int, float], ...] = ()  # (visit, vehicle, cost)


@dataclass(frozen=True)
class DirectSequenceCost(EnterpriseConstraint):
    """Enterprise: a visit that is not served right after another. Default: hard, weight 1."""

    name = "direct_sequence_cost"
    label_en = "Direct sequence"
    label_ko = "연속 방문"
    description_en = (
        "Listed pairs (first, second) whose second visit is not the very next stop after the first on the same "
        "route; with either_order on, the two only have to be next to each other. A pair is counted when its "
        "first visit is served, wherever the second is; a reload stop between them breaks the sequence. One "
        "unit of cost is one broken pair; 0 means every served pair is driven back to back."
    )
    description_ko = (
        "pairs에 적은 쌍(먼저, 나중)에서 나중 방문이 같은 경로에서 먼저 방문 바로 다음 정지가 아닌 경우를 셉니다. "
        "either_order를 켜면 순서와 상관없이 붙어 있기만 하면 됩니다. 먼저 방문이 배정되어 있으면 나중 방문이 어디에 "
        "있든 세며, 둘 사이의 재적재 정지도 연속을 끊습니다. 끊긴 쌍 하나가 비용 1이며, 0이면 배정된 쌍이 모두 연달아 "
        "방문됩니다."
    )
    kinds = {"pairs": "index_pairs", "either_order": "flag"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()
    either_order: bool = False


@dataclass(frozen=True)
class SynchronizedArrivalCost(EnterpriseConstraint):
    """Enterprise: visits of one job that do not start together. Default: hard, weight 1."""

    name = "synchronized_arrival_cost"
    label_en = "Synchronized visits"
    label_ko = "동시 방문"
    description_en = (
        "For each group of visits (visit_groups: visit, group label), such as a job that needs two crews at "
        "once, the seconds between the earliest and the latest service start of its served visits beyond "
        "tolerance_seconds. The visits may be on different vehicles. One unit of cost is one second apart; 0 "
        "means every group starts within the tolerance."
    )
    description_ko = (
        "visit_groups(방문, 그룹 이름)로 묶은 방문들, 예를 들어 두 팀이 함께 해야 하는 작업마다, 배정된 방문 가운데 "
        "가장 이른 서비스 시작과 가장 늦은 서비스 시작의 차이가 tolerance_seconds를 넘는 초입니다. 방문들은 다른 "
        "차량에 있어도 됩니다. 벌어진 1초가 비용 1이며, 0이면 모든 그룹이 허용 범위 안에서 함께 시작합니다."
    )
    kinds = {"visit_groups": "index_labels", "tolerance_seconds": "amount"}
    default_level = "hard"
    visit_groups: tuple[tuple[int, str], ...] = ()
    tolerance_seconds: float = 0.0


@dataclass(frozen=True)
class MinStopsCost(EnterpriseConstraint):
    """Enterprise: used vehicles with too few stops. Default: soft, weight 1."""

    name = "min_stops_cost"
    label_en = "Minimum stops"
    label_ko = "최소 방문 수"
    description_en = (
        "Stops a used vehicle falls short of its minimum: min_stops for every vehicle, or a minimum of its own "
        "in per_vehicle. A vehicle with no visit is not counted, and reload stops are not stops. One unit of "
        "cost is one missing stop; 0 means every vehicle that goes out has enough stops to be worth sending."
    )
    description_ko = (
        "운행하는 차량의 방문 수가 최소치(모든 차량에 min_stops, 또는 per_vehicle의 차량별 값)에 모자란 수입니다. "
        "방문이 없는 차량은 세지 않고, 재적재 정지는 방문이 아닙니다. 모자란 방문 하나가 비용 1이며, 0이면 나가는 "
        "차량마다 보낼 만큼의 방문이 있습니다."
    )
    kinds = {"min_stops": "count", "per_vehicle": "index_counts"}
    min_stops: int = 2
    per_vehicle: tuple[tuple[int, int], ...] = ()  # (vehicle, minimum stops)


@dataclass(frozen=True)
class GroupContiguityCost(EnterpriseConstraint):
    """Enterprise: visits of one group interrupted by other visits. Default: soft, weight 1."""

    name = "group_contiguity_cost"
    label_en = "Groups served together"
    label_ko = "그룹 연속 방문"
    description_en = (
        "For each route and each group label (visit_groups: visit, group label), the number of separate runs "
        "of that group's visits beyond one: a building, a street or a customer whose stops should be served "
        "one after another. Visits without a label interrupt a run; reload stops do not. One unit of cost is "
        "one interruption; 0 means every route serves each group in one go."
    )
    description_ko = (
        "경로마다, visit_groups(방문, 그룹 이름)의 그룹마다, 그 그룹 방문이 이어진 구간의 수에서 1을 뺀 값입니다. "
        "한 건물, 한 거리, 한 고객의 방문을 연달아 돌게 합니다. 그룹이 없는 방문은 구간을 끊고, 재적재 정지는 끊지 "
        "않습니다. 끊긴 한 번이 비용 1이며, 0이면 모든 경로가 그룹마다 한 번에 방문합니다."
    )
    kinds = {"visit_groups": "index_labels"}
    visit_groups: tuple[tuple[int, str], ...] = ()


@dataclass(frozen=True)
class ZoneSwitchCost(EnterpriseConstraint):
    """Enterprise: a route going back and forth between zones. Default: soft, weight 1."""

    name = "zone_switch_cost"
    label_en = "Zone changes"
    label_ko = "구역 간 이동"
    description_en = (
        "Times a route moves from a stop in one zone to a stop in another (visit_zones: visit, zone label), so "
        "that a route finishes one area before entering the next. Visits without a zone and reload stops are "
        "passed over. One unit of cost is one change of zone; 0 means every route stays in a single zone."
    )
    description_ko = (
        "경로가 한 구역의 방문에서 다른 구역의 방문으로 넘어가는 횟수입니다(visit_zones: 방문, 구역 이름). 한 지역을 "
        "마치고 다음 지역으로 가게 합니다. 구역이 없는 방문과 재적재 정지는 건너뜁니다. 구역이 바뀌는 한 번이 "
        "비용 1이며, 0이면 모든 경로가 한 구역 안에 머뭅니다."
    )
    kinds = {"visit_zones": "index_labels"}
    visit_zones: tuple[tuple[int, str], ...] = ()


@dataclass(frozen=True)
class WaitingTimeCost(EnterpriseConstraint):
    """Enterprise: every second a vehicle waits at a stop. Default: soft, weight 1."""

    name = "waiting_time_cost"
    label_en = "Waiting time"
    label_ko = "대기 시간"
    description_en = (
        "Seconds the vehicles wait at stops between arriving and starting service, times the vehicle's rate "
        "(rate for every vehicle, or per_vehicle), so that idle time is priced apart from driving. One unit of "
        "cost is one second waited at rate 1; 0 means every service starts on arrival."
    )
    description_ko = (
        "차량이 방문지에 도착해 서비스를 시작할 때까지 기다린 초에 차량의 단가(모든 차량에 rate, 또는 per_vehicle)를 "
        "곱해 더합니다. 대기 시간을 운전 시간과 따로 값을 매깁니다. 단가 1에서 기다린 1초가 비용 1이며, 0이면 모든 "
        "서비스가 도착하자마자 시작됩니다."
    )
    kinds = {"rate": "amount", "per_vehicle": "index_numbers"}
    rate: float = 1.0
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, rate)


@dataclass(frozen=True)
class MaxContinuousWorkCost(EnterpriseConstraint):
    """Enterprise: working too long without a rest. Default: hard, weight 1."""

    name = "max_continuous_work_cost"
    label_en = "Continuous work limit"
    label_ko = "연속 근무 한도"
    description_en = (
        "Seconds a driver works (driving and service together) beyond max_work_seconds since the last rest of "
        "at least min_rest_seconds (a break, or waiting at a stop). The defaults are six hours and 30 minutes. "
        "One unit of cost is one second over; 0 means no driver works longer than the limit without resting."
    )
    description_ko = (
        "운전자가 min_rest_seconds 이상의 휴식(휴게, 방문지에서의 대기) 뒤로 max_work_seconds를 넘겨 일한 초입니다. "
        "운전과 서비스 시간을 함께 셉니다. 기본값은 6시간과 30분입니다. 초과한 1초가 비용 1이며, 0이면 누구도 쉬지 "
        "않고 한도보다 오래 일하지 않습니다."
    )
    kinds = {"max_work_seconds": "positive", "min_rest_seconds": "positive"}
    default_level = "hard"
    max_work_seconds: float = 21600.0
    min_rest_seconds: float = 1800.0


@dataclass(frozen=True)
class MaxTimeInVehicleCost(EnterpriseConstraint):
    """Enterprise: goods that ride too long before they are delivered. Default: hard, weight 1."""

    name = "max_time_in_vehicle_cost"
    label_en = "Time on board"
    label_ko = "적재 후 경과 시간"
    description_en = (
        "Seconds a visit's goods spend on the vehicle beyond their limit (max_seconds for every visit, or "
        "per_visit), for perishable or chilled loads. The time runs from when the goods were loaded (the "
        "route's departure, the departure from the last reload stop before the visit, or from the visit that "
        "picked them up on the route) to the start of the visit's service. One unit of cost is one second "
        "over; 0 means every load is delivered in time."
    )
    description_ko = (
        "방문의 짐이 차에 실려 있던 시간이 한도(모든 방문에 max_seconds, 또는 per_visit)를 넘은 초입니다. 신선·냉장 "
        "화물에 씁니다. 시간은 짐을 실은 때(경로 출발, 그 방문 앞의 마지막 재적재 정지 출발, 또는 경로에서 그 짐을 "
        "수거한 방문의 출발)부터 방문의 서비스 시작까지 잽니다. 초과한 1초가 비용 1이며, 0이면 모든 짐이 제때 "
        "배송됩니다."
    )
    kinds = {"max_seconds": "amount", "per_visit": "index_numbers"}
    default_level = "hard"
    max_seconds: float | None = None  # None = only the visits in per_visit have a limit
    per_visit: tuple[tuple[int, float], ...] = ()  # (visit, seconds)


@dataclass(frozen=True)
class PlannedArrivalDeviationCost(EnterpriseConstraint):
    """Enterprise: visits that move away from the time promised. Default: soft, weight 1."""

    name = "planned_arrival_deviation_cost"
    label_en = "Promised time"
    label_ko = "약속 시각 유지"
    description_en = (
        "Seconds between the start of a visit's service and the time already promised for it (planned: visit, "
        "seconds on the plan's clock), beyond tolerance_seconds either way, so that a re-plan keeps the "
        "appointments customers were told. An unassigned visit is not counted. One unit of cost is one second "
        "off; 0 means every listed visit starts when it was promised."
    )
    description_ko = (
        "방문의 서비스 시작이 이미 약속한 시각(planned: 방문, 계획 시계의 초)에서 tolerance_seconds를 넘겨 앞뒤로 "
        "벗어난 초입니다. 다시 계획해도 고객에게 알린 시각을 지키게 합니다. 배정되지 않은 방문은 세지 않습니다. 벗어난 "
        "1초가 비용 1이며, 0이면 적은 방문이 모두 약속한 때 시작합니다."
    )
    kinds = {"planned": "index_numbers", "tolerance_seconds": "amount"}
    planned: tuple[tuple[int, float], ...] = ()
    tolerance_seconds: float = 0.0


@dataclass(frozen=True)
class MinRouteDurationCost(EnterpriseConstraint):
    """Enterprise: routes shorter than the guaranteed working time. Default: soft, weight 1."""

    name = "min_route_duration_cost"
    label_en = "Minimum route duration"
    label_ko = "최소 근무 시간"
    description_en = (
        "Seconds a route's duration (from the vehicle's departure to the end of its route) falls short of the "
        "minimum: min_seconds for every vehicle, or per_vehicle, such as guaranteed paid hours. With used_only "
        "(the default) a vehicle with no visit is not counted; without it an idle vehicle is short of its "
        "whole minimum. One unit of cost is one second short; 0 means every counted vehicle works its minimum."
    )
    description_ko = (
        "경로 시간(차량 출발부터 경로 종료까지)이 최소치(모든 차량에 min_seconds, 또는 per_vehicle)에 모자란 초입니다. "
        "보장 근무 시간 같은 경우에 씁니다. used_only(기본)면 방문이 없는 차량은 세지 않고, 끄면 쉬는 차량은 최소치 "
        "전체가 모자란 것으로 봅니다. 모자란 1초가 비용 1이며, 0이면 대상 차량이 모두 최소 시간을 채웁니다."
    )
    kinds = {"min_seconds": "amount", "per_vehicle": "index_numbers", "used_only": "flag"}
    min_seconds: float | None = None  # None = only the vehicles in per_vehicle have a minimum
    per_vehicle: tuple[tuple[int, float], ...] = ()
    used_only: bool = True


@dataclass(frozen=True)
class MaxVisitsPerTypeCost(EnterpriseConstraint):
    """Enterprise: too many visits of one type on a vehicle. Default: hard, weight 1."""

    name = "max_visits_per_type_cost"
    label_en = "Visits per type"
    label_ko = "유형별 방문 수 한도"
    description_en = (
        "Visits of a type (visit_types: visit, type label) on one vehicle beyond that type's limit (limits: "
        "type label, most visits per vehicle), such as at most two installations per technician a day. A type "
        "without a limit is free. One unit of cost is one visit too many; 0 means no vehicle exceeds a limit."
    )
    description_ko = (
        "한 차량에 오른 어떤 유형(visit_types: 방문, 유형 이름)의 방문이 그 유형의 한도(limits: 유형 이름, 차량당 최대 "
        "방문 수)를 넘은 수입니다. 기사 한 명에게 하루 설치 작업 두 건까지 같은 경우에 씁니다. 한도가 없는 유형은 "
        "제한이 없습니다. 초과한 방문 하나가 비용 1이며, 0이면 한도를 넘는 차량이 없습니다."
    )
    kinds = {"visit_types": "index_labels", "limits": "label_counts"}
    default_level = "hard"
    visit_types: tuple[tuple[int, str], ...] = ()
    limits: tuple[tuple[str, int], ...] = ()


@dataclass(frozen=True)
class RequiredCompanionCost(EnterpriseConstraint):
    """Enterprise: a visit on a vehicle that lacks a visit it depends on. Default: hard, weight 1."""

    name = "required_companion_cost"
    label_en = "Required companion visits"
    label_ko = "동반 방문 요구"
    description_en = (
        "Visits of a dependent type (visit_types: visit, type label) on a vehicle that serves no visit of the "
        "type it requires (requires: dependent type, required type), such as a delivery that needs the "
        "equipment another stop of the same route loads. One unit of cost is one such visit; 0 means every "
        "dependent visit rides with a visit of its required type."
    )
    description_ko = (
        "어떤 유형(visit_types: 방문, 유형 이름)의 방문이, 그 유형이 요구하는 유형(requires: 의존 유형, 필요한 유형)의 "
        "방문이 하나도 없는 차량에 오른 경우를 셉니다. 같은 경로의 다른 정지에서 싣는 장비가 있어야 하는 배송 같은 "
        "경우에 씁니다. 그런 방문 하나가 비용 1이며, 0이면 의존하는 방문이 모두 필요한 유형의 방문과 같은 차량에 "
        "있습니다."
    )
    kinds = {"visit_types": "index_labels", "requires": "label_pairs"}
    default_level = "hard"
    visit_types: tuple[tuple[int, str], ...] = ()
    requires: tuple[tuple[str, str], ...] = ()  # (dependent type, required type)


@dataclass(frozen=True)
class LoadDistanceCost(EnterpriseConstraint):
    """Enterprise: load carried times distance driven. Default: soft, weight 1."""

    name = "load_distance_cost"
    label_en = "Load-distance"
    label_ko = "적재량·거리"
    description_en = (
        "The load on board times the meters driven, summed over every leg of every route, so that heavy drops "
        "come early and little is hauled far. The load follows the route as the capacity cost reads it. One "
        "unit of cost is one unit of load carried one meter; 0 means nothing is carried anywhere."
    )
    description_ko = (
        "모든 경로의 모든 구간에서 실린 짐의 양에 운전한 미터를 곱해 더합니다. 무거운 짐을 먼저 내리고 멀리 싣고 "
        "다니는 양을 줄입니다. 짐의 양은 용량 비용이 읽는 대로 경로를 따라갑니다. 짐 1단위를 1미터 나른 것이 "
        "비용 1이며, 0이면 아무것도 싣고 다니지 않습니다."
    )


@dataclass(frozen=True)
class DeadheadCost(EnterpriseConstraint):
    """Enterprise: long first and last legs. Default: soft, weight 1."""

    name = "deadhead_cost"
    label_en = "Stem distance"
    label_ko = "출발·복귀 구간 거리"
    description_en = (
        "Meters of a route's first leg (start depot to first stop) and last leg (last stop to end depot, when "
        "the route returns) together, beyond the vehicle's allowance: max_meters for every vehicle, or "
        "per_vehicle. One unit of cost is one meter over; 0 means every route works close to its depots."
    )
    description_ko = (
        "경로의 첫 구간(출발 차고지에서 첫 방문까지)과 마지막 구간(마지막 방문에서 도착 차고지까지, 복귀하는 경로만)의 "
        "미터 합이 차량의 허용치(모든 차량에 max_meters, 또는 per_vehicle)를 넘은 양입니다. 초과한 1미터가 비용 1이며, "
        "0이면 모든 경로가 차고지 가까이에서 일합니다."
    )
    kinds = {"max_meters": "amount", "per_vehicle": "index_numbers"}
    max_meters: float = 0.0
    per_vehicle: tuple[tuple[int, float], ...] = ()


@dataclass(frozen=True)
class MaxVehiclesUsedCost(EnterpriseConstraint):
    """Enterprise: more vehicles on the road than allowed. Default: hard, weight 1."""

    name = "max_vehicles_used_cost"
    label_en = "Vehicles in use"
    label_ko = "운행 차량 수 한도"
    description_en = (
        "Vehicles that serve at least one visit beyond value, counted over the listed vehicles (vehicles; not "
        "set = every vehicle), such as only three of the hired trucks at once. One unit of cost is one vehicle "
        "too many; 0 means at most value of the counted vehicles go out."
    )
    description_ko = (
        "방문을 하나라도 맡은 차량이 value를 넘는 수입니다. vehicles에 적은 차량만(정하지 않으면 모든 차량) 셉니다. "
        "용차는 세 대까지만 쓰는 경우 같은 때 씁니다. 초과한 차량 한 대가 비용 1이며, 0이면 대상 차량 가운데 value대 "
        "이하만 나갑니다."
    )
    kinds = {"value": "count", "vehicles": "indices"}
    default_level = "hard"
    value: int = 1
    vehicles: tuple[int, ...] | None = None


@dataclass(frozen=True)
class FleetMakespanCost(EnterpriseConstraint):
    """Enterprise: how long the whole operation takes. Default: soft, weight 1."""

    name = "fleet_makespan_cost"
    label_en = "Fleet completion time"
    label_ko = "전체 작업 완료 시간"
    description_en = (
        "Seconds from the earliest departure to the latest route end over the vehicles that serve a visit, so "
        "that the whole day's work is finished as early as possible. One unit of cost is one second; 0 means "
        "no vehicle goes out."
    )
    description_ko = (
        "방문을 맡은 차량들 가운데 가장 이른 출발부터 가장 늦은 경로 종료까지의 초입니다. 하루 전체 작업을 가능한 한 "
        "일찍 끝내게 합니다. 1초가 비용 1이며, 0이면 나가는 차량이 없습니다."
    )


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
