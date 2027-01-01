from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxOpenFacilitiesCost(EnterpriseConstraint):
    """Enterprise: facilities opened beyond `value`. Default: hard, weight 1."""

    name = "max_open_facilities_cost"
    label_en = "Facilities to open"
    label_ko = "개설 시설 수"
    description_en = (
        "Facilities in use beyond value, a budget on how many sites may open. One unit of cost is one facility "
        "too many; 0 means at most value facilities serve consumers."
    )
    description_ko = (
        "value를 넘겨 사용하는 시설 수입니다. 열 수 있는 거점 수가 정해져 있을 때 씁니다. 초과한 시설 하나가 비용 "
        "1이며, 0이면 사용하는 시설이 value개 이하입니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 5
