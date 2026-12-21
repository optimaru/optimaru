"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`bs.solve(problem)`) searches on the default assembly: the five default
constraints at their default weights (the other three, `board_area_cost`, `shipping_cost`
and `box_type_cost`, are opt-in: weight 0). This module is the alternative path next to it:
pick constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.box_sizing as bs
    from optimaru.box_sizing.constraints import BoxTypeCost, VoidVolumeCost, get_constraints

    bs.solve(problem, constraints=get_constraints())               # the defaults as-is
    bs.solve(problem, constraints=[                                 # one default changed
        BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec
        for spec in get_constraints()
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``void_volume_cost``
is ``VoidVolumeCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1, but 0 for BoardAreaCost, ShippingCost and BoxTypeCost:
               off until picked with a weight). The problem carries no weights;
               ``bs.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``,
               per box for the six per-box constraints and on the one count for
               BoxTypeLimitCost and BoxTypeCost.
- ``offset``   (keyword) shifts that shaping; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is. With an offset it is refused on hard,
               because hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. ``bs.constraint_costs(problem, picks)`` keys the
second pick ``"void_volume_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``VoidVolumeCost`` -> ``void_volume_cost``). The core derives them mechanically, so
there is no hand-maintained alias table — check them with `bs.list_constraints()`.
"""

from dataclasses import dataclass

from .._constraint import Constraint, Disruption, EnterpriseConstraint, Level, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

__all__ = [
    "AllowedBoxCost",
    "BoardAreaCost",
    "BoxCost",
    "BoxTypeCost",
    "BoxTypeLimitCost",
    "BoxWeightCost",
    "Constraint",
    "DisruptionCost",
    "Level",
    "MinBoxFillCost",
    "ParcelClearanceCost",
    "ParcelFitCost",
    "Score",
    "ShippingCost",
    "VoidVolumeCost",
    "allowed_box_cost",
    "board_area_cost",
    "box_cost",
    "box_type_cost",
    "box_type_limit_cost",
    "box_weight_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "min_box_fill_cost",
    "parcel_clearance_cost",
    "parcel_fit_cost",
    "score",
    "shipping_cost",
    "void_volume_cost",
]


class ParcelFitCost(Constraint):
    """A parcel must fit its box in some rotation. Default: hard, weight 1."""

    name = "parcel_fit_cost"
    label_en = "Parcel fits its box"
    label_ko = "상자에 들어가는 크기"
    description_en = (
        "For each box, over the parcels that ship in it, the length by which the parcel exceeds the box, "
        "summed over the three sides sorted by length (so any rotation counts). "
        "0 means every parcel fits its box."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물이 상자보다 긴 만큼을, 세 변을 길이순으로 맞대어 모두 더합니다"
        "(어느 방향으로 돌려도 됩니다). 0이면 모든 화물이 상자에 들어갑니다."
    )


class BoxWeightCost(Constraint):
    """A parcel may not weigh more than its box carries. Default: hard, weight 1."""

    name = "box_weight_cost"
    label_en = "Box weight limit"
    label_ko = "상자 허용 무게"
    description_en = (
        "For each box, over the parcels that ship in it, the parcel's weight above the box's max_weight. "
        "0 means no parcel is too heavy for its box; a box without a max_weight never costs."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 무게가 상자의 허용 무게(max_weight)를 넘는 만큼을 모두 더합니다. "
        "0이면 허용 무게를 넘는 화물이 없으며, 허용 무게가 없는 상자는 비용이 없습니다."
    )


class VoidVolumeCost(Constraint):
    """The air shipped: box volume not filled by the parcel. Default: soft, weight 1."""

    name = "void_volume_cost"
    label_en = "Void volume"
    label_ko = "빈 공간 부피"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x (box volume - parcel volume): "
        "the air shipped. 0 means every parcel fills its box."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x (상자 부피 - 화물 부피)를 모두 더합니다. "
        "배송되는 빈 공간이며, 0이면 모든 화물이 상자를 가득 채웁니다."
    )


class BoxCost(Constraint):
    """What the boxes shipped cost. Default: soft, weight 1.

    It shares the soft level with the void volume, so its weight says how much
    volume one unit of cost is worth."""

    name = "box_cost"
    label_en = "Box cost"
    label_ko = "상자 비용"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x the box's cost. "
        "0 means the boxes in use cost nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 상자 단가(cost)를 모두 더합니다. 0이면 쓰는 상자에 비용이 없습니다."
    )


class BoardAreaCost(Constraint):
    """The board the boxes shipped are made of. Default: soft, weight 0 (opt-in).

    Pick it with a weight to prefer the boxes that use less board: its weight says how much
    volume one unit of area is worth, as it shares the soft level with the void volume."""

    name = "board_area_cost"
    label_en = "Board area"
    label_ko = "골판지 면적"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x 2 (lw + lh + wh): the board of the boxes "
        "shipped. Opt-in: at the default weight 0 it scores nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 2(lw + lh + wh)를 모두 더합니다. 배송되는 상자의 골판지 "
        "면적이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )


class ShippingCost(Constraint):
    """What the parcels cost to ship by billed weight. Default: soft, weight 0 (opt-in).

    A shipment bills its weight, or its box's dimensional weight (ceil(box volume /
    dim_divisor)) when that is more, and pays the price of that weight in the rate table of
    its zone. Its weight says how much volume one unit of money is worth; to minimise the
    shipping cost alone, pick it with `void_volume_cost` and `box_cost` left out."""

    name = "shipping_cost"
    label_en = "Shipping cost"
    label_ko = "운송비"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x the price of a shipment's billed weight "
        "(its weight, or the box's dimensional weight when that is more) in the rate table of its zone. "
        "0 without rate tables; opt-in: at the default weight 0 it scores nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 청구 중량(화물 무게와 상자 부피중량 중 큰 값)에 대한 "
        "그 존 요율표의 운임을 모두 더합니다. 요율표가 없으면 0이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )


class BoxTypeLimitCost(Constraint):
    """At most max_box_types distinct boxes may be in use. Default: hard, weight 1.

    A step function of "is this box used at all", which is why the solver has
    its own moves that close, open and swap a size."""

    name = "box_type_limit_cost"
    label_en = "Box type limit"
    label_ko = "상자 종류 수 제한"
    description_en = (
        "The number of distinct boxes in use (those a parcel ships in and the required ones) above "
        "max_box_types. 0 means the limit holds; a problem without max_box_types never costs."
    )
    description_ko = (
        "쓰는 상자 종류(화물이 나가는 상자와 required 상자)의 수가 max_box_types를 넘는 만큼입니다. "
        "0이면 제한을 지키며, max_box_types가 없으면 비용이 없습니다."
    )


class BoxTypeCost(Constraint):
    """The number of distinct boxes in use. Default: soft, weight 0 (opt-in).

    Pick it with a weight to give every size a fixed cost: the weight is what
    stocking one more size costs, in the units of the soft level."""

    name = "box_type_cost"
    label_en = "Box types in use"
    label_ko = "쓰는 상자 종류 수"
    description_en = (
        "The number of distinct boxes in use (those a parcel ships in and the required ones). "
        "Its weight is the fixed cost of stocking one more size; at the default weight 0 it scores nothing."
    )
    description_ko = (
        "쓰는 상자 종류(화물이 나가는 상자와 required 상자)의 수입니다. "
        "가중치가 상자 종류 하나를 더 두는 고정 비용이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )


class DisruptionCost(Disruption):
    """Parcels in another box than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `BoxSizingProblemModel` (or its dict),
    matched by parcel id: per candidate box, the parcels it took in the reference that now ship in another
    box (each parcel 1, whatever its quantity)."""

    description_en = (
        "Parcels that ship in another box than in the reference plan, counted at the box they left; each parcel "
        "costs 1, whatever its quantity. Parcels the reference does not box never count; 0 means every parcel "
        "keeps its reference box."
    )
    description_ko = (
        "기준 계획과 다른 상자로 나가는 화물의 수로, 화물이 떠난 상자에서 셉니다. 화물마다 수량과 "
        "관계없이 비용 1입니다. 기준 계획에서 상자가 없던 화물은 세지 않으며, 0이면 모든 화물이 기준 "
        "계획의 상자를 그대로 씁니다."
    )


#: Ready-made default instances (``void_volume_cost`` is ``VoidVolumeCost()``).
parcel_fit_cost = ParcelFitCost()
box_weight_cost = BoxWeightCost()
void_volume_cost = VoidVolumeCost()
box_cost = BoxCost()
board_area_cost = BoardAreaCost()
shipping_cost = ShippingCost()
box_type_limit_cost = BoxTypeLimitCost()
box_type_cost = BoxTypeCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    parcel_fit_cost,
    box_weight_cost,
    void_volume_cost,
    box_cost,
    board_area_cost,
    shipping_cost,
    box_type_limit_cost,
    box_type_cost,
)


@dataclass(frozen=True)
class MinBoxFillCost(EnterpriseConstraint):
    """Enterprise: shipments that fill too little of their box. Default: soft, weight 1."""

    name = "min_box_fill_cost"
    label_en = "Minimum box fill"
    label_ko = "상자 최소 채움률"
    description_en = (
        "For every parcel in a box, quantity x (min_ratio x box volume - parcel volume) when that is positive, "
        "so that nothing ships in a box that is mostly air. One unit of cost is one unit of volume missing in "
        "one shipment; 0 means every shipment fills min_ratio of its box at least."
    )
    description_ko = (
        "상자에 담긴 화물마다, 화물 부피가 상자 부피의 min_ratio배에 모자란 양에 수량을 곱한 값입니다. 대부분이 "
        "빈 공간인 상자로 나가는 일을 막습니다. 한 건의 배송에서 모자란 부피 1이 비용 1이며, 0이면 모든 배송이 "
        "상자의 min_ratio 이상을 채웁니다."
    )
    kinds = {"min_ratio": "fraction"}
    min_ratio: float = 0.5


@dataclass(frozen=True)
class AllowedBoxCost(EnterpriseConstraint):
    """Enterprise: parcels shipped in a box they may not use. Default: hard, weight 1."""

    name = "allowed_box_cost"
    label_en = "Allowed boxes"
    label_ko = "허용 상자"
    description_en = (
        "Parcels that ship in a box that is not among their allowed boxes, such as goods that need a "
        "reinforced or an insulated box. allowed lists (parcel, box) pairs, both positions in the problem's "
        "lists; a parcel with no pair may use any box. One unit of cost is one shipment (the parcel's "
        "quantity) in such a box; 0 means every parcel ships in a box it may use."
    )
    description_ko = (
        "허용된 상자가 아닌 상자로 나가는 화물입니다. 보강 상자나 보냉 상자가 필요한 물품에 씁니다. allowed에 "
        "(화물, 상자) 쌍을 문제 목록에서의 위치로 적으며, 쌍이 없는 화물은 어느 상자든 쓸 수 있습니다. 그런 "
        "상자로 나가는 배송 한 건(화물의 수량)이 비용 1이며, 0이면 모든 화물이 허용된 상자로 나갑니다."
    )
    kinds = {"allowed": "index_pairs"}
    default_level = "hard"
    allowed: tuple[tuple[int, int], ...] = ()  # (parcel, box): positions in problem.parcels / problem.boxes


@dataclass(frozen=True)
class ParcelClearanceCost(EnterpriseConstraint):
    """Enterprise: too little room around a parcel for cushioning. Default: hard, weight 1."""

    name = "parcel_clearance_cost"
    label_en = "Cushioning clearance"
    label_ko = "완충 여유 공간"
    description_en = (
        "For every listed parcel in a box, the length by which the box's sides fall short of the parcel's "
        "sides plus clearance, compared side by side from the shortest to the longest, so that fragile "
        "goods have room for cushioning. clearance is the room added to each of the three sides in total "
        "(both faces together). parcels lists positions in the problem's parcels; empty means every parcel. "
        "One unit of cost is one unit of length missing, counted once per parcel whatever its quantity; 0 "
        "means every listed parcel has clearance to spare on each side."
    )
    description_ko = (
        "parcels에 적은 화물마다, 그 상자의 각 변이 화물의 변에 clearance를 더한 길이에 모자란 양입니다. 짧은 변부터 "
        "긴 변까지 차례로 견주며, 깨지기 쉬운 물품에 완충재를 넣을 자리를 둡니다. clearance는 세 변 각각에 더하는 "
        "여유의 합(양쪽 면을 합친 값)입니다. parcels에 문제의 화물 목록에서의 위치를 적고, 비워 두면 모든 "
        "화물입니다. 모자란 길이 1이 비용 1이고 수량과 상관없이 화물마다 한 번 세며, 0이면 지정한 화물 모두가 "
        "각 변에 clearance만큼의 여유를 가집니다."
    )
    kinds = {"clearance": "amount", "parcels": "indices"}
    default_level = "hard"
    clearance: float = 0.0
    parcels: tuple[int, ...] = ()  # positions in problem.parcels; empty: every parcel


min_box_fill_cost = MinBoxFillCost()
allowed_box_cost = AllowedBoxCost()
parcel_clearance_cost = ParcelClearanceCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all eight constraints at their defaults
    (`board_area_cost`, `shipping_cost` and `box_type_cost` at weight 0, so five of them score).

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, list the others as they are::

        [BoxCost(weight=1000) if spec.name == "box_cost" else spec for spec in get_constraints()]

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `bs.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each box, or the one count of the two box-type constraints (before
    weight, exponent, offset and level rounding). Fetch it once and rescore with
    different weights without re-solving::

        raw = bs.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [VoidVolumeCost(), BoxTypeCost(weight=2_000_000)])

    No solver and no search are involved. The arithmetic matches the engine —
    each box contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per box** before summing. A second pick of a
    constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
