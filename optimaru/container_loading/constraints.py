"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`cl.solve(problem)`) scores all seventeen constraints at their default
weights, three of them opt-in at weight 0. This module is how a call changes that: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.container_loading as cl
    from optimaru.container_loading.constraints import (
        ContainerWeightCost, UnplacedItemCost, UsedContainerCost, UsedLengthCost, get_constraints,
    )

    cl.solve(problem, constraints=get_constraints())           # the defaults as-is
    cl.solve(problem, constraints=[                            # picked
        UnplacedItemCost(), ContainerWeightCost(), UsedContainerCost(), UsedLengthCost(weight=0.001),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. To keep the defaults and change one, replace it by name::

    picks = [UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec
             for spec in get_constraints()]

(The module also carries ready-made default instances: ``unplaced_item_cost`` is
``UnplacedItemCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1, and 0 for the three opt-in costs `UsedLengthCost`,
               `LoadBalanceCost` and `ShippingCost`); ``cl.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping per container: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per container; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a container below the offset — an empty
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard, because hard 0 must mean no violation.

`GroupSplitCost`, `IncompleteGroupCost` and `SingleContainerCost` are the global
constraints: their knobs shape the single total, not a cost per container.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. ``cl.constraint_costs(problem, picks)`` keys a
second pick ``"<name>#2"``.

Names (`name`) are the C++ component names in snake_case
(``UnplacedItemCost`` -> ``unplaced_item_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`cl.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

With a selection the solve is single-start: `run.parallel_solver_count` is ignored. The
search is the same one, the domain's moves included.
"""

from dataclasses import dataclass

from .._constraint import Constraint, EnterpriseConstraint, Level, ListDisruption, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

__all__ = [
    "AxleLoadCost",
    "BalanceLimitCost",
    "CenterOfGravityHeightCost",
    "Constraint",
    "ContainerWeightCost",
    "DisruptionCost",
    "GroupContiguityCost",
    "GroupMixingCost",
    "GroupSplitCost",
    "HeavyOnTopCost",
    "IncompleteGroupCost",
    "Level",
    "LoadBalanceCost",
    "MaxContainersCost",
    "MixedSupportCost",
    "OptionalItemCost",
    "PreferredOrientationCost",
    "Score",
    "SegregationCost",
    "ShippingCost",
    "SingleContainerCost",
    "StackingLoadCost",
    "StackingRuleCost",
    "StopZoneCost",
    "UnloadingOrderCost",
    "UnplacedItemCost",
    "UsedContainerCost",
    "UsedHeightCost",
    "UsedLengthCost",
    "axle_load_cost",
    "balance_limit_cost",
    "center_of_gravity_height_cost",
    "container_weight_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "group_contiguity_cost",
    "group_mixing_cost",
    "group_split_cost",
    "heavy_on_top_cost",
    "incomplete_group_cost",
    "load_balance_cost",
    "max_containers_cost",
    "mixed_support_cost",
    "optional_item_cost",
    "preferred_orientation_cost",
    "score",
    "segregation_cost",
    "shipping_cost",
    "single_container_cost",
    "stacking_load_cost",
    "stacking_rule_cost",
    "stop_zone_cost",
    "unloading_order_cost",
    "unplaced_item_cost",
    "used_container_cost",
    "used_height_cost",
    "used_length_cost",
]


class UnplacedItemCost(Constraint):
    """Required items the decoder could not place. Default: hard, weight 1.

    An item is unplaced when no free corner of its container takes it in an allowed
    orientation: inside the walls, clear of the other items, with enough of its base
    supported. It stays in the loading order and contributes its priority until
    the search finds a placement. Optional items count in `OptionalItemCost`."""

    name = "unplaced_item_cost"
    label_en = "Unplaced required items"
    label_ko = "적재 위치가 없는 필수 물품"
    description_en = (
        "Required items in the loading order that the decoder could not place. Each item needs "
        "a free position in an allowed orientation, without overlap and with enough base support. "
        "Each unplaced required item contributes its priority (1 by default). A cost of 0 means "
        "all required items in the loading order were placed."
    )
    description_ko = (
        "적재 순서에서 배치할 위치를 찾지 못한 필수 물품의 비용입니다. 물품은 허용된 방향으로 놓여야 "
        "하며 다른 물품과 겹치지 않고 바닥 면이 충분히 받쳐져야 합니다. 배치하지 못한 필수 물품의 "
        "priority를 더합니다(기본값 1). 비용이 0이면 적재 순서의 필수 물품을 모두 배치한 것입니다."
    )


class ContainerWeightCost(Constraint):
    """Weight above a container's `max_weight`. Default: hard, weight 1.

    Counts the whole loading order of the container, in the caller's weight unit. A
    container without `max_weight` costs nothing."""

    name = "container_weight_cost"
    label_en = "Container weight limit"
    label_ko = "컨테이너 중량 한도"
    description_en = (
        "The total weight of the items given to a container above its max_weight, in the "
        "weight unit of the input. One unit of cost is one weight unit over the limit; 0 means "
        "no container is overloaded (a container without max_weight has no limit)."
    )
    description_ko = (
        "컨테이너에 배정된 물품의 총중량이 max_weight를 넘는 만큼을 입력의 중량 단위로 더합니다. "
        "한도를 넘은 중량 1단위가 비용 1이며, 0이면 과적된 컨테이너가 없습니다(max_weight가 "
        "없는 컨테이너는 한도가 없습니다)."
    )


class StackingLoadCost(Constraint):
    """Weight resting on an item above its `max_load_on_top`. Default: hard, weight 1.

    Every item passes its own weight and what rests on it down to the items right under
    it, shared by contact area. `max_load_on_top=0` means nothing may stand on the item."""

    name = "stacking_load_cost"
    label_en = "Stacking load limit"
    label_ko = "적층 하중 한도"
    description_en = (
        "The weight resting on an item above its max_load_on_top. An item passes its own "
        "weight and the load on it down to the items directly under it, in proportion to the "
        "contact area. One unit of cost is one weight unit over an item's limit (rounded up per "
        "item); 0 means no item carries more than it can."
    )
    description_ko = (
        "물품 위에 실린 하중이 그 물품의 max_load_on_top을 넘는 만큼을 더합니다. 각 물품은 자기 "
        "무게와 위에 실린 하중을 바로 아래 물품들에 접촉 면적에 비례해 전달합니다. 한도를 넘은 "
        "중량 1단위가 비용 1이며(물품별 올림), 0이면 어떤 물품도 견딜 수 있는 것보다 많이 "
        "받치고 있지 않습니다."
    )


class StackingRuleCost(Constraint):
    """Items standing on each other against a stacking rule, and columns above an item's
    `max_stack_layers`. Default: hard, weight 1.

    An item stands on another when its base rests on the other's top. Each such pair whose
    `stack_group`s a rule of the problem's `stacking_rules` forbids counts 1, and every layer
    a column through an item has beyond its `max_stack_layers` counts 1."""

    name = "stacking_rule_cost"
    label_en = "Stacking rules"
    label_ko = "적층 규칙"
    description_en = (
        "The pairs of items where one stands on the other although a stacking rule forbids "
        "its stack group on the other's, plus, for every item with max_stack_layers, the layers "
        "the tallest column through it has beyond that limit (the item, the items under it down "
        "to the floor and the items on top of it). One unit of cost is one such pair or one "
        "layer too many; 0 means every stacking rule and layer limit holds."
    )
    description_ko = (
        "적층 규칙이 금지한 적층 그룹의 물품 위에 놓인 물품 쌍을 세고, max_stack_layers가 있는 "
        "물품마다 그 물품을 지나는 가장 높은 기둥(그 물품, 그 아래 바닥까지의 물품, 그 위의 "
        "물품)이 한도를 넘는 단 수를 더합니다. 그런 쌍 하나나 넘친 단 하나가 비용 1이며, 0이면 "
        "모든 적층 규칙과 단수 한도가 지켜졌습니다."
    )


class UnloadingOrderCost(Constraint):
    """Items in the way of one that leaves earlier. Default: hard, weight 1.

    A lower `unload_order` leaves first (a route's stop number). An item blocks another
    when it stands between it and the door, or above it. With the problem's
    `unloading_policy="reach"`, an item that lies wholly within `reach_length` of the other's
    door-side face is not in its way; an item with `manual_unload` on top of the other is not
    either. Items without `unload_order` are not counted."""

    name = "unloading_order_cost"
    label_en = "Unloading order"
    label_ko = "하차 순서"
    description_en = (
        "The pairs of items in one container where an item that is unloaded later blocks one "
        "that is unloaded earlier: it stands between that item and the door, or on top of it. "
        "One unit of cost is one such pair; 0 means every item can be taken out towards the door "
        "when its stop comes. Under the reach policy an item within reach_length of the other's "
        "door-side face does not count, and an item with manual_unload on top of another does "
        "not count. Items without unload_order are ignored."
    )
    description_ko = (
        "한 컨테이너 안에서 나중에 내릴 물품이 먼저 내릴 물품을 막고 있는 쌍을 셉니다. 그 물품과 "
        "문 사이에 있거나 그 위에 놓인 경우입니다. 한 쌍이 비용 1이며, 0이면 모든 물품을 자기 "
        "하차 순서에 문 쪽으로 꺼낼 수 있습니다. reach 정책에서는 상대 물품의 문 쪽 면에서 "
        "reach_length 안에 들어온 물품을 세지 않고, manual_unload 물품이 위에 놓인 경우도 세지 "
        "않습니다. unload_order가 없는 물품은 세지 않습니다."
    )


class StopZoneCost(Constraint):
    """Items outside their stop's zone. Default: hard, weight 1.

    With the problem's `stop_zones`, every container's length is cut into one zone per listed
    stop, door side first: the first ends at the door, each next one where the one before it
    starts, and the last reaches back to the closed end. An item whose `unload_order` has a
    zone counts 1 when it reaches outside that zone along the length. No zones, no cost."""

    name = "stop_zone_cost"
    label_en = "Stop zones"
    label_ko = "정차지 구획"
    description_en = (
        "With stop_zones, each container's length is cut into one zone per listed stop, from "
        "the door inwards (the last zone reaches the closed end). The items of a stop with a "
        "zone that reach outside it along the length are counted. One unit of cost is one such "
        "item; 0 means every item stands in its stop's zone (or there are no zones)."
    )
    description_ko = (
        "stop_zones가 있으면 각 컨테이너의 길이를 문 쪽부터 정차지마다 한 구간씩 나눕니다(마지막 "
        "구간은 안쪽 끝까지입니다). 구간이 있는 정차지의 물품 중 길이 방향으로 그 구간을 벗어난 "
        "물품을 셉니다. 해당 물품마다 비용 1을 더하며, 0이면 모든 물품이 자기 정차지 구간 안에 "
        "있습니다(또는 구간이 없습니다)."
    )


class BalanceLimitCost(Constraint):
    """A load's centre of gravity beyond the container's `max_offset_length` and
    `max_offset_width`. Default: hard, weight 1.

    Measured from the container's centre, along x as a share of half the length and along y
    as a share of half the width; what lies beyond a limit counts in whole percent, rounded up.
    A container without the limits costs nothing."""

    name = "balance_limit_cost"
    label_en = "Centre of gravity limit"
    label_ko = "무게중심 한도"
    description_en = (
        "For each container with max_offset_length or max_offset_width, how far its load's "
        "centre of gravity lies from the container's centre beyond those limits: along the "
        "length in percent of half the length, across in percent of half the width, each "
        "rounded up. One unit of cost is one percent beyond a limit; 0 means every load's "
        "centre of gravity is within its limits (or the containers have none)."
    )
    description_ko = (
        "max_offset_length나 max_offset_width가 있는 컨테이너마다 적재물의 무게중심이 "
        "컨테이너 중심에서 한도를 넘어 떨어진 만큼을 더합니다. 길이 방향은 길이 절반의 백분율, "
        "폭 방향은 폭 절반의 백분율로 재고 각각 올림합니다. 한도를 넘은 1%가 비용 1이며, "
        "0이면 모든 적재물의 무게중심이 한도 안에 있습니다(또는 한도가 없습니다)."
    )


class SegregationCost(Constraint):
    """Items a segregation rule keeps apart that are not. Default: hard, weight 1.

    Each pair of placed items in one container whose `segregation_class`es a rule of the
    problem's `segregation_rules` keeps out of one container counts 1, and so does each pair
    whose classes must keep a `distance` and stand closer than it in the floor plane."""

    name = "segregation_cost"
    label_en = "Segregation"
    label_ko = "혼적 금지"
    description_en = (
        "The pairs of items in one container whose segregation classes may not share a "
        "container, plus the pairs whose classes must keep a distance and stand closer than it "
        "(the larger of the gaps between their footprints along the length and across). One "
        "unit of cost is one such pair; 0 means every segregation rule holds."
    )
    description_ko = (
        "한 컨테이너에 함께 실으면 안 되는 혼적 금지 등급(segregation_class)의 물품 쌍과, "
        "일정 거리를 두어야 하는데 그보다 가까이 놓인 물품 쌍(길이 방향과 폭 방향으로 바닥 면 "
        "사이 간격 중 큰 값)을 셉니다. 한 쌍이 비용 1이며, 0이면 모든 혼적 금지 규칙이 "
        "지켜졌습니다."
    )


class AxleLoadCost(Constraint):
    """Axle groups loaded above their `max_load`. Default: hard, weight 1.

    For a container with two `axle_groups`, the load on each follows from the lever rule: a
    placed item of weight w whose middle is at x puts w (rear - x) / (rear - front) on the
    front group, the rest on the rear, plus each group's `empty_load` or share of
    `tare_weight`. Checked at departure and after each stop's items are unloaded; the worst
    stage counts, each group's excess rounded up to a whole weight unit and the two added."""

    name = "axle_load_cost"
    label_en = "Axle loads"
    label_ko = "축중"
    description_en = (
        "For each container with axle groups, the load each group carries above its max_load, "
        "by the lever rule over the placed items (plus the empty loads or the tare), at the worst "
        "stage of the route: at departure or after a stop's items are unloaded. One unit of cost "
        "is one weight unit over a limit; 0 means no axle group is overloaded at any stage."
    )
    description_ko = (
        "축 그룹이 있는 컨테이너마다, 놓인 물품(과 공차 하중 또는 tare)에 지렛대 법칙을 적용해 "
        "각 축 그룹이 받는 하중이 max_load를 넘는 만큼을 출발 시점과 각 정차지에서 물품을 내린 "
        "뒤 중 가장 나쁜 단계에서 더합니다. 한도를 넘은 중량 1단위가 비용 1이며, 0이면 어떤 "
        "단계에서도 축이 과적되지 않았습니다."
    )


class UsedContainerCost(Constraint):
    """Cost of the containers in use. Default: soft, weight 1.

    A container is in use when it holds a placed item; it then costs its `cost` (1 by
    default, so the total is the number of containers used)."""

    name = "used_container_cost"
    label_en = "Containers used"
    label_ko = "사용한 컨테이너"
    description_en = (
        "The sum of the cost of every container that holds a placed item. With every cost at "
        "1 this is the number of containers used; with a cost per carton or vehicle type it is "
        "the price of the ones chosen. 0 only when nothing is placed."
    )
    description_ko = (
        "물품이 하나라도 놓인 컨테이너의 cost를 모두 더합니다. cost가 전부 1이면 사용한 컨테이너 "
        "수이고, 상자나 차량 종류별로 cost를 주면 선택한 것들의 가격입니다. 놓인 물품이 없을 "
        "때만 0입니다."
    )


class OptionalItemCost(Constraint):
    """Optional items left out. Default: soft, weight 1.

    An item with `optional=True` is loaded where there is room; left out, it counts its
    `priority` here (and nothing in `UnplacedItemCost`)."""

    name = "optional_item_cost"
    label_en = "Optional items left out"
    label_ko = "싣지 못한 선택 물품"
    description_en = (
        "For each container, the priorities of the optional items of its loading order that "
        "found no place (1 each by default). One unit of cost is one optional item of priority 1 "
        "left out; 0 means every optional item is loaded (or there is none)."
    )
    description_ko = (
        "컨테이너마다 적재 순서에 있지만 적재 위치를 찾지 못한 선택 물품(optional)의 priority를 "
        "더합니다(기본 1). priority 1인 선택 물품 하나가 빠지면 비용 1이며, 0이면 모든 선택 "
        "물품이 실렸습니다(또는 선택 물품이 없습니다)."
    )


class UsedLengthCost(Constraint):
    """How far each load reaches from the closed end. Default: soft, weight 0 (opt-in).

    The loading metres of a cargo space, in the caller's length unit. Give it a weight
    to pack towards the closed end."""

    name = "used_length_cost"
    label_en = "Used length"
    label_ko = "사용 길이"
    description_en = (
        "For each container, how far its load reaches from the closed end along the length "
        "(the largest x + placed length), in the length unit of the input. One unit of cost is "
        "one length unit; 0 for an empty container. Off until it is given a weight."
    )
    description_ko = (
        "컨테이너마다 적재물이 안쪽 끝에서 길이 방향으로 얼마나 뻗어 있는지(x + 놓인 길이의 "
        "최댓값)를 입력의 길이 단위로 더합니다. 길이 1단위가 비용 1이며, 빈 컨테이너는 0입니다. "
        "가중치를 주기 전에는 꺼져 있습니다."
    )


class LoadBalanceCost(Constraint):
    """How far each load's centre of gravity is from the centre. Default: soft, weight 0 (opt-in).

    Measured in the x-y plane, in thousandths of the container's half-diagonal: 0 is
    centred, 1000 a corner."""

    name = "load_balance_cost"
    label_en = "Load balance"
    label_ko = "적재 균형"
    description_en = (
        "For each container, the distance of its load's centre of gravity from the container's "
        "centre in the floor plane, in thousandths of the half-diagonal (0 = centred, 1000 = in "
        "a corner). 0 for a container whose placed items weigh nothing. Off until it is given a "
        "weight."
    )
    description_ko = (
        "컨테이너마다 적재물의 무게중심이 바닥 평면에서 컨테이너 중심으로부터 떨어진 거리를 "
        "반대각선의 천분율로 더합니다(0 = 중심, 1000 = 모서리). 놓인 물품의 무게가 0이면 "
        "0입니다. 가중치를 주기 전에는 꺼져 있습니다."
    )


class ShippingCost(Constraint):
    """What the containers in use cost to ship. Default: soft, weight 0 (opt-in).

    Per container holding a placed item, the price in the rate table of its `zone` of its
    billed weight: the weight of its placed items plus its `tare_weight`, or its dimensional
    weight (ceil(volume / `dim_divisor`)) when that is more. 0 without rate tables. It shares
    the soft level with `UsedContainerCost`, so its weight is what one unit of money is worth
    against one unit of container cost."""

    name = "shipping_cost"
    label_en = "Shipping cost"
    label_ko = "운임"
    description_en = (
        "For each container that holds a placed item, the price of its billed weight in the rate "
        "table of its zone. The billed weight is the weight of its placed items plus its tare, or "
        "its dimensional weight (volume / dim_divisor, rounded up) when that is more. 0 without "
        "rate tables. Off until it is given a weight."
    )
    description_ko = (
        "놓인 물품이 있는 컨테이너마다, 그 구역의 운임표에서 청구 무게에 해당하는 운임을 더합니다. "
        "청구 무게는 놓인 물품의 무게에 tare를 더한 값이고, 부피 무게(부피 / dim_divisor, 올림)가 "
        "더 크면 그 값입니다. 운임표가 없으면 0입니다. 가중치를 주기 전에는 꺼져 있습니다."
    )


class GroupSplitCost(Constraint):
    """Groups spread over several containers. Default: soft, weight 1.

    Items with the same `group` (the items of an order) belong in one container. A global
    constraint: a single total, not a cost per container."""

    name = "group_split_cost"
    label_en = "Split groups"
    label_ko = "나뉜 그룹"
    description_en = (
        "For each group, the number of containers that hold one of its items beyond the first. "
        "A group kept in one container costs 0, one spread over three containers costs 2. "
        "0 means every group is together (or no item has a group)."
    )
    description_ko = (
        "그룹마다 그 그룹의 물품이 들어 있는 컨테이너 수에서 1을 뺀 값을 더합니다. 한 컨테이너에 "
        "모인 그룹은 0, 컨테이너 세 개에 나뉜 그룹은 2입니다. 0이면 모든 그룹이 한곳에 모여 "
        "있습니다(또는 그룹이 지정된 물품이 없습니다)."
    )


class IncompleteGroupCost(Constraint):
    """Groups loaded in part although their rule asks for all or none. Default: hard, weight 1.

    For each group whose `group_rules` entry sets `all_or_none`, the smaller of its placed
    items and the items left out: what it takes to load it whole or not at all. Use it on
    groups of `optional` items: a group of required items is already all through
    `UnplacedItemCost`, and taking one more of them out trades one cost for the other. A global
    constraint: a single total."""

    name = "incomplete_group_cost"
    label_en = "Groups loaded in part"
    label_ko = "일부만 실린 그룹"
    description_en = (
        "For each group whose rule asks for all or none, the smaller of the number of its items "
        "that are placed and the number that are left out. A group of five with three placed "
        "costs 2; 0 means every such group is loaded whole or not at all."
    )
    description_ko = (
        "전량 아니면 제외(all_or_none) 규칙이 있는 그룹마다, 실린 물품 수와 빠진 물품 수 중 "
        "작은 값을 더합니다. 다섯 개 중 세 개가 실린 그룹은 2입니다. 0이면 그런 그룹이 모두 "
        "전부 실렸거나 하나도 실리지 않았습니다."
    )


class SingleContainerCost(Constraint):
    """Groups that must ship in one container spread over several. Default: hard, weight 1.

    For each group whose `group_rules` entry sets `single_container`, the containers holding a
    placed item of the group beyond the first. A global constraint: a single total."""

    name = "single_container_cost"
    label_en = "Groups in one container"
    label_ko = "한 컨테이너에 실을 그룹"
    description_en = (
        "For each group whose rule asks for one container, the number of containers that hold a "
        "placed item of the group, beyond the first. Items left out do not count. 0 means every "
        "such group stands in one container."
    )
    description_ko = (
        "한 컨테이너(single_container) 규칙이 있는 그룹마다, 그 그룹의 물품이 놓인 컨테이너 수에서 "
        "1을 뺀 값을 더합니다. 빠진 물품은 세지 않습니다. 0이면 그런 그룹이 모두 한 컨테이너에 "
        "있습니다."
    )


class DisruptionCost(ListDisruption):
    """Items in another container than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `ContainerLoadingProblemModel` (or its
    dict), matched by container and item id (the instances of a type with a quantity by their position,
    "id#1", "id#2", ...): per container, the items its reference loading order held that left it (to
    another container, or out of every loading order). ``predecessor_weight`` adds that much per item
    whose predecessor in its loading order changed (0.0 by default). It counts loading orders, not
    placements: an item still in its reference container's order counts 0 there even where the
    decoder finds it no place."""

    description_en = (
        "Items loaded into another container than in the reference plan, or left out of every container, counted "
        "at the container they left; with predecessor_weight, also that much per item whose predecessor in its "
        "container's loading order (the item loaded before it, or the start) changed. Items the reference does "
        "not load never count; 0 means every container keeps its reference items."
    )
    description_ko = (
        "기준 계획과 다른 컨테이너에 적재되었거나 어느 컨테이너에도 적재되지 않은 물품의 수로, 물품이 "
        "떠난 컨테이너에서 셉니다. predecessor_weight를 주면 적재 순서에서 바로 앞 "
        "물품(또는 맨 앞 자리)이 바뀐 물품마다 그만큼 더합니다. 기준 계획에서 적재되지 않은 물품은 "
        "세지 않으며, 0이면 모든 컨테이너가 기준 계획의 물품을 그대로 유지합니다."
    )


#: Ready-made default instances (``unplaced_item_cost`` is ``UnplacedItemCost()``).
unplaced_item_cost = UnplacedItemCost()
container_weight_cost = ContainerWeightCost()
stacking_load_cost = StackingLoadCost()
stacking_rule_cost = StackingRuleCost()
unloading_order_cost = UnloadingOrderCost()
stop_zone_cost = StopZoneCost()
balance_limit_cost = BalanceLimitCost()
segregation_cost = SegregationCost()
axle_load_cost = AxleLoadCost()
used_container_cost = UsedContainerCost()
optional_item_cost = OptionalItemCost()
used_length_cost = UsedLengthCost()
load_balance_cost = LoadBalanceCost()
shipping_cost = ShippingCost()
group_split_cost = GroupSplitCost()
incomplete_group_cost = IncompleteGroupCost()
single_container_cost = SingleContainerCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (the unit constraints, then the globals).
_DEFAULTS = (
    unplaced_item_cost,
    container_weight_cost,
    stacking_load_cost,
    stacking_rule_cost,
    unloading_order_cost,
    stop_zone_cost,
    balance_limit_cost,
    segregation_cost,
    axle_load_cost,
    used_container_cost,
    optional_item_cost,
    used_length_cost,
    load_balance_cost,
    shipping_cost,
    group_split_cost,
    incomplete_group_cost,
    single_container_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


@dataclass(frozen=True)
class CenterOfGravityHeightCost(EnterpriseConstraint):
    """Enterprise: how high the load's centre of gravity sits. Default: soft, weight 1."""

    name = "center_of_gravity_height_cost"
    label_en = "Low centre of gravity"
    label_ko = "낮은 무게 중심"
    description_en = (
        "Per used container, the height of the load's centre of gravity above max_height_ratio of the "
        "container's height (0 = count every millimetre), so that heavy items ride low. One unit of cost is "
        "one millimetre; 0 means every load's centre of gravity is low enough."
    )
    description_ko = (
        "사용한 컨테이너마다 짐의 무게 중심 높이가 컨테이너 높이의 max_height_ratio를 넘는 만큼(0이면 전부)을 "
        "밀리미터로 셉니다. 무거운 물품을 아래에 싣게 합니다. 1밀리미터가 비용 1이며, 0이면 모든 짐의 무게 중심이 충분히 낮습니다."
    )
    kinds = {"max_height_ratio": "ratio"}
    max_height_ratio: float = 0.0


@dataclass(frozen=True)
class HeavyOnTopCost(EnterpriseConstraint):
    """Enterprise: items resting on a lighter item. Default: soft, weight 1."""

    name = "heavy_on_top_cost"
    label_en = "Heavy items below"
    label_ko = "무거운 물품 아래"
    description_en = (
        "Weight by which an item outweighs the lightest item it rests on, for loads that should go heaviest "
        "first even where the stacking limits allow otherwise. One unit of cost is one unit of weight; 0 means "
        "no item rests on a lighter one."
    )
    description_ko = (
        "물품이 받치고 있는 가장 가벼운 물품보다 무거운 만큼의 무게입니다. 적재 한도가 허락해도 무거운 것부터 싣게 합니다. "
        "무게 1이 비용 1이며, 0이면 어떤 물품도 더 가벼운 물품 위에 있지 않습니다."
    )


@dataclass(frozen=True)
class PreferredOrientationCost(EnterpriseConstraint):
    """Enterprise: items placed in another orientation than the preferred one. Default: soft, weight 1."""

    name = "preferred_orientation_cost"
    label_en = "Preferred orientation"
    label_ko = "선호 방향"
    description_en = (
        "Items in items placed rotated from their given orientation, for goods that may be turned but are "
        "better shipped as they are (labels facing out, upright). One unit of cost is one turned item; 0 means "
        "every listed item keeps its orientation."
    )
    description_ko = (
        "items에 적은 물품 가운데 주어진 방향에서 돌려 놓인 것을 셉니다. 돌려도 되지만 그대로 싣는 편이 나은 화물에 "
        "씁니다(라벨이 바깥, 세워서). 돌린 물품 하나가 비용 1이며, 0이면 적은 물품이 모두 방향을 지킵니다."
    )
    kinds = {"items": "indices"}
    items: tuple[int, ...] = ()  # positions in problem.items; empty = every item


@dataclass(frozen=True)
class GroupContiguityCost(EnterpriseConstraint):
    """Enterprise: a group's items standing apart in a container. Default: soft, weight 1."""

    name = "group_contiguity_cost"
    label_en = "Groups loaded together"
    label_ko = "그룹 붙여 싣기"
    description_en = (
        "Per container and group (an item's group), the separate clusters of the group's placed items beyond "
        "one. Two items are in one cluster when they touch, face to face with a positive contact area, "
        "directly or through other items of the group, so that an order or a store aisle comes off the truck "
        "in one piece. One unit of cost is one extra cluster; 0 means every group stands together."
    )
    description_ko = (
        "컨테이너와 그룹(물품의 group)마다, 그 그룹의 놓인 물품들이 서로 떨어진 덩어리로 나뉜 수에서 1을 뺀 값입니다. "
        "두 물품이 면끼리 닿으면(닿는 면적이 0보다 크면, 같은 그룹의 다른 물품을 거쳐도 됩니다) 한 덩어리입니다. 주문이나 "
        "매장 통로 단위의 짐을 한곳에 모아 내리게 합니다. 덩어리 하나가 더 생길 때마다 비용 1이며, 0이면 모든 그룹이 붙어 있습니다."
    )


@dataclass(frozen=True)
class GroupMixingCost(EnterpriseConstraint):
    """Enterprise: more groups in one container than `max_distinct`. Default: hard, weight 1."""

    name = "group_mixing_cost"
    label_en = "Groups per container"
    label_ko = "컨테이너당 그룹 수"
    description_en = (
        "Per container, the distinct groups (an item's group) among its placed items beyond max_distinct "
        "(default 1: consignments are not mixed). Items without a group are not counted. One unit of cost is "
        "one group too many; 0 means no container mixes more than max_distinct groups."
    )
    description_ko = (
        "컨테이너마다 놓인 물품들의 서로 다른 그룹(물품의 group) 수가 max_distinct(기본 1: 화물을 섞지 않음)를 넘는 "
        "만큼입니다. 그룹이 없는 물품은 세지 않습니다. 초과한 그룹 하나가 비용 1이며, 0이면 어떤 컨테이너도 max_distinct보다 "
        "많은 그룹을 섞지 않습니다."
    )
    kinds = {"max_distinct": "count"}
    default_level = "hard"
    max_distinct: int = 1


@dataclass(frozen=True)
class MaxContainersCost(EnterpriseConstraint):
    """Enterprise: containers in use beyond `value` (global). Default: hard, weight 1."""

    name = "max_containers_cost"
    label_en = "Max containers in use"
    label_ko = "최대 사용 컨테이너 수"
    description_en = (
        "Containers that hold at least one placed item beyond value, for a fixed number of trucks or dock "
        "slots. One unit of cost is one container too many; 0 means at most value containers are in use."
    )
    description_ko = (
        "놓인 물품이 하나라도 있는 컨테이너 수가 value를 넘는 만큼입니다. 차량이나 도크 수가 정해져 있을 때 씁니다. "
        "초과한 컨테이너 하나가 비용 1이며, 0이면 value개 이하의 컨테이너만 씁니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 1


@dataclass(frozen=True)
class UsedHeightCost(EnterpriseConstraint):
    """Enterprise: how high each load reaches. Default: soft, weight 1."""

    name = "used_height_cost"
    label_en = "Low loads"
    label_ko = "낮은 적재"
    description_en = (
        "Per used container, the highest point of the load: the largest top (z plus placed height) of its "
        "placed items, so that loads stay low and stable. One unit of cost is one millimetre; 0 only for an "
        "empty container."
    )
    description_ko = (
        "사용한 컨테이너마다 짐의 가장 높은 지점, 곧 놓인 물품의 윗면(z + 놓인 높이) 가운데 가장 높은 값입니다. "
        "짐을 낮고 안정되게 싣게 합니다. 1밀리미터가 비용 1이며, 빈 컨테이너만 0입니다."
    )


@dataclass(frozen=True)
class MixedSupportCost(EnterpriseConstraint):
    """Enterprise: items resting on more than one item. Default: soft, weight 1."""

    name = "mixed_support_cost"
    label_en = "Single support"
    label_ko = "단일 받침"
    description_en = (
        "Placed items above the floor that rest on more than one item (their base meets the tops of two or "
        "more items with a positive area), for column stacking: a stack that stands on one item does not "
        "shift when its neighbours settle. One unit of cost is one such item; 0 means every stacked item "
        "stands on a single item."
    )
    description_ko = (
        "바닥 위에 놓인 물품 가운데 둘 이상의 물품에 걸쳐 얹힌 것(밑면이 두 개 이상의 물품 윗면과 0보다 큰 면적으로 "
        "닿는 것)을 셉니다. 기둥 쌓기에 씁니다: 한 물품 위에 선 짐은 옆 짐이 내려앉아도 흔들리지 않습니다. 그런 물품 하나가 "
        "비용 1이며, 0이면 쌓인 물품이 모두 한 물품 위에 서 있습니다."
    )


center_of_gravity_height_cost = CenterOfGravityHeightCost()
heavy_on_top_cost = HeavyOnTopCost()
preferred_orientation_cost = PreferredOrientationCost()
group_contiguity_cost = GroupContiguityCost()
group_mixing_cost = GroupMixingCost()
max_containers_cost = MaxContainersCost()
used_height_cost = UsedHeightCost()
mixed_support_cost = MixedSupportCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all seventeen default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([UnplacedItemCost(), UsedContainerCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (a
    filter that came out empty must not silently flip to "score everything");
    a constraint named several times is scored once per pick, each with its
    own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `cl.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each container (before weight, exponent, offset and level
    rounding), or the single total of `GroupSplitCost`. Fetch it once and rescore
    with different weights without re-solving::

        raw = cl.constraint_costs(problem)
        score(raw)                     # default set
        score(raw, [UnplacedItemCost(), UsedContainerCost(weight=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each container contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine's applyRaw; rounding the total afterwards gives different values).
    A second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
