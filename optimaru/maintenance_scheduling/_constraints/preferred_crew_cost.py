from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PreferredCrewCost(EnterpriseConstraint):
    """Enterprise: jobs not done by their preferred crew. Default: soft, weight 1."""

    name = "preferred_crew_cost"
    label_en = "Preferred crew"
    label_ko = "선호 작업조"
    description_en = (
        "Jobs done by a crew other than one listed for them in preferred, such as the crew certified for the "
        "equipment. One unit of cost is one such job; 0 means every listed job goes to a preferred crew."
    )
    description_ko = (
        "preferred에 지정된 작업조(예: 그 설비 자격이 있는 작업조)가 아닌 조가 맡은 작업의 수입니다. 그런 작업 하나가 "
        "비용 1이며, 0이면 지정한 작업이 모두 선호 작업조에 배정됩니다."
    )
    kinds = {"preferred": "index_pairs"}
    preferred: tuple[tuple[int, int], ...] = ()  # (job, crew)
