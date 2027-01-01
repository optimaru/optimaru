from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinOpenFacilitiesCost(EnterpriseConstraint):
    """Enterprise: facilities in use short of `value`. Default: hard, weight 1."""

    name = "min_open_facilities_cost"
    label_en = "Minimum facilities to open"
    label_ko = "최소 개설 시설 수"
    description_en = (
        "Facilities in use short of value, a floor on how many sites open (for resilience, or coverage a "
        "contract asks for). One unit of cost is one facility too few; 0 means at least value facilities "
        "serve consumers."
    )
    description_ko = (
        "사용하는 시설 수가 value에 모자란 만큼입니다. 장애에 대비하거나 계약을 지키려고 거점을 일정 수 이상 열어야 "
        "할 때 씁니다. 모자란 시설 하나가 비용 1이며, 0이면 사용하는 시설이 value개 이상입니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 2
