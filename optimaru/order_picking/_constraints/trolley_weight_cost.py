from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "트롤리에 실린 피킹 작업의 무게가 한도(max_weight, 또는 per_trolley에 지정한 그 트롤리의 값)를 넘긴 양입니다. "
        "weights에 피킹 작업별 무게를 지정하며, 지정하지 않은 작업은 무게가 0이고 한도가 없는 트롤리는 제외합니다. "
        "초과한 무게 1이 비용 1이며, 0이면 모든 트롤리의 무게가 한도 안에 있습니다."
    )
    kinds = {"weights": "index_numbers", "max_weight": "amount", "per_trolley": "index_numbers"}
    default_level = "hard"
    weights: tuple[tuple[int, float], ...] = ()  # (pick task, weight)
    max_weight: float | None = None  # None = only the trolleys in per_trolley have a limit
    per_trolley: tuple[tuple[int, float], ...] = ()  # (trolley, limit)
