from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "않게 합니다. 피킹이 없는 트롤리는 제외합니다. 모자란 피킹 작업 하나가 비용 1이며, 0이면 사용한 "
        "트롤리가 모두 min_picks개 이상 맡습니다."
    )
    kinds = {"min_picks": "count"}
    min_picks: int = 1
