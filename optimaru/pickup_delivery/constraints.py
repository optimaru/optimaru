"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`Solver(cfg).solve(plan)`) enables the seven core PDPTW constraints;
the per-vehicle route-policy constraints cost 0 while their parameter is 0. Travel
distance, route duration, latency, the enclosing-circle radius and the squared order
age are opt-in objectives with default weight 0.
This module is the alternative path next to it: pick constraints, change weights, change
levels, shape the cost, and pass the list to `solve_with_constraints`.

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

`parallel_solver_count` applies on the plugin path: every start scores on its own copy
of the picks (in C++, only the `Solver::solve` overload that takes one caller-owned
calculator stays a single start). The request-level move/ruin operators read
the plan, not the calculator, so they still run. They only propose placements that keep
the plan's time windows, capacity and vehicle limits, whatever level a selection scores
those on: with one of them soft or left out, the engine's stop moves are what try plans
that break it.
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


class VehicleCapacityCost(Constraint):
    """Load accumulated along the route above vehicle capacity. Default: hard, weight 1.

    Goods board at the pickup and leave at the matching dropoff, so what must fit
    is the **peak** in between, not the route total. The excess is charged at
    every node where it persists — exactly like a full recompute."""

    name = "vehicle_capacity_cost"
    label_en = "Vehicle capacity"
    label_ko = "차량 용량"
    description_en = (
        "The running load (up at a pickup, down at its dropoff) above the vehicle's capacity, "
        "charged at every stop where the excess persists. One unit of cost is one unit of demand "
        "over capacity at one stop; 0 means no vehicle is ever overloaded."
    )
    description_ko = (
        "픽업에서 늘고 하차에서 줄어드는 적재량이 차량 용량을 넘으면, 초과가 이어지는 정차지마다 그 "
        "초과량을 더합니다. 한 정차지에서 용량을 넘은 수요 1단위가 비용 1이며, 0이면 어떤 차량도 용량을 넘지 않습니다."
    )


class MaxEndTimeCost(Constraint):
    """Minutes (rounded up) by which a stop's service ends after its time window. Default: hard, weight 1.

    It uses **arrival time + service duration** against the stop's `max_end_time`.
    The vehicle's own end of shift is `VehicleMaxEndTimeCost`."""

    name = "max_end_time_cost"
    label_en = "Time window end"
    label_ko = "시간창 마감"
    description_en = (
        "Minutes, rounded up, by which a stop's service (arrival + service duration) finishes after "
        "its time window closes (`max_end_time`). One unit of cost is one late minute at one stop; "
        "0 means every stop finishes in time."
    )
    description_ko = (
        "정차지의 서비스 종료 시각(도착 시각 + 서비스 시간)이 시간창 마감(`max_end_time`)보다 늦은 "
        "시간을 분 단위로 올림해 더합니다. 한 정차지에서 늦은 1분이 비용 1이며, 0이면 모든 정차지의 "
        "서비스가 제시간에 끝납니다."
    )


class TravelTimeCost(Constraint):
    """Driving seconds per vehicle, start depot -> stops (-> end depot). Default: soft, weight 1.

    An idle vehicle drives nothing, so it costs nothing."""

    name = "travel_time_cost"
    label_en = "Travel time"
    label_ko = "운행 시간"
    description_en = (
        "Each vehicle's driving seconds from its `start_depot` through its stops, plus the leg to its "
        "`end_depot` when it has one. One unit of cost is one second of driving; "
        "0 means no vehicle drives."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 정차지들을 거쳐 가는 운행 시간(초)을 더합니다. 도착 "
        "차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 운행 1초가 비용 1이며, 0이면 아무 차량도 운행하지 "
        "않습니다."
    )


class TravelDistanceCost(Constraint):
    """Driving meters per vehicle, start depot -> stops (-> end depot). Default: soft, weight 0 (opt-in).

    Read from the distance matrix of the vehicle's travel profile; an idle vehicle drives nothing.
    Its move previews walk the candidate route (``travel_time_cost`` answers from prefix sums),
    so weighing it in slows the search on long routes."""

    name = "travel_distance_cost"
    label_en = "Travel distance"
    label_ko = "운행 거리"
    description_en = (
        "Each vehicle's driving meters from its `start_depot` through its stops, plus the leg to its "
        "`end_depot` when it has one, from the distances of the vehicle's travel profile. One unit of "
        "cost is one meter; 0 means no vehicle drives. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 정차지들을 거쳐 가는 운행 거리(미터)를 차량의 이동 "
        "프로필 거리로 더합니다. 도착 차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 1미터가 비용 "
        "1이며, 0이면 아무 차량도 운행하지 않습니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 "
        "반영됩니다."
    )


class MaxTravelTimeCost(Constraint):
    """Seconds of driving above the vehicle limit. Default: hard, weight 1."""

    name = "max_travel_time_cost"
    label_en = "Maximum travel time"
    label_ko = "최대 운행 시간"
    description_en = (
        "Driving seconds above the vehicle's `max_travel_time` (the leg to the `end_depot` counts when "
        "there is one). One unit of cost is one second over the limit; 0 means every vehicle "
        "is within its limit or has none."
    )
    description_ko = (
        "차량의 운행 시간이 `max_travel_time`을 넘는 시간(초)을 더합니다(도착 차고지(`end_depot`)가 "
        "있으면 그곳까지의 구간도 셉니다). 한도를 넘은 1초가 비용 1이며, 0이면 모든 차량이 한도 안에 "
        "있거나 한도가 없습니다."
    )


