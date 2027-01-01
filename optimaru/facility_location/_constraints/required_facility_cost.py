from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class RequiredFacilityCost(EnterpriseConstraint):
    """Enterprise: listed facilities that serve no consumer. Default: hard, weight 1."""

    name = "required_facility_cost"
    label_en = "Required facilities"
    label_ko = "필수 시설"
    description_en = (
        "Facilities listed in facilities that serve no consumer: sites that are already running, or are "
        "committed, and must stay part of the network. One unit of cost is one listed facility left unused; "
        "0 means every listed facility serves at least one consumer."
    )
    description_ko = (
        "facilities에 지정한 시설 가운데 어느 수요처도 맡지 않은 시설의 수입니다. 이미 운영 중이거나 약정이 있어 "
        "네트워크에 남아야 하는 거점에 씁니다. 사용하지 않은 시설 하나가 비용 1이며, 0이면 지정한 시설이 모두 "
        "수요처를 하나 이상 맡습니다."
    )
    kinds = {"facilities": "indices"}
    default_level = "hard"
    facilities: tuple[int, ...] = ()  # positions in problem.facilities
