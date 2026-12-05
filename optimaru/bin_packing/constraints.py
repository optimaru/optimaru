"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`bp.solve(problem)`) enables all four constraints at their default
weights. This module is the alternative path next to it: pick constraints, change
weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.bin_packing as bp
    from optimaru.bin_packing.constraints import BinCapacityCost, UsedBinsCost, get_constraints

    bp.solve(problem, constraints=get_constraints())              # the defaults as-is
    bp.solve(problem, constraints=[                                # picked
        BinCapacityCost(), UsedBinsCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``bin_capacity_cost``
is ``BinCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every bin-packing constraint). The problem carries no
               weights; ``bp.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``.
               Applied per BIN for the three per-bin constraints, and on the bin
               count for UsedBinsCost.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a bin below the offset — an empty one
               (cost 0) included, every bin 0 .. item count - 1 — lowers the
               penalty, and a bin count below it does too. With an offset it is
               refused on hard (the three per-bin constraints by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. Every bin costs 1, and every bin beyond the tenth
100 on top::

    bp.solve(problem, constraints=[
        *get_constraints(),
        UsedBinsCost(weight=100, offset=10),
    ])

``bp.constraint_costs(problem, picks)`` keys the second pick ``"used_bins_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``BinCapacityCost`` -> ``bin_capacity_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `bp.list_constraints()`.
"""

from dataclasses import dataclass

from .._constraint import Constraint, Disruption, EnterpriseConstraint, Level, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

__all__ = [
    "AllowedBinCost",
    "BinCapacityCost",
    "BinExtraCapacityCost",
    "BinLoadBalanceCost",
    "BinPriceCost",
    "ColorConflictCost",
    "Constraint",
    "DisruptionCost",
    "ItemConflictCost",
    "ItemGroupSplitCost",
    "Level",
    "MaxDistinctClassesPerBinCost",
    "MaxItemsPerBinCost",
    "MinBinFillCost",
    "Score",
    "ShipAloneCost",
    "UsedBinsCost",
    "allowed_bin_cost",
    "bin_capacity_cost",
    "bin_extra_capacity_cost",
    "bin_load_balance_cost",
    "bin_price_cost",
    "color_conflict_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "item_conflict_cost",
    "item_group_split_cost",
    "max_distinct_classes_per_bin_cost",
    "max_items_per_bin_cost",
    "min_bin_fill_cost",
    "score",
    "ship_alone_cost",
    "used_bins_cost",
]


class BinCapacityCost(Constraint):
    """Load above the bin capacity, per bin. Default: hard, weight 1."""

    name = "bin_capacity_cost"
    label_en = "Bin capacity"
    label_ko = "상자 용량"
    description_en = (
        "The weight packed into a bin beyond its capacity, summed over the bins. "
        "One unit of cost is one unit of weight over capacity; 0 means every bin is within its capacity."
    )
    description_ko = (
        "상자마다 담긴 무게 가운데 용량을 넘는 양을 모두 더합니다. "
        "초과 무게 1단위가 비용 1이며, 0이면 어느 상자도 용량을 넘지 않습니다."
    )


class ColorConflictCost(Constraint):
    """Items sharing a bin with another item of the same colour. Default: hard, weight 1.

    Per bin: every item beyond the first of its colour. The exponent shapes each bin's
    sum (red x3 + blue x2 in one bin is 3, so exponent 2 gives 9)."""

    name = "color_conflict_cost"
    label_en = "Color conflict"
    label_ko = "색상 충돌"
    description_en = (
        "Items packed into a bin that already holds an item of the same colour: per bin, every item "
        "beyond the first of its colour counts 1. Items without a colour never count; "
        "0 means no bin holds two items of one colour."
    )
    description_ko = (
        "같은 색 물건이 이미 담긴 상자에 더 담긴 물건의 수입니다. 상자마다 색별로 첫 번째 물건을 뺀 "
        "나머지 물건 하나당 1입니다. 색이 없는 물건은 세지 않으며, 0이면 같은 색 물건 두 개가 "
        "한 상자에 담긴 경우가 없습니다."
    )


class ItemConflictCost(Constraint):
    """Conflict pairs placed in one bin. Default: hard, weight 1.

    Per bin: the listed pairs with both items in it (a pair listed twice counts twice).
    The exponent shapes each bin's count."""

    name = "item_conflict_cost"
    label_en = "Item conflicts"
    label_ko = "물건 충돌"
    description_en = (
        "Conflict pairs whose two items share a bin, one per listed pair. "
        "0 means every conflicting pair is packed apart."
    )
    description_ko = (
        "함께 담으면 안 되는 물건 쌍 가운데 두 물건이 같은 상자에 담긴 쌍의 수입니다. 목록에 적힌 "
        "쌍 하나당 1이며, 0이면 모든 충돌 쌍이 서로 다른 상자에 담겨 있습니다."
    )


class UsedBinsCost(Constraint):
    """Number of bins in use (the objective). Default: soft, weight 1.

    One global value; the exponent shapes the count itself (count ** exponent)."""

    name = "used_bins_cost"
    label_en = "Bins used"
    label_ko = "사용한 상자 수"
    description_en = "The number of bins holding at least one item. 0 means no item is packed."
    description_ko = "물건이 하나라도 담긴 상자의 수입니다. 0이면 담긴 물건이 없습니다."


class DisruptionCost(Disruption):
    """Items in another bin than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `BinPackingProblemModel` (or its
    dict), matched by item id; per bin, the items it held in the reference that left it."""

    description_en = (
        "Items packed into another bin than in the reference plan, counted at the bin they left. "
        "Items the reference does not pack never count; 0 means every item keeps its reference bin."
    )
    description_ko = (
        "기준 계획과 다른 상자에 담긴 물건의 수로, 물건이 떠난 상자에서 셉니다. 기준 계획에서 담기지 않은 "
        "물건은 세지 않으며, 0이면 모든 물건이 기준 계획의 상자에 그대로 있습니다."
    )


#: Ready-made default instances (``bin_capacity_cost`` is ``BinCapacityCost()``).
bin_capacity_cost = BinCapacityCost()
color_conflict_cost = ColorConflictCost()
item_conflict_cost = ItemConflictCost()
used_bins_cost = UsedBinsCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (bin_capacity_cost, color_conflict_cost, item_conflict_cost, used_bins_cost)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


@dataclass(frozen=True)
class BinLoadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of weight across the used bins. Default: soft, weight 1."""

    name = "bin_load_balance_cost"
    label_en = "Even bin loads"
    label_ko = "상자 적재 균형"
    description_en = (
        "The gap between the heaviest and the lightest used bin, so that the load is shared evenly (pallets, "
        "trucks, machines). One unit of cost is one unit of weight; 0 means every used bin carries as much."
    )
    description_ko = (
        "사용한 상자 가운데 가장 무거운 것과 가장 가벼운 것의 무게 차이입니다. 팔레트, 트럭, 설비에 짐을 고르게 나눕니다. "
        "무게 1이 비용 1이며, 0이면 사용한 상자가 모두 같은 무게를 싣습니다."
    )


@dataclass(frozen=True)
class ItemGroupSplitCost(EnterpriseConstraint):
    """Enterprise: item groups spread over several bins. Default: soft, weight 1."""

    name = "item_group_split_cost"
    label_en = "Keep groups together"
    label_ko = "묶음 유지"
    description_en = (
        "For every group in groups (items sharing a label, such as one customer's order), the number of bins "
        "beyond one that hold its items. One unit of cost is one extra bin; 0 means every group is in one bin."
    )
    description_ko = (
        "groups에서 같은 이름을 가진 물품 묶음(예: 한 고객의 주문)마다 그 물품이 담긴 상자가 하나를 넘는 수입니다. "
        "추가 상자 하나가 비용 1이며, 0이면 모든 묶음이 한 상자에 담깁니다."
    )
    kinds = {"groups": "index_labels"}
    groups: tuple[tuple[int, str], ...] = ()  # (item, group): positions in problem.items


@dataclass(frozen=True)
class MaxItemsPerBinCost(EnterpriseConstraint):
    """Enterprise: items in one bin beyond `value`. Default: hard, weight 1."""

    name = "max_items_per_bin_cost"
    label_en = "Items per bin"
    label_ko = "상자당 물품 수"
    description_en = (
        "Items a bin holds beyond value, such as slots or handling limits. One unit of cost is one item too "
        "many; 0 means no bin holds more than value items."
    )
    description_ko = (
        "상자에 value를 넘겨 담긴 물품 수입니다. 칸 수나 취급 한도에 씁니다. 초과한 물품 하나가 비용 1이며, 0이면 어느 "
        "상자도 value개보다 많이 담지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 10


@dataclass(frozen=True)
class BinExtraCapacityCost(EnterpriseConstraint):
    """Enterprise: a second measure of the items beyond what a bin holds. Default: hard, weight 1."""

    name = "bin_extra_capacity_cost"
    label_en = "Second capacity"
    label_ko = "추가 용량 한도"
    description_en = (
        "The sum of a second measure of a bin's items (volume, pieces, the weight of one ingredient) beyond "
        "the bin's limit: limit, or the bin's own entry in per_bin. amounts gives each item's amount; an item "
        "without an entry adds nothing, and a bin without a limit is never counted. Pick it once per extra "
        "measure. One unit of cost is one unit of that measure over; 0 means every bin is within its limit."
    )
    description_ko = (
        "상자에 담긴 물품들의 두 번째 척도(부피, 개수, 특정 성분의 무게 등) 합이 상자의 한도(limit, 또는 "
        "per_bin에 적은 그 상자의 값)를 넘긴 양입니다. amounts에 물품별 양을 적으며, 적지 않은 물품은 0이고 "
        "한도가 없는 상자는 세지 않습니다. 척도마다 한 번씩 고릅니다. 초과한 그 척도 1이 비용 1이며, 0이면 "
        "모든 상자가 한도 안에 있습니다."
    )
    kinds = {"amounts": "index_numbers", "limit": "amount", "per_bin": "index_numbers"}
    default_level = "hard"
    amounts: tuple[tuple[int, float], ...] = ()  # (item, amount)
    limit: float | None = None  # None = only the bins in per_bin have a limit
    per_bin: tuple[tuple[int, float], ...] = ()  # (bin, limit)


@dataclass(frozen=True)
class MaxDistinctClassesPerBinCost(EnterpriseConstraint):
    """Enterprise: too many different classes of item in one bin. Default: hard, weight 1."""

    name = "max_distinct_classes_per_bin_cost"
    label_en = "Classes per bin"
    label_ko = "상자당 품목 종류 수"
    description_en = (
        "Distinct classes among a bin's items beyond value. classes gives each item one class label, such as "
        "its product, its order or its department; an item without a class is never counted. One unit of cost "
        "is one class too many in one bin; 0 means no bin holds more than value classes."
    )
    description_ko = (
        "상자에 담긴 물품들의 서로 다른 분류 수가 value를 넘긴 만큼입니다. classes에 물품마다 분류 라벨 "
        "하나(품목, 주문, 부서 등)를 적으며, 분류가 없는 물품은 세지 않습니다. 한 상자에서 초과한 분류 하나가 "
        "비용 1이며, 0이면 어느 상자도 value가지보다 많은 분류를 담지 않습니다."
    )
    kinds = {"classes": "index_labels", "value": "count"}
    default_level = "hard"
    classes: tuple[tuple[int, str], ...] = ()  # (item, class)
    value: int = 1


@dataclass(frozen=True)
class ShipAloneCost(EnterpriseConstraint):
    """Enterprise: items that share a bin with an item that must be alone. Default: hard, weight 1."""

    name = "ship_alone_cost"
    label_en = "Ship alone"
    label_ko = "단독 포장"
    description_en = (
        "For every item in items that is in a bin, the other items in that bin, for goods that must have a "
        "bin to themselves. Two listed items in one bin count each other. One unit of cost is one item "
        "sharing a bin with a listed item; 0 means every listed item is alone in its bin."
    )
    description_ko = (
        "items에 적은 물품이 상자에 담겨 있을 때, 그 상자에 함께 담긴 다른 물품 수입니다. 상자 하나를 혼자 "
        "써야 하는 물품에 씁니다. 적은 물품 둘이 한 상자에 있으면 서로를 셉니다. 적은 물품과 상자를 함께 쓰는 "
        "물품 하나가 비용 1이며, 0이면 적은 물품이 모두 혼자 담깁니다."
    )
    kinds = {"items": "indices"}
    default_level = "hard"
    items: tuple[int, ...] = ()  # positions in the items


@dataclass(frozen=True)
class AllowedBinCost(EnterpriseConstraint):
    """Enterprise: items in a bin outside their allowed bins. Default: hard, weight 1."""

    name = "allowed_bin_cost"
    label_en = "Allowed bins"
    label_ko = "허용 상자"
    description_en = (
        "Items placed in a bin that is not among their allowed bins. allowed lists (item, bin) pairs, the bin "
        "being its position among the bins (0 is the first); an item with no pair may go in any bin. One unit "
        "of cost is one such item; 0 means every item is in a bin it may use."
    )
    description_ko = (
        "허용된 상자가 아닌 상자에 담긴 물품을 셉니다. allowed에 (물품, 상자) 쌍을 적으며, 상자는 상자들 "
        "가운데 위치(첫 상자가 0)입니다. 쌍이 없는 물품은 어느 상자에나 담을 수 있습니다. 그런 물품 하나가 "
        "비용 1이며, 0이면 모든 물품이 허용된 상자에 있습니다."
    )
    kinds = {"allowed": "index_pairs"}
    default_level = "hard"
    allowed: tuple[tuple[int, int], ...] = ()  # (item, bin)


@dataclass(frozen=True)
class BinPriceCost(EnterpriseConstraint):
    """Enterprise: what the bins in use cost, each at its own price. Default: soft, weight 1."""

    name = "bin_price_cost"
    label_en = "Bin prices"
    label_ko = "상자 가격"
    description_en = (
        "The price of every bin that holds an item: the bin's entry in prices, or price for a bin without "
        "one, the bin being its position among the bins (0 is the first). One unit of cost is one unit of "
        "price; 0 means only free bins are in use."
    )
    description_ko = (
        "물품이 담긴 상자마다 그 가격을 더합니다. prices에 적은 그 상자의 값, 없으면 price이며, 상자는 상자들 "
        "가운데 위치(첫 상자가 0)입니다. 가격 1이 비용 1이며, 0이면 값이 없는 상자만 쓰입니다."
    )
    kinds = {"prices": "index_numbers", "price": "amount"}
    prices: tuple[tuple[int, float], ...] = ()  # (bin, price)
    price: float = 0.0  # for a bin without an entry


@dataclass(frozen=True)
class MinBinFillCost(EnterpriseConstraint):
    """Enterprise: how far a used bin's load falls short of a minimum fill. Default: soft, weight 1."""

    name = "min_bin_fill_cost"
    label_en = "Minimum fill"
    label_ko = "최소 적재율"
    description_en = (
        "For every bin that holds an item, the weight its load falls short of min_ratio times the bin "
        "capacity, so that no bin ships mostly empty. An empty bin is never counted. One unit of cost is one "
        "unit of weight missing; 0 means every used bin is filled to min_ratio at least."
    )
    description_ko = (
        "물품이 담긴 상자마다 적재량이 min_ratio × 상자 용량에 모자란 무게입니다. 거의 빈 상자를 내보내지 "
        "않게 합니다. 빈 상자는 세지 않습니다. 모자란 무게 1이 비용 1이며, 0이면 사용한 상자가 모두 min_ratio "
        "이상 찹니다."
    )
    kinds = {"min_ratio": "ratio"}
    min_ratio: float = 0.5


bin_load_balance_cost = BinLoadBalanceCost()
item_group_split_cost = ItemGroupSplitCost()
max_items_per_bin_cost = MaxItemsPerBinCost()
bin_extra_capacity_cost = BinExtraCapacityCost()
max_distinct_classes_per_bin_cost = MaxDistinctClassesPerBinCost()
ship_alone_cost = ShipAloneCost()
allowed_bin_cost = AllowedBinCost()
bin_price_cost = BinPriceCost()
min_bin_fill_cost = MinBinFillCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all four default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([BinCapacityCost(), ColorConflictCost(), ItemConflictCost(), UsedBinsCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `bp.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each bin (``used_bins_cost``: the one bin count), before weight,
    exponent, offset and level rounding. Fetch it once and rescore with different
    weights without re-solving::

        raw = bp.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [BinCapacityCost(), UsedBinsCost(weight=10)])
        score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each bin contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are **rounded per bin** before summing (the same order as the
    engine). A second pick of a constraint reads the same raw costs with its own
    knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