class MaxRouteDurationCost(Constraint):
    """Seconds of vehicle working time, waits and service included, above the limit. Default: hard, weight 1."""

    name = "max_route_duration_cost"
    label_en = "Maximum route duration"
    label_ko = "최대 경로 소요 시간"
    description_en = (
        "Seconds by which a route's duration (departure to route end, waiting and service included; "
        "the leg to the `end_depot` when there is one) exceeds the vehicle's `max_route_duration`. "
        "One unit of cost is one second over the limit; 0 means every route is within its limit or has none."
    )
    description_ko = (
        "출발부터 경로가 끝날 때까지 걸린 시간(대기와 서비스 포함, 도착 차고지(`end_depot`)가 있으면 그곳까지)이 "
        "차량의 `max_route_duration`을 넘는 시간(초)을 더합니다. 넘은 1초가 비용 1이며, 0이면 모든 경로가 한도 "
        "안에 있거나 한도가 없습니다."
    )


class VehicleMaxEndTimeCost(Constraint):
    """Seconds by which the route end passes the vehicle end time. Default: hard, weight 1."""

    name = "vehicle_max_end_time_cost"
    label_en = "Vehicle end time"
    label_ko = "차량 운행 종료 시각"
    description_en = (
        "Seconds by which a route ends (the last stop's departure, or the arrival at the "
        "`end_depot` when there is one) after the vehicle's `max_end_time`. One unit of cost is one second late; "
        "0 means every vehicle finishes in time or has no end time."
    )
    description_ko = (
        "경로가 끝나는 시각(마지막 정차지 출발, 도착 차고지(`end_depot`)가 있으면 그곳 도착)이 차량의 "
        "`max_end_time`을 넘는 시간(초)을 더합니다. 늦은 1초가 비용 1이며, 0이면 모든 차량이 제시간에 끝나거나 "
        "종료 시각이 없습니다."
    )


class MaxStopsCost(Constraint):
    """Pickup/dropoff stops per vehicle above the limit. Default: hard, weight 1."""

    name = "max_stops_cost"
    label_en = "Maximum stops"
    label_ko = "최대 정차 수"
    description_en = (
        "Pickup and dropoff stops above the vehicle's `max_stops` (a request counts as two). One unit "
        "of cost is one stop over the cap; 0 means every vehicle is within its cap. The JSON model "
        "defaults `max_stops` to 20; 0 lifts the cap."
    )
    description_ko = (
        "차량의 픽업·하차 정차 수가 `max_stops`를 넘는 만큼을 더합니다(요청 하나는 정차 두 번). 넘은 정차 "
        "1회가 비용 1이며, 0이면 모든 차량이 한도 안에 있습니다. JSON 모델의 `max_stops` 기본값은 20이고, "
        "0이면 한도가 없습니다."
    )


class MaxRouteRadiusCost(Constraint):
    """Meters of route radius from the vehicle's start depot above the limit. Default: hard, weight 1."""

    name = "max_route_radius_cost"
    label_en = "Maximum route radius"
    label_ko = "최대 경로 반경"
    description_en = (
        "Meters by which the farthest stop's straight-line distance from the vehicle's `start_depot` exceeds "
        "`max_route_radius_meters`. One unit of cost is one meter beyond the radius; 0 means every "
        "stop is inside it or no radius is set."
    )
    description_ko = (
        "출발 차고지(`start_depot`)에서 가장 먼 정차지까지의 직선거리가 `max_route_radius_meters`를 넘는 거리(미터)를 "
        "더합니다. "
        "반경을 벗어난 1미터가 비용 1이며, 0이면 모든 정차지가 반경 안에 있거나 반경이 설정되지 않았습니다."
    )


class EnclosingCircleRadiusCost(Constraint):
    """Radius (meters) of the minimum enclosing circle of a route's stops. Default: soft, weight 0 (opt-in).

    The depots are excluded; give it a weight to prefer compact routes."""

    name = "enclosing_circle_radius_cost"
    label_en = "Enclosing circle radius"
    label_ko = "경로 최소 포함 원 반지름"
    description_en = (
        "Radius in meters of the smallest circle enclosing each route's stops (depots excluded), to "
        "prefer compact routes. One unit of cost is one meter; 0 for a route with fewer than two stops. "
        "Opt-in: the default weight is 0."
    )
    description_ko = (
        "경로마다 정차지(차고지 제외)를 모두 담는 가장 작은 원의 반지름(미터)을 더해, 좁은 범위에 모인 "
        "경로를 선호하게 합니다. 1미터가 비용 1이며, 정차지가 둘 미만인 경로는 0입니다. 기본 가중치가 "
        "0이므로 가중치를 주어야 점수에 반영됩니다."
    )


