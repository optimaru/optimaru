from ..._constraint import Disruption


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
        "기준 계획과 다른 상자에 담긴 물건의 수입니다. 기준 계획의 상자별로 집계합니다. 기준 계획에서 담기지 않은 "
        "물건은 세지 않으며, 0이면 모든 물건이 기준 계획의 상자에 그대로 있습니다."
    )
