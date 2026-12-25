from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Items whose selection differs from a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `KnapsackProblemModel` (or its dict),
    matched by item id. The unit is the value of `selected`: an item the reference selected that is now
    left out counts at selected, one the reference left out that is now selected at not selected. Items
    the reference does not list are new and never count."""

    description_en = (
        "Items whose selection was flipped from the reference plan: selected there and now left out, or left out "
        "there and now selected, counted at the reference choice. Items the reference does not list never count; "
        "0 means the selection is the reference one."
    )
    description_ko = (
        "기준 계획과 선택 여부가 달라진 물품의 수입니다(기준 계획에서 선택했으나 지금은 빠졌거나, 빠졌으나 지금은 "
        "선택됨). 기준 계획의 선택 여부를 기준으로 셉니다. 기준 계획에 없던 물품은 세지 않으며, 0이면 선택이 기준 "
        "계획과 같습니다."
    )
