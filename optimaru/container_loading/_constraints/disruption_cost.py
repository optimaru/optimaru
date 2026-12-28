from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Items in another container than in a reference plan (minimal-disruption replanning). Default: soft, weight
    1; in no default set.

    ``DisruptionCost(reference=earlier)`` takes a solved `ContainerLoadingProblemModel` (or its dict), matched
    by container and item id (the containers of a type with a quantity as "id#1", "id#2", ...). A unit is a
    container: the items that left its loading order. ``predecessor_weight`` adds that much per item whose
    predecessor in its loading order changed (default 0.0). It compares loading orders, so an item still in its
    container's order counts 0 even when it has no place there.
    """

    description_en = (
        "Items loaded into another container than in the reference plan, or left out of every container, counted "
        "at the container they left; with predecessor_weight, also that much per item whose predecessor in its "
        "container's loading order (the item loaded before it, or the start) changed. Items the reference does "
        "not load never count; 0 means every container keeps its reference items."
    )
    description_ko = (
        "기준 계획과 다른 컨테이너에 적재되었거나 어느 컨테이너에도 적재되지 않은 물품의 수입니다. 기준 계획의 "
        "컨테이너별로 집계합니다. predecessor_weight를 주면 적재 순서에서 바로 앞 물품(또는 맨 앞 자리)이 바뀐 "
        "물품마다 그만큼 더합니다. 기준 계획에서 적재되지 않은 물품은 세지 않으며, 0이면 모든 컨테이너가 기준 계획의 "
        "물품을 그대로 유지합니다."
    )
