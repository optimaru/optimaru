"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`op.solve(solution)`) enables all four constraints at their default
weights. This module is the alternative path next to it: pick constraints, change weights,
change levels, shape the cost, and pass the list to `solve(solution, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.order_picking as op
    from optimaru.order_picking.constraints import (
        DistanceFromLastPickTaskToPathOriginCost, DistanceFromPreviousPickTaskCost,
        OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints,
    )

    op.solve(solution, constraints=get_constraints())           # the defaults as-is
    op.solve(solution, constraints=[                            # picked
        TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``trolley_capacity_cost``
is ``TrolleyCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (OrderSplitByTrolleyCost 1000, the other three 1);
               ``op.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping per trolley: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per trolley; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a trolley below the offset — an empty
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (``TrolleyCapacityCost`` by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The walk plus the square of every meter beyond
100 m per trolley::

    op.solve(solution, constraints=[
        TrolleyCapacityCost(),
        DistanceFromPreviousPickTaskCost(),
        DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),
        DistanceFromLastPickTaskToPathOriginCost(),
        OrderSplitByTrolleyCost(),
    ])

``op.constraint_costs(solution, picks)`` keys the second pick
``"distance_from_previous_pick_task_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``TrolleyCapacityCost`` -> ``trolley_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`op.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