class MinCapacityUtilizationCost(Constraint):
    """Shortfall of used vehicles below the target minimum load. Default: soft, weight 1."""

    name = "min_capacity_utilization_cost"
    label_en = "Minimum capacity utilization"
    label_ko = "최소 적재율"
    description_en = (
        "For each used vehicle, how far its delivered demand (the sum of its pickups) falls short of "
        "`capacity * min_load_ratio`. One unit of cost is one unit of demand short; 0 means every used "
        "vehicle reaches its target or has none."
    )
    description_ko = (
        "운행하는 차량마다 실어 나른 수요(픽업 수요의 합)가 `capacity * min_load_ratio` 목표에 못 미치는 "
        "양을 더합니다. 모자란 수요 1단위가 비용 1이며, 0이면 운행하는 모든 차량이 목표를 채우거나 목표가 "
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
        "가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )


class LatencyCost(Constraint):
    """Sum of the times taken to reach each stop. Default: soft, weight 0 (opt-in)."""

    name = "latency_cost"
    label_en = "Latency"
    label_ko = "누적 도착 시간"
    description_en = (
        "The time from each vehicle's departure to its arrival at every stop, summed over the stops. "
        "One unit of cost is one second; 0 means no stop is served. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량이 출발한 뒤 각 정차지에 도착하기까지 걸린 시간을 모든 정차지에 대해 더합니다. 1초가 비용 "
        "1이며, 방문하는 정차지가 없으면 0입니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )


class SquaredOrderAgeCost(Constraint):
    """Squared seconds from each order to its dropoff finishing. Default: soft, weight 0 (opt-in).

    Only dropoffs count, and each request counts on its own, so one very late
    order costs more than several slightly late ones. An unassigned request is
    charged as if finished an hour into the plan: otherwise leaving out the
    oldest orders would be the cheapest thing to do. It is an order *age*, not
    lateness past a due time. The square is part of the raw cost, so an
    exponent compounds it (exponent 2 gives a 4th power)."""

    name = "squared_order_age_cost"
    label_en = "Squared order age"
    label_ko = "주문 경과 시간 제곱"
    description_en = (
        "For every request, the squared seconds from its `order_time` to the end of its dropoff, so "
        "one very old order costs more than several slightly old ones. An unassigned request is charged "
        "as if its dropoff finished one hour into the plan. One unit of cost is one second squared; 0 "
        "only when every dropoff finishes at its order time. Opt-in: the default weight is 0."
    )
    description_ko = (
        "요청마다 `order_time`부터 하차가 끝날 때까지 걸린 시간(초)의 제곱을 더하므로, 아주 오래 기다린 "
        "주문 하나가 조금씩 기다린 주문 여럿보다 비용이 큽니다. 배정되지 않은 요청은 계획 시작 1시간 뒤에 하차가 끝난 "
        "것으로 계산합니다. 1초의 제곱이 비용 1이며, 모든 하차가 주문 시각에 끝날 때만 0입니다. 기본 "
        "가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )


class VehicleFixedCost(Constraint):
    """Fixed cost of every vehicle used at least once. Default: soft, weight 1."""

    name = "vehicle_fixed_cost"
    label_en = "Vehicle fixed cost"
    label_ko = "차량 고정비"
    description_en = (
        "Adds `Vehicle.fixed_cost` for every vehicle that serves at least one stop. One unit of cost "
        "is one unit of fixed cost; 0 means no vehicle with a fixed cost is used."
    )
    description_ko = (
        "정차지를 하나라도 맡은 차량마다 `Vehicle.fixed_cost`를 더합니다. 고정비 1단위가 비용 1이며, "
        "0이면 고정비가 있는 차량을 하나도 쓰지 않습니다."
    )


class PinnedStopsCost(Constraint):
    """Routes that do not start with their vehicle's pinned stops. Default: hard, weight 1e12.

    Each misplaced stop counts once. Silent for a vehicle that pins nothing. The weight is far above
    what the other hard constraints total on real input, so no trade between them moves a pinned stop."""

    name = "pinned_stops_cost"
    label_en = "Pinned stops"
    label_ko = "고정 정차지"
    description_en = (
        "Positions at the start of a route that do not hold the vehicle's pinned stops, in order. One "
        "unit of cost is one misplaced pinned stop; 0 means every route starts with its pinned stops. "
        "The weight 1e12 keeps any trade between other hard constraints from moving a pinned stop."
    )
    description_ko = (
        "경로 앞부분에서 차량의 고정 정차지가 정해진 순서대로 놓이지 않은 자리를 셉니다. 어긋난 고정 "
        "정차지 하나가 비용 1이며, 0이면 모든 경로가 고정 정차지로 시작합니다. 가중치가 1e12로 매우 커서, "
        "다른 하드 규칙의 위반을 줄이려고 고정 정차지를 옮기는 일이 생기지 않습니다."
    )


class RequiredVehicleCost(Constraint):
    """Requests off the vehicle they must ride on. Default: hard, weight 1000.

    Unassigned counts once and another vehicle twice, so a request with no place on its vehicle waits.
    Where on the route the request goes stays free."""

    name = "required_vehicle_cost"
    label_en = "Required vehicle"
    label_ko = "지정 차량"
    description_en = (
        "Requests that are not on their `required_vehicle`: 1 while unassigned, 2 on another vehicle, "
        "so a request with no room on its vehicle waits rather than rides the wrong one. 0 means every "
        "bound request rides its vehicle."
    )
    description_ko = (
        "지정 차량(`required_vehicle`)에 배정되지 않은 요청을 셉니다. 미배정이면 1, 다른 차량에 배정되면 "
        "2이므로, 지정 차량에 자리가 없는 요청은 다른 차량에 배정되지 않고 미배정으로 남습니다. 0이면 "
        "차량이 지정된 요청이 모두 그 차량에 배정됩니다."
    )


class ProfileForbiddenRequestCost(Constraint):
    """Stops of requests carried by a vehicle whose profile forbids them. Default: hard, weight 1000; always on.

    `TravelProfile.forbidden_requests` names the requests a vehicle on the profile may not
    carry. A forbidden request carried whole costs 2, one unit per stop. Every solve scores
    this constraint hard, listed or not: on a plan with forbidden requests, a selection
    without a hard instance of it at a weight above 0 gets one at its defaults, beside any
    softer or weight-0 pick, which scores as picked but does not switch the rule off. Leaving a request unassigned costs
    only medium, so one that no vehicle may carry waits. Engine-only (no CP-SAT plugin)."""

    name = "profile_forbidden_request_cost"
    label_en = "Forbidden requests"
    label_ko = "운송 불가 요청"
    description_en = (
        "Stops of requests that a vehicle carries although its travel profile lists them in "
        "`forbidden_requests`, such as a load the vehicle cannot take. Each such stop adds 1 to the cost, "
        "so a whole request counts 2; 0 means every vehicle carries only requests it may. Always scored, "
        "even when a constraint list leaves it out."
    )
    description_ko = (
        "차량에 배정된 요청이 이동 프로필의 `forbidden_requests`에 있으면 정차지마다 비용 1을 더합니다. "
        "픽업과 배송이 모두 배정된 요청의 비용은 2입니다. 비용이 0이면 모든 차량에 운송 가능한 요청만 배정된 것입니다. "
        "제약 조건 목록에서 생략해도 항상 적용됩니다."
    )


class ProfilePreferredRequestCost(Constraint):
    """Stops of preferred requests on a vehicle whose profile does not prefer them. Default: soft, weight 300.

    `TravelProfile.preferred_requests` names the requests that should go to a vehicle on the
    profile. A request some vehicle's profile prefers costs one unit per stop on a vehicle
    whose profile does not prefer it, 2 for the whole request; an unassigned request is left
    to `unassigned_requests_cost`. At weight 300 per stop against `travel_time_cost`'s 1 per
    driving second, a vehicle that does not prefer a request takes it only when that saves
    more than ten minutes of driving. A request whose vehicles drive on a profile with
    preferred requests needs this constraint among its constraints (ValueError otherwise);
    a profile no vehicle drives on prefers nothing. Engine-only (no CP-SAT plugin)."""

    name = "profile_preferred_request_cost"
    label_en = "Preferred requests"
    label_ko = "선호 요청"
    description_en = (
        "Stops of requests that some vehicle's travel profile lists in `preferred_requests` but that a "
        "vehicle whose profile does not prefer them carries. Each such stop adds 1 to the cost, so a whole "
        "request counts 2; 0 means every preferred request rides a vehicle that prefers it, or stays "
        "unassigned. The default weight, 300 per stop, trades one such request for ten minutes of driving."
    )
    description_ko = (
        "어느 차량의 이동 프로필에든 `preferred_requests`로 지정된 요청을 해당 요청을 선호하지 않는 차량에 "
        "배정하면 정차지마다 비용 1을 더합니다. 픽업과 배송이 모두 배정된 요청의 비용은 2입니다. "
        "비용이 0이면 각 선호 요청이 해당 요청을 선호하는 차량에 배정되었거나 미배정 상태입니다. "
        "기본 가중치에서는 요청 하나의 가중 비용이 주행 시간 10분의 비용과 같습니다."
    )


class PairedRequestCost(Constraint):
    """Requests with only one node on a route. Default: hard, weight 1000.

    Half a delivery is worse than none — goods get loaded and never dropped off,
    or dropped off from nowhere. Structural on the CP-SAT reference (hard only)."""

    name = "paired_request_cost"
    label_en = "Paired request"
    label_ko = "요청 짝 맞춤"
    description_en = (
        "Requests with only one of their pickup and dropoff routed. One unit of cost is one "
        "half-routed request; 0 means every request is routed whole or not at all."
    )
    description_ko = (
        "픽업과 하차 가운데 하나만 경로에 들어간 요청을 셉니다. 반쪽만 배정된 요청 하나가 비용 1이며, "
        "0이면 모든 요청의 픽업과 하차가 함께 배정되거나 함께 빠져 있습니다."
    )


class SameVehicleCost(Constraint):
    """Requests whose pickup and dropoff ride on **different** vehicles. Default: hard, weight 1000.

    Nobody hands goods over midway, so both nodes must travel together.
    Silent when only one or neither is assigned — `paired_request_cost` and
    `unassigned_requests_cost` value those. Structural on the CP-SAT reference (hard only)."""

    name = "same_vehicle_cost"
    label_en = "Same vehicle"
    label_ko = "같은 차량"
    description_en = (
        "Requests whose pickup and dropoff ride on different vehicles. One unit of cost is one split "
        "request; 0 means every routed request stays on one vehicle."
    )
    description_ko = (
        "픽업과 하차가 서로 다른 차량에 배정된 요청을 셉니다. 나뉜 요청 하나가 비용 1이며, 0이면 배정된 "
        "모든 요청의 픽업과 하차가 같은 차량에 있습니다."
    )


class PickupBeforeDropoffCost(Constraint):
    """Requests whose dropoff precedes the pickup on the same route. Default: hard, weight 1000.

    Only looks at both nodes on the same vehicle — split cases are valued by
    `same_vehicle_cost`. Structural on the CP-SAT reference (hard only)."""

    name = "pickup_before_dropoff_cost"
    label_en = "Pickup before dropoff"
    label_ko = "픽업 후 하차"
    description_en = (
        "Requests whose dropoff comes before their pickup on the same route. One unit of cost is one "
        "reversed request; 0 means every pickup precedes its dropoff."
    )
    description_ko = (
        "같은 경로에서 하차가 픽업보다 앞에 놓인 요청을 셉니다. 순서가 뒤바뀐 요청 하나가 비용 1이며, "
        "0이면 모든 픽업이 하차보다 먼저입니다."
    )


class RequestGroupCost(Constraint):
    """Grouped requests that are apart from the rest of their group. Default: hard, weight 1000.

    The requests of a `group` are one job: they ride one vehicle together, or all wait.
    A request is where its pickup is — on a vehicle, or on none. Engine-only (no CP-SAT plugin)."""

    name = "request_group_cost"
    label_en = "Request group"
    label_ko = "요청 묶음"
    description_en = (
        "Requests that are not where most of their `group` is: on another vehicle, or left unassigned "
        "while the others ride (or riding while the others wait). One unit of cost is one such request; "
        "0 means every group rides one vehicle together or waits together."
    )
    description_ko = (
        "같은 묶음(`group`)의 요청 가운데 묶음의 다수와 떨어져 있는 요청을 셉니다. 다른 차량에 배정됐거나, "
        "나머지는 배정됐는데 혼자 미배정이거나 그 반대인 요청 하나가 비용 1이며, 0이면 모든 묶음이 한 차량에 "
        "함께 배정되거나 함께 미배정으로 남습니다."
    )


class UnassignedRequestsCost(Constraint):
    """Service minutes of requests with **neither** node assigned. Default: medium, weight 1.

    Dropping a long job hurts more than dropping a short one, and every request left out
    costs 1 at least, so one whose stops have no service time is not free to drop. Half-assigned
    requests are not counted here — `paired_request_cost` values them at the hard
    level. The weight is in medium units; the domain folds the medium level into
    the engine soft level as `medium * 10^9`."""

    name = "unassigned_requests_cost"
    label_en = "Unassigned requests"
    label_ko = "미배정 요청"
    description_en = (
        "Service minutes (pickup plus dropoff, rounded down, 1 per request at least) of the requests "
        "left entirely unrouted, on the medium level. One unit of cost is one minute; 0 means no "
        "request is left out. A "
        "half-routed request is counted by `paired_request_cost` instead."
    )
    description_ko = (
        "경로에 전혀 들어가지 않은 요청의 서비스 시간(픽업과 하차 합, 분 단위 내림, 요청마다 최소 1)을 "
        "미디엄 수준에서 더합니다. 1분이 비용 1이며, 0이면 빠진 요청이 없습니다. 반쪽만 배정된 요청은 "
        "`paired_request_cost`가 셉니다."
    )


class DisruptionCost(ListDisruption):
    """Stops on another vehicle than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `PdpSolution` (or its dict), matched by vehicle
    and stop id: per vehicle, the stops (pickups and dropoffs) its reference route held that left it (to
    another vehicle, or unassigned). ``predecessor_weight`` adds that much per stop whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Stops (pickups and dropoffs) routed on another vehicle than in the reference plan, or left unassigned, "
        "counted at the vehicle they left; with predecessor_weight, also that much per stop whose predecessor "
        "(the stop before it, or the depot) changed. Stops the reference does not route never count; 0 means "
        "every route keeps its reference stops."
    )
    description_ko = (
        "기준 계획과 다른 차량에 배정되었거나 미배정으로 남은 정차지(픽업과 하차)의 수로, 정차지가 떠난 "
        "차량에서 셉니다. predecessor_weight를 주면 바로 앞 정차지(또는 출발 차고지)가 바뀐 정차지마다 "
        "그만큼 더합니다. 기준 계획에서 경로에 없던 정차지는 세지 않으며, 0이면 모든 경로가 기준 계획의 "
        "정차지를 그대로 유지합니다."
    )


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


@dataclass(frozen=True)
class MaxRideTimeCost(EnterpriseConstraint):
    """Enterprise: time a load spends on board beyond its limit. Default: hard, weight 1."""

    name = "max_ride_time_cost"
    label_en = "Maximum ride time"
    label_ko = "최대 탑승 시간"
    description_en = (
        "Seconds a request spends on board, from its pickup to its dropoff, beyond the limit: max_seconds, or "
        "max_detour_ratio times the direct driving time between the two stops, whichever is smaller when both "
        "are set. For passengers, fresh food and other loads that must not ride around. One unit of cost is one "
        "second over; 0 means every request arrives within its limit."
    )
    description_ko = (
        "요청이 픽업부터 하차까지 차에 머문 시간 가운데 한도를 넘긴 초입니다. 한도는 max_seconds, 또는 두 지점 사이 직행 "
        "운전 시간의 max_detour_ratio배이며, 둘 다 주면 작은 쪽입니다. 승객, 신선 식품처럼 오래 돌면 안 되는 짐에 씁니다. "
        "1초 초과가 비용 1이며, 0이면 모든 요청이 한도 안에 도착합니다."
    )
    kinds = {"max_seconds": "amount", "max_detour_ratio": "positive"}
    default_level = "hard"
    max_seconds: float | None = None
    max_detour_ratio: float | None = None


@dataclass(frozen=True)
class LastInFirstOutCost(EnterpriseConstraint):
    """Enterprise: dropoffs whose load is not on top. Default: hard, weight 1."""

    name = "last_in_first_out_cost"
    label_en = "Last in, first out"
    label_ko = "후입선출 적재"
    description_en = (
        "Dropoffs whose load is not the last one loaded among those still on board, so that a rear-loaded "
        "vehicle never has to move other loads to reach it. One unit of cost is one such dropoff; 0 means "
        "every load comes off in reverse loading order."
    )
    description_ko = (
        "내리는 짐이 차에 남은 짐 가운데 마지막에 실은 것이 아닌 하차를 셉니다. 뒤에서 싣는 차량이 다른 짐을 옮기지 "
        "않고 꺼낼 수 있게 합니다. 그런 하차 하나가 비용 1이며, 0이면 모든 짐이 실은 순서의 반대로 내려집니다."
    )
    default_level = "hard"


@dataclass(frozen=True)
class IncompatibleRequestsCost(EnterpriseConstraint):
    """Enterprise: pairs of requests on board at the same time. Default: hard, weight 1."""

    name = "incompatible_requests_cost"
    label_en = "Incompatible loads"
    label_ko = "동시 적재 불가"
    description_en = (
        "Pairs of requests that must not be on board together, such as food and chemicals. They may ride the "
        "same vehicle one after the other. One unit of cost is one listed pair on board at once; 0 means no "
        "vehicle ever carries both loads of a pair."
    )
    description_ko = (
        "함께 실려 있으면 안 되는 요청의 쌍입니다(예: 식품과 화학 제품). 같은 차량이 차례로 나르는 것은 됩니다. "
        "쌍 하나가 동시에 실리면 비용 1이며, 0이면 어느 차량도 쌍의 두 짐을 함께 싣지 않습니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (request, request): positions in plan.deliveries


@dataclass(frozen=True)
class WorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of one measure of work across the vehicles. Default: soft, weight 1."""

    name = "workload_balance_cost"
    label_en = "Workload balance"
    label_ko = "업무량 균형"
    description_en = (
        "The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration "
        "or driving time (seconds), driving distance (meters), stops, or requests. One unit of cost is one unit "
        "of that measure; 0 means every counted vehicle does the same amount of work."
    )
    description_ko = (
        "대상 차량 가운데 가장 바쁜 차량과 가장 한가한 차량의 차이를 고른 기준으로 잽니다: 경로 시간이나 운전 시간(초), "
        "운전 거리(미터), 정차 수, 요청 수. 그 기준의 1이 비용 1이며, 0이면 대상 차량의 업무량이 모두 같습니다."
    )
    kinds = {
        "measure": ("route_duration", "travel_time", "travel_distance", "stops", "requests"),
        "vehicles": "indices",
        "used_only": "flag",
    }
    measure: str = "route_duration"
    vehicles: tuple[int, ...] | None = None  # positions in plan.vehicles; None = every vehicle
    used_only: bool = True  # leave out the vehicles that serve no request


@dataclass(frozen=True)
class MaxWaitingTimeCost(EnterpriseConstraint):
    """Enterprise: waiting before a time window opens, beyond a limit. Default: soft, weight 1."""

    name = "max_waiting_time_cost"
    label_en = "Waiting time limit"
    label_ko = "대기 시간 제한"
    description_en = (
        "Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. Waiting "
        "with a load on board is counted with_load_factor times. One unit of cost is one second over; 0 means "
        "no stop makes the driver wait longer than the limit."
    )
    description_ko = (
        "정차지에서 시간 창이 열리기를 기다린 시간 가운데 정차마다 max_seconds를 넘긴 초입니다. 짐을 실은 채 기다린 "
        "시간은 with_load_factor배로 셉니다. 1초 초과가 비용 1이며, 0이면 어느 정차지에서도 한도보다 오래 기다리지 않습니다."
    )
    kinds = {"max_seconds": "amount", "with_load_factor": "amount"}
    max_seconds: float = 1800.0
    with_load_factor: float = 1.0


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
    regular_end_seconds: float | None = None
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
    load_factor: float = 0.0


@dataclass(frozen=True)
class TerritoryCost(EnterpriseConstraint):
    """Enterprise: requests served outside the vehicle's territories. Default: soft, weight 1."""

    name = "territory_cost"
    label_en = "Territory"
    label_ko = "담당 구역"
    description_en = (
        "Requests served by a vehicle whose territories do not include the request's zone. A request without "
        "a zone, or a vehicle without territories, is never counted. One unit of cost is one such request; 0 "
        "means every vehicle stays in its own territories."
    )
    description_ko = (
        "요청의 구역이 차량의 담당 구역에 없는데 그 차량이 맡은 요청을 셉니다. 구역이 없는 요청이나 담당 구역이 없는 "
        "차량은 세지 않습니다. 그런 요청 하나가 비용 1이며, 0이면 모든 차량이 자기 구역 안에서만 일합니다."
    )
    kinds = {"request_zones": "index_labels", "vehicle_zones": "index_labels"}
    request_zones: tuple[tuple[int, str], ...] = ()  # (request, zone)
    vehicle_zones: tuple[tuple[int, str], ...] = ()  # (vehicle, zone); a vehicle may have several


@dataclass(frozen=True)
class SeparateVehicleRequestsCost(EnterpriseConstraint):
    """Enterprise: listed pairs of requests served by one vehicle. Default: hard, weight 1."""

    name = "separate_vehicle_requests_cost"
    label_en = "Requests on separate vehicles"
    label_ko = "요청 차량 분리"
    description_en = (
        "Pairs of requests that must not be served by the same vehicle at all, even one after the other, such "
        "as loads of competing customers. A request is served by the vehicle that picks it up. One unit of "
        "cost is one listed pair on one vehicle; 0 means every pair is split over two vehicles."
    )
    description_ko = (
        "한 차량이 차례로 싣더라도 같이 맡으면 안 되는 요청 쌍을 셉니다. 경쟁 관계인 고객의 화물 같은 경우입니다. "
        "요청은 수거를 맡은 차량의 것입니다. 한 차량에 오른 쌍 하나가 비용 1이며, 0이면 모든 쌍이 서로 다른 차량에 나뉩니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (request, request): positions in plan.deliveries


@dataclass(frozen=True)
class DirectShipmentCost(EnterpriseConstraint):
    """Enterprise: requests with another stop between pickup and dropoff. Default: hard, weight 1."""

    name = "direct_shipment_cost"
    label_en = "Direct shipment"
    label_ko = "직송"
    description_en = (
        "Requests whose vehicle makes any other stop between their pickup and their dropoff, for loads that "
        "must go straight to their destination. requests lists them (None = every request). One unit of cost "
        "is one such request; 0 means every listed request is driven directly."
    )
    description_ko = (
        "수거와 하차 사이에 차량이 다른 정지를 들르는 요청을 셉니다. 목적지로 곧장 가야 하는 화물에 씁니다. "
        "requests에 대상 요청을 적습니다(None이면 모든 요청). 그런 요청 하나가 비용 1이며, 0이면 적은 요청이 모두 직행합니다."
    )
    kinds = {"requests": "indices"}
    default_level = "hard"
    requests: tuple[int, ...] | None = None  # positions in plan.deliveries; None = every request


@dataclass(frozen=True)
class FirstInFirstOutCost(EnterpriseConstraint):
    """Enterprise: dropoffs out of pickup order. Default: hard, weight 1."""

    name = "first_in_first_out_cost"
    label_en = "First in, first out"
    label_ko = "선입선출 하차"
    description_en = (
        "Dropoffs whose load is not the earliest one loaded among those still on board, so that loads leave "
        "a vehicle in the order they came on (a conveyor or a front-to-back bay). One unit of cost is one "
        "such dropoff; 0 means every load comes off in loading order."
    )
    description_ko = (
        "아직 실려 있는 짐 가운데 가장 먼저 실은 것이 아닌 짐을 내리는 하차를 셉니다. 실은 순서대로 내려야 하는 차량"
        "(컨베이어식, 앞에서 뒤로 채우는 적재함)에 씁니다. 그런 하차 하나가 비용 1이며, 0이면 모든 짐이 실은 순서대로 내립니다."
    )
    default_level = "hard"


@dataclass(frozen=True)
class SoftDeadlineCost(EnterpriseConstraint):
    """Enterprise: lateness of a dropoff past a soft deadline, weighted per request. Default: soft, weight 1."""

    name = "soft_deadline_cost"
    label_en = "Soft deadline"
    label_ko = "희망 도착 기한"
    description_en = (
        "Seconds a request's dropoff starts after its soft deadline (seconds on the plan's clock, like the "
        "time windows), times the request's priority in priorities (1 when not listed). Unlike a time window, "
        "being late is allowed but costs. One unit of cost is one weighted second late; 0 means every "
        "deadline is met."
    )
    description_ko = (
        "요청의 하차가 희망 기한(시간 창과 같은 기준의 초) 뒤에 시작한 초에 priorities의 우선순위(없으면 1)를 곱합니다. "
        "시간 창과 달리 늦어도 되지만 비용이 듭니다. 가중한 1초 지연이 비용 1이며, 0이면 모든 기한을 지킵니다."
    )
    kinds = {"deadlines": "index_numbers", "priorities": "index_numbers"}
    deadlines: tuple[tuple[int, float], ...] = ()  # (request, seconds)
    priorities: tuple[tuple[int, float], ...] = ()  # (request, multiplier)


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
        "(waiting at a stop for its window to open). The defaults are four and a half hours and 45 minutes. "
        "One unit of cost is one second over; 0 means no driver drives longer than the limit without resting."
    )
    description_ko = (
        "마지막으로 min_rest_seconds 이상 쉰 뒤(정지에서 시간 창을 기다린 대기) max_driving_seconds를 넘겨 운전한 "
        "초입니다. 기본값은 4시간 30분과 45분입니다. 1초 초과가 비용 1이며, 0이면 아무도 쉬지 않고 한도보다 오래 운전하지 않습니다."
    )
    kinds = {"max_driving_seconds": "positive", "min_rest_seconds": "positive"}
    default_level = "hard"
    max_driving_seconds: float = 16200.0
    min_rest_seconds: float = 2700.0


@dataclass(frozen=True)
class DriverConsistencyCost(EnterpriseConstraint):
    """Enterprise: requests served by a different vehicle than last time. Default: soft, weight 1."""

    name = "driver_consistency_cost"
    label_en = "Driver consistency"
    label_ko = "담당 기사 유지"
    description_en = (
        "Requests picked up by another vehicle than the one listed for them in previous_vehicle, so that "
        "customers keep the driver they know. One unit of cost is one such request; 0 means every listed "
        "request keeps its vehicle."
    )
    description_ko = (
        "previous_vehicle에 적힌 차량이 아닌 다른 차량이 수거한 요청을 셉니다. 고객이 익숙한 기사를 계속 만나게 합니다. "
        "그런 요청 하나가 비용 1이며, 0이면 적힌 요청이 모두 같은 차량에 남습니다."
    )
    kinds = {"previous_vehicle": "index_pairs"}
    previous_vehicle: tuple[tuple[int, int], ...] = ()  # (request, vehicle)


@dataclass(frozen=True)
class MinStopsCost(EnterpriseConstraint):
    """Enterprise: stops a used vehicle falls short of a minimum. Default: soft, weight 1."""

    name = "min_stops_cost"
    label_en = "Minimum stops"
    label_ko = "최소 정지 수"
    description_en = (
        "Stops a vehicle that is used falls short of its minimum: min_stops for every vehicle, or a minimum "
        "of its own in per_vehicle, so that no driver is sent out for too little work. A vehicle without "
        "stops is not counted. One unit of cost is one missing stop; 0 means every used vehicle has enough."
    )
    description_ko = (
        "쓰이는 차량의 정지 수가 최소치에 모자란 만큼입니다. 최소치는 모든 차량에 같은 min_stops이거나 per_vehicle에 "
        "적은 차량별 값입니다. 너무 적은 일로 기사를 내보내지 않게 합니다. 정지가 없는 차량은 세지 않습니다. "
        "모자란 정지 하나가 비용 1이며, 0이면 쓰이는 모든 차량이 최소치를 채웁니다."
    )
    kinds = {"min_stops": "whole", "per_vehicle": "index_numbers"}
    min_stops: int = 4  # two requests
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, stops)


@dataclass(frozen=True)
class WaitingTimeCost(EnterpriseConstraint):
    """Enterprise: every second a vehicle waits at a stop, at a rate per vehicle. Default: soft, weight 1."""

    name = "waiting_time_cost"
    label_en = "Waiting time"
    label_ko = "대기 시간"
    description_en = (
        "Seconds the vehicles wait at stops for a time window to open, each times its vehicle's rate (rate "
        "for every vehicle, or a rate of its own in per_vehicle), so that idle time is priced apart from "
        "driving. One unit of cost is one second waited at rate 1; 0 means no vehicle waits."
    )
    description_ko = (
        "차량이 정지에서 시간 창이 열리기를 기다린 초에 그 차량의 단가(모든 차량에 같은 rate, 또는 per_vehicle의 "
        "차량별 값)를 곱합니다. 대기 시간을 운전 시간과 따로 값 매깁니다. 단가 1에서 1초 대기가 비용 1이며, 0이면 "
        "어느 차량도 기다리지 않습니다."
    )
    kinds = {"rate": "amount", "per_vehicle": "index_numbers"}
    rate: float = 1.0
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, rate)


@dataclass(frozen=True)
class RequestVehicleCost(EnterpriseConstraint):
    """Enterprise: a cost for each listed (request, vehicle) assignment. Default: soft, weight 1."""

    name = "request_vehicle_cost"
    label_en = "Request-vehicle cost"
    label_ko = "요청·차량별 비용"
    description_en = (
        "The sum of the costs listed in costs as (request, vehicle, cost) for every request picked up by that "
        "vehicle: a carrier's fee per order, or a ranking of which driver suits which customer. A pair that is "
        "not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no listed "
        "assignment is used."
    )
    description_ko = (
        "costs에 (요청, 차량, 비용)으로 적은 값을, 그 차량이 수거한 요청마다 더합니다. 운송사의 건당 요금이나 어느 "
        "기사가 어느 고객에 맞는지의 순위에 씁니다. 적지 않은 조합은 비용이 없습니다. 적은 비용의 1이 비용 1이며, "
        "0이면 적은 조합이 하나도 쓰이지 않습니다."
    )
    kinds = {"costs": "index_pair_numbers"}
    costs: tuple[tuple[int, int, float], ...] = ()  # (request, vehicle, cost)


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
