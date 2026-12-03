"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`Solver(cfg).solve(plan)`) enables the four core constraints;
the per-vehicle route-policy constraints cost 0 while their parameter is 0. The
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

from .._constraint import Constraint, Level, ListDisruption, Score, score_costs, select, with_always_on

__all__ = [
    "Constraint",
    "DisruptionCost",
    "EnclosingCircleRadiusCost",
    "LatencyCost",
    "Level",
    "MaxEndTimeCost",
    "MaxRouteDurationCost",
    "MaxRouteRadiusCost",
    "MaxStopsCost",
    "MaxTravelTimeCost",
    "MinCapacityUtilizationCost",
    "ProfileForbiddenVisitCost",
    "ProfilePreferredVisitCost",
    "RouteDurationCost",
    "Score",
    "TravelDistanceCost",
    "TravelTimeCost",
    "UnassignedVisitsCost",
    "VehicleBreakCost",
    "VehicleCapacitiesCost",
    "VehicleCapacityCost",
    "VehicleFixedCost",
    "VehicleMaxEndTimeCost",
    "VisitGroupCost",
    "VisitOrderCost",
    "disruption_cost",
    "enclosing_circle_radius_cost",
    "get_constraints",
    "latency_cost",
    "max_end_time_cost",
    "max_route_duration_cost",
    "max_route_radius_cost",
    "max_stops_cost",
    "max_travel_time_cost",
    "min_capacity_utilization_cost",
    "profile_forbidden_visit_cost",
    "profile_preferred_visit_cost",
    "route_duration_cost",
    "score",
    "travel_distance_cost",
    "travel_time_cost",
    "unassigned_visits_cost",
    "vehicle_break_cost",
    "vehicle_capacities_cost",
    "vehicle_capacity_cost",
    "vehicle_fixed_cost",
    "vehicle_max_end_time_cost",
    "visit_group_cost",
    "visit_order_cost",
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
    profile_forbidden_visit_cost,
    profile_preferred_visit_cost,
    visit_group_cost,
    unassigned_visits_cost,
)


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