Two knobs do not apply on the plugin path: `parallel_solver_count`
(a caller-owned calculator cannot be cloned into workers) and `custom_moves.order_consolidate`
(that operator reads the monolithic calculator's live volume table). Details are in
the comments of `cpp/op/solver.hpp`.
"""

from dataclasses import dataclass

from .._constraint import Constraint, EnterpriseConstraint, Level, ListDisruption, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

__all__ = [
    "Constraint",
    "DisruptionCost",
    "DistanceFromLastPickTaskToPathOriginCost",
    "DistanceFromPreviousPickTaskCost",
    "Level",
    "MaxOrdersPerTrolleyCost",
    "MaxPicksPerTrolleyCost",
    "MaxTrolleyDistanceCost",
    "MaxTrolleyDurationCost",
    "MinTrolleyLoadCost",
    "OrderCompletionTimeCost",
    "OrderDeadlineCost",
    "OrderSplitByTrolleyCost",
    "PickPrecedenceCost",
    "PickZoneCost",
    "PriorityOrderCost",
    "Score",
    "TrolleyCapacityCost",
    "TrolleyMixingCost",
    "TrolleyWeightCost",
    "TrolleyWorkloadBalanceCost",
    "disruption_cost",
    "distance_from_last_pick_task_to_path_origin_cost",
    "distance_from_previous_pick_task_cost",
    "enterprise_constraints",
    "get_constraints",
    "max_orders_per_trolley_cost",
    "max_picks_per_trolley_cost",
    "max_trolley_distance_cost",
    "max_trolley_duration_cost",
    "min_trolley_load_cost",
    "order_completion_time_cost",
    "order_deadline_cost",
    "order_split_by_trolley_cost",
    "pick_precedence_cost",
    "pick_zone_cost",
    "priority_order_cost",
    "score",
    "trolley_capacity_cost",
    "trolley_mixing_cost",
    "trolley_weight_cost",
    "trolley_workload_balance_cost",
]


class TrolleyCapacityCost(Constraint):
    """Buckets a trolley is short of. Default: hard, weight 1.

    Orders never share buckets, so bucket counts round up the volume of **each
    order** on the trolley — that rounding is exactly why splitting an order over
    several trolleys wastes capacity."""

    name = "trolley_capacity_cost"
    label_en = "Trolley bucket capacity"
    label_ko = "트롤리 버킷 용량"
    description_en = (
        "Buckets a trolley needs beyond the buckets it carries. Each order on the trolley "
        "rounds its own volume up to whole buckets (orders never share a bucket). One unit "
        "of cost is one missing bucket on one trolley; 0 means every trolley has enough buckets."
    )
    description_ko = (
        "트롤리에 필요한 버킷 수가 실제로 실은 버킷 수를 넘는 만큼을 더합니다. 주문끼리는 버킷을 "
        "나눠 쓰지 않으므로 트롤리 위의 주문마다 부피를 버킷 단위로 올림해 셉니다. 모자란 버킷 "
        "1개가 비용 1이며, 0이면 모든 트롤리의 버킷이 충분합니다."
    )


class DistanceFromPreviousPickTaskCost(Constraint):
    """Travel distance from each pick to the next. Default: soft, weight 1.

    For the first pick, the trolley's parking spot stands in as the "previous location"."""

    name = "distance_from_previous_pick_task_cost"
    label_en = "Distance between picks"
    label_ko = "피킹 지점 간 이동 거리"
    description_en = (
        "The distance a trolley travels from its start location to its first pick and from "
        "each pick to the next, in meters (the way back is a separate constraint). One unit "
        "of cost is one meter; 0 means no trolley has to travel to its picks."
    )
    description_ko = (
        "트롤리가 출발 위치에서 첫 피킹 지점까지, 그리고 피킹 지점에서 다음 피킹 지점까지 이동하는 "
        "거리(미터)를 더합니다(돌아오는 길은 별도 제약입니다). 1미터가 비용 1이며, 0이면 어떤 "
        "트롤리도 피킹하러 이동할 필요가 없습니다."
    )


class DistanceFromLastPickTaskToPathOriginCost(Constraint):
    """Distance from the last pick back to the starting point. Default: soft, weight 1.

    An empty trolley never leaves, so it costs nothing."""

    name = "distance_from_last_pick_task_to_path_origin_cost"
    label_en = "Distance back to the start"
    label_ko = "출발 위치로 돌아오는 거리"
    description_en = (
        "The distance from a trolley's last pick back to its start location, in meters. "
        "One unit of cost is one meter; 0 means every trolley ends its round where it "
        "started (an empty trolley never leaves)."
    )
    description_ko = (
        "트롤리의 마지막 피킹 지점에서 출발 위치로 돌아오는 거리(미터)를 더합니다. 1미터가 비용 1이며, "
        "0이면 모든 트롤리가 출발한 곳에서 피킹을 마칩니다(빈 트롤리는 출발하지 않습니다)."
    )


class OrderSplitByTrolleyCost(Constraint):
    """Number of (order, trolley) pairs. Default: soft, weight 1000.

    An order shared by three trolleys costs three times one carried by a single
    trolley. Deliberately expensive relative to the distance terms — orders arriving
    in pieces become a packing problem downstream. Unlike the other constraints the
    raw cost is never 0 while picks are assigned: an order carried whole by one
    trolley still counts 1."""

    name = "order_split_by_trolley_cost"
    label_en = "Order-trolley pairs (order splits)"
    label_ko = "주문-트롤리 쌍(주문 분할)"
    description_en = (
        "The number of (order, trolley) pairs: for each trolley, how many different orders "
        "have a pick on it. An order kept on one trolley counts 1 and one spread over three "
        "trolleys counts 3, so the minimum is the number of orders with assigned picks; "
        "0 only when no pick is assigned."
    )
    description_ko = (
        "(주문, 트롤리) 쌍의 수를 셉니다. 트롤리마다 그 트롤리에 피킹이 하나라도 있는 서로 다른 "
        "주문의 수를 더한 값입니다. 한 트롤리에 모인 주문은 1, 트롤리 세 대에 나뉜 주문은 3이므로 "
        "최솟값은 피킹이 배정된 주문의 수이고, 배정된 피킹이 없을 때만 0입니다."
    )


class DisruptionCost(ListDisruption):
    """Pick tasks on another trolley than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` an `OrderPickingResponse` (or its dict), matched by
    trolley and pick task id: per trolley, the pick tasks its reference route held that left it (to another
    trolley, or unassigned). ``predecessor_weight`` adds that much per pick task whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Pick tasks on another trolley than in the reference plan, or left unassigned, counted at the trolley "
        "they left; with predecessor_weight, also that much per pick task whose predecessor (the pick before it, "
        "or the start of the round) changed. Pick tasks the reference does not route never count; 0 means every "
        "trolley keeps its reference pick tasks."
    )
    description_ko = (
        "기준 계획과 다른 트롤리에 배정되었거나 미배정으로 남은 피킹 작업의 수로, 피킹 작업이 떠난 "
        "트롤리에서 셉니다. predecessor_weight를 주면 바로 앞 피킹(또는 라운드 시작)이 "
        "바뀐 피킹 작업마다 그만큼 더합니다. 기준 계획에서 경로에 없던 피킹 작업은 세지 않으며, 0이면 "
        "모든 트롤리가 기준 계획의 피킹 작업을 그대로 유지합니다."
    )


#: Ready-made default instances (``trolley_capacity_cost`` is ``TrolleyCapacityCost()``).
trolley_capacity_cost = TrolleyCapacityCost()
distance_from_previous_pick_task_cost = DistanceFromPreviousPickTaskCost()
distance_from_last_pick_task_to_path_origin_cost = DistanceFromLastPickTaskToPathOriginCost()
order_split_by_trolley_cost = OrderSplitByTrolleyCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    trolley_capacity_cost,
    distance_from_previous_pick_task_cost,
    distance_from_last_pick_task_to_path_origin_cost,
    order_split_by_trolley_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


@dataclass(frozen=True)
class PriorityOrderCost(EnterpriseConstraint):
    """Enterprise: how far a trolley travels before it finishes a priority order. Default: soft, weight 1."""

    name = "priority_order_cost"
    label_en = "Priority orders first"
    label_ko = "우선 주문 먼저"
    description_en = (
        "For every order in priorities, the distance its trolley travels from the start of its path to the "
        "order's last pick, times the order's priority, so that urgent orders are completed early in a wave. "
        "One unit of cost is one weighted unit of distance; 0 means no priority order is listed."
    )
    description_ko = (
        "priorities에 적은 주문마다, 트롤리가 경로 시작부터 그 주문의 마지막 피킹까지 이동한 거리에 우선순위를 곱합니다. "
        "급한 주문을 웨이브 앞쪽에서 끝내게 합니다. 가중한 거리 1이 비용 1이며, 적은 주문이 없으면 0입니다."
    )
    kinds = {"priorities": "index_numbers"}
    priorities: tuple[tuple[int, float], ...] = ()  # (order, priority): positions in the orders


@dataclass(frozen=True)
class TrolleyWorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of path length across the used trolleys. Default: soft, weight 1."""

    name = "trolley_workload_balance_cost"
    label_en = "Picker workload balance"
    label_ko = "작업자 업무량 균형"
    description_en = (
        "The gap between the longest and the shortest path of the trolleys that pick anything, so that every "
        "picker walks about as far. One unit of cost is one unit of distance; 0 means every used trolley "
        "travels as far."
    )
    description_ko = (
        "피킹을 맡은 트롤리 가운데 경로가 가장 긴 것과 가장 짧은 것의 차이입니다. 작업자마다 걷는 거리를 비슷하게 합니다. "
        "거리 1이 비용 1이며, 0이면 사용한 트롤리가 모두 같은 거리를 이동합니다."
    )


@dataclass(frozen=True)
class MaxTrolleyDistanceCost(EnterpriseConstraint):
    """Enterprise: path length beyond a limit per trolley. Default: hard, weight 1."""

    name = "max_trolley_distance_cost"
    label_en = "Maximum pick path"
    label_ko = "최대 피킹 경로"
    description_en = (
        "Distance a trolley's path runs beyond max_distance, the most one picker should walk in one tour. "
        "One unit of cost is one unit of distance over; 0 means every path is within the limit."
    )
    description_ko = (
        "트롤리 경로가 max_distance(작업자 한 명이 한 번에 걸을 최대 거리)를 넘긴 거리입니다. 초과 거리 1이 비용 1이며, "
        "0이면 모든 경로가 한도 안에 있습니다."
    )
    kinds = {"max_distance": "amount"}
    default_level = "hard"
    max_distance: float | None = None  # None = no limit


@dataclass(frozen=True)
class PickZoneCost(EnterpriseConstraint):
    """Enterprise: picks a trolley makes outside its zones. Default: hard, weight 1."""

    name = "pick_zone_cost"
    label_en = "Picking zones"
    label_ko = "피킹 구역"
    description_en = (
        "Pick tasks done by a trolley whose zones do not include the task's zone, for pickers who may enter "
        "only some areas (cold store, high-value cage). A task without a zone, or a trolley without zones, is "
        "never counted. One unit of cost is one such pick; 0 means every trolley stays in its zones."
    )
    description_ko = (
        "작업의 구역이 트롤리의 구역에 없는데 그 트롤리가 맡은 피킹 작업을 셉니다. 냉장 창고, 고가품 구역처럼 일부 "
        "작업자만 들어가는 곳에 씁니다. 구역이 없는 작업이나 구역이 없는 트롤리는 세지 않습니다. 그런 피킹 하나가 "
        "비용 1이며, 0이면 모든 트롤리가 자기 구역 안에서만 피킹합니다."
    )
    kinds = {"task_zones": "index_labels", "trolley_zones": "index_labels"}
    default_level = "hard"
    task_zones: tuple[tuple[int, str], ...] = ()  # (pick task, zone)
    trolley_zones: tuple[tuple[int, str], ...] = ()  # (trolley, zone); a trolley may have several


@dataclass(frozen=True)
class MaxOrdersPerTrolleyCost(EnterpriseConstraint):
    """Enterprise: orders on one trolley beyond `value`. Default: hard, weight 1."""

    name = "max_orders_per_trolley_cost"
    label_en = "Orders per trolley"
    label_ko = "트롤리당 주문 수"
    description_en = (
        "Orders a trolley picks for beyond value, such as the slots of a sorting wall. One unit of cost is one "
        "order too many; 0 means no trolley holds more than value orders."
    )
    description_ko = (
        "트롤리가 value를 넘겨 맡은 주문 수입니다. 분류 선반의 칸 수 같은 한도에 씁니다. 초과한 주문 하나가 비용 1이며, "
        "0이면 어느 트롤리도 value개보다 많은 주문을 맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 8


@dataclass(frozen=True)
class TrolleyWeightCost(EnterpriseConstraint):
    """Enterprise: weight on a trolley beyond what it may carry. Default: hard, weight 1."""

    name = "trolley_weight_cost"
    label_en = "Trolley weight limit"
    label_ko = "트롤리 무게 한도"
    description_en = (
        "Weight of the pick tasks on a trolley beyond its limit: max_weight, or the trolley's own entry in "
        "per_trolley. weights gives each pick task's weight; a task without an entry weighs nothing, and a "
        "trolley without a limit is never counted. One unit of cost is one unit of weight over; 0 means every "
        "trolley carries no more than it may."
    )
    description_ko = (
        "트롤리에 실린 피킹 작업의 무게가 한도(max_weight, 또는 per_trolley에 적은 그 트롤리의 값)를 넘긴 "
        "양입니다. weights에 피킹 작업별 무게를 적으며, 적지 않은 작업은 무게가 0이고 한도가 없는 트롤리는 "
        "세지 않습니다. 초과한 무게 1이 비용 1이며, 0이면 모든 트롤리가 한도 안에서 싣습니다."
    )
    kinds = {"weights": "index_numbers", "max_weight": "amount", "per_trolley": "index_numbers"}
    default_level = "hard"
    weights: tuple[tuple[int, float], ...] = ()  # (pick task, weight)
    max_weight: float | None = None  # None = only the trolleys in per_trolley have a limit
    per_trolley: tuple[tuple[int, float], ...] = ()  # (trolley, limit)


@dataclass(frozen=True)
class MaxPicksPerTrolleyCost(EnterpriseConstraint):
    """Enterprise: pick tasks on one trolley beyond `value`. Default: hard, weight 1."""

    name = "max_picks_per_trolley_cost"
    label_en = "Picks per trolley"
    label_ko = "트롤리당 피킹 수"
    description_en = (
        "Pick tasks a trolley does beyond value, the most lines one tour should hold. One unit of cost is one "
        "pick task too many; 0 means no trolley does more than value pick tasks."
    )
    description_ko = (
        "트롤리가 value를 넘겨 맡은 피킹 작업 수입니다. 한 번의 순회에 담을 최대 라인 수에 씁니다. 초과한 "
        "피킹 작업 하나가 비용 1이며, 0이면 어느 트롤리도 value개보다 많이 맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 20


@dataclass(frozen=True)
class TrolleyMixingCost(EnterpriseConstraint):
    """Enterprise: orders of too many different kinds on one trolley. Default: hard, weight 1."""

    name = "trolley_mixing_cost"
    label_en = "No mixing on a trolley"
    label_ko = "트롤리 혼적 제한"
    description_en = (
        "Distinct labels among the orders a trolley picks for, beyond max_distinct. order_labels gives each "
        "order one label, such as its carrier, its route or its shipping date; an order without a label is "
        "never counted. One unit of cost is one label too many on one trolley; 0 means no trolley mixes more "
        "than max_distinct kinds of order."
    )
    description_ko = (
        "트롤리가 맡은 주문들의 서로 다른 라벨 수가 max_distinct를 넘긴 만큼입니다. order_labels에 주문마다 "
        "라벨 하나(운송사, 노선, 출고일 등)를 적으며, 라벨이 없는 주문은 세지 않습니다. 한 트롤리에서 초과한 "
        "라벨 하나가 비용 1이며, 0이면 어느 트롤리도 max_distinct가지보다 많은 종류의 주문을 섞지 않습니다."
    )
    kinds = {"order_labels": "index_labels", "max_distinct": "count"}
    default_level = "hard"
    order_labels: tuple[tuple[int, str], ...] = ()  # (order, label)
    max_distinct: int = 1


@dataclass(frozen=True)
class PickPrecedenceCost(EnterpriseConstraint):
    """Enterprise: picks made before a pick that should have come first. Default: soft, weight 1."""

    name = "pick_precedence_cost"
    label_en = "Pick sequence by rank"
    label_ko = "피킹 순서 (순위)"
    description_en = (
        "Pick tasks on a trolley that are followed, later on the same trolley, by a task of a higher rank, so "
        "that heavy or sturdy goods go in first and light or crushable goods on top. ranks gives each pick "
        "task's rank (higher = earlier); a task without a rank is never counted. One unit of cost is one pick "
        "task picked too early; 0 means every trolley picks in descending rank."
    )
    description_ko = (
        "같은 트롤리에서 자기보다 순위가 높은 작업이 뒤에 오는 피킹 작업을 셉니다. 무겁고 단단한 물품을 먼저, "
        "가볍고 눌리기 쉬운 물품을 위에 담게 합니다. ranks에 피킹 작업별 순위(높을수록 먼저)를 적으며, 순위가 "
        "없는 작업은 세지 않습니다. 너무 일찍 담은 피킹 작업 하나가 비용 1이며, 0이면 모든 트롤리가 순위가 "
        "높은 것부터 담습니다."
    )
    kinds = {"ranks": "index_numbers"}
    ranks: tuple[tuple[int, float], ...] = ()  # (pick task, rank)


@dataclass(frozen=True)
class MaxTrolleyDurationCost(EnterpriseConstraint):
    """Enterprise: tour time beyond a limit per trolley. Default: hard, weight 1."""

    name = "max_trolley_duration_cost"
    label_en = "Maximum tour time"
    label_ko = "최대 순회 시간"
    description_en = (
        "Seconds a trolley's tour takes beyond max_seconds. The tour takes its path length (out from the "
        "parking spot, through its picks and back) divided by speed (distance per second), plus "
        "handling_seconds per pick task. One unit of cost is one second over; 0 means every tour is within "
        "the limit, or no limit is set."
    )
    description_ko = (
        "트롤리의 순회 시간이 max_seconds를 넘긴 초입니다. 순회 시간은 경로 길이(주차 위치에서 나가 피킹을 "
        "거쳐 돌아오기까지)를 speed(초당 거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. "
        "초과한 1초가 비용 1이며, 0이면 모든 순회가 한도 안에 있거나 한도가 없습니다."
    )
    kinds = {"max_seconds": "amount", "speed": "positive", "handling_seconds": "amount"}
    default_level = "hard"
    max_seconds: float | None = None  # None = no limit
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task


@dataclass(frozen=True)
class MinTrolleyLoadCost(EnterpriseConstraint):
    """Enterprise: pick tasks a used trolley falls short of a minimum. Default: soft, weight 1."""

    name = "min_trolley_load_cost"
    label_en = "Minimum picks per trolley"
    label_ko = "트롤리당 최소 피킹 수"
    description_en = (
        "Pick tasks a trolley that picks anything falls short of min_picks, so that no tour is started for a "
        "handful of lines. A trolley without picks is never counted. One unit of cost is one missing pick "
        "task; 0 means every used trolley does at least min_picks pick tasks."
    )
    description_ko = (
        "피킹을 맡은 트롤리의 피킹 작업 수가 min_picks에 모자란 만큼입니다. 몇 라인 때문에 순회를 시작하지 "
        "않게 합니다. 피킹이 없는 트롤리는 세지 않습니다. 모자란 피킹 작업 하나가 비용 1이며, 0이면 사용한 "
        "트롤리가 모두 min_picks개 이상 맡습니다."
    )
    kinds = {"min_picks": "count"}
    min_picks: int = 1


@dataclass(frozen=True)
class OrderDeadlineCost(EnterpriseConstraint):
    """Enterprise: orders whose trolley is back after the order's due time. Default: soft, weight 1."""

    name = "order_deadline_cost"
    label_en = "Order due times"
    label_ko = "주문 마감 시각"
    description_en = (
        "For every order in due_seconds, the seconds by which it is complete after its due time. An order is "
        "complete when the last of the trolleys that pick for it is back at its parking spot; a trolley "
        "leaves at start_seconds and its tour takes its path length divided by speed (distance per second) "
        "plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit "
        "of cost is one second late; 0 means every listed order is complete by its due time."
    )
    description_ko = (
        "due_seconds에 적은 주문마다 마감 시각보다 늦게 끝난 초입니다. 주문은 그 주문을 피킹한 트롤리 가운데 "
        "마지막 것이 주차 위치로 돌아왔을 때 끝납니다. 트롤리는 start_seconds에 출발하고, 순회 시간은 경로 "
        "길이를 speed(초당 거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. 어느 트롤리도 "
        "피킹하지 않은 주문은 세지 않습니다. 늦은 1초가 비용 1이며, 0이면 적은 주문이 모두 마감 안에 "
        "끝납니다."
    )
    kinds = {
        "due_seconds": "index_numbers",
        "start_seconds": "amount",
        "speed": "positive",
        "handling_seconds": "amount",
    }
    due_seconds: tuple[tuple[int, float], ...] = ()  # (order, due time in seconds)
    start_seconds: float = 0.0  # when every trolley leaves
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task


@dataclass(frozen=True)
class OrderCompletionTimeCost(EnterpriseConstraint):
    """Enterprise: the time until each order is complete, summed. Default: soft, weight 1."""

    name = "order_completion_time_cost"
    label_en = "Order turnaround"
    label_ko = "주문 완료 시간"
    description_en = (
        "The seconds until each order is complete, summed over the orders (orders lists them; left unset, "
        "every order). An order is complete when the last of the trolleys that pick for it is back at its "
        "parking spot; a tour takes its path length divided by speed (distance per second) plus "
        "handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of "
        "cost is one second of one order; lower means orders are ready sooner."
    )
    description_ko = (
        "주문이 끝나기까지의 초를 주문마다 더합니다(orders에 적은 주문, 비워 두면 모든 주문). 주문은 그 "
        "주문을 피킹한 트롤리 가운데 마지막 것이 주차 위치로 돌아왔을 때 끝나며, 순회 시간은 경로 길이를 "
        "speed(초당 거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. 어느 트롤리도 피킹하지 "
        "않은 주문은 세지 않습니다. 주문 하나의 1초가 비용 1이며, 낮을수록 주문이 일찍 준비됩니다."
    )
    kinds = {"orders": "indices", "speed": "positive", "handling_seconds": "amount"}
    orders: tuple[int, ...] | None = None  # positions in the orders; None = every order
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task


priority_order_cost = PriorityOrderCost()
trolley_workload_balance_cost = TrolleyWorkloadBalanceCost()
max_trolley_distance_cost = MaxTrolleyDistanceCost()
pick_zone_cost = PickZoneCost()
max_orders_per_trolley_cost = MaxOrdersPerTrolleyCost()
trolley_weight_cost = TrolleyWeightCost()
max_picks_per_trolley_cost = MaxPicksPerTrolleyCost()
trolley_mixing_cost = TrolleyMixingCost()
pick_precedence_cost = PickPrecedenceCost()
max_trolley_duration_cost = MaxTrolleyDurationCost()
min_trolley_load_cost = MinTrolleyLoadCost()
order_deadline_cost = OrderDeadlineCost()
order_completion_time_cost = OrderCompletionTimeCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all four default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])

    Same contract as the C++ applyConstraints: an empty list is an error (a
    filter that came out empty must not silently flip to "score everything");
    a constraint named several times is scored once per pick, each with its
    own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `op.constraint_costs(solution)` returns: per constraint, the
    **raw** cost of each trolley (before weight, exponent, offset and level
    rounding). Fetch it once and rescore with different weights without re-solving::

        raw = op.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
        score(raw, [OrderSplitByTrolleyCost(), OrderSplitByTrolleyCost(weight=500, offset=2)])

    No solver and no search are involved. The arithmetic matches the engine —
    each trolley contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine's applyRaw; rounding the total afterwards gives different values).
    A second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
