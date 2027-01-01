from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "트롤리가 value를 넘겨 맡은 피킹 작업 수입니다. 한 번 순회하면서 담을 최대 라인 수가 정해져 있을 때 씁니다. "
        "초과한 피킹 작업 하나가 비용 1이며, 0이면 어느 트롤리도 value개보다 많이 맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 20
