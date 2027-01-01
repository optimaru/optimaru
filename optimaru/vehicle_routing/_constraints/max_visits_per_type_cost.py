from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxVisitsPerTypeCost(EnterpriseConstraint):
    """Enterprise: too many visits of one type on a vehicle. Default: hard, weight 1."""

    name = "max_visits_per_type_cost"
    label_en = "Visits per type"
    label_ko = "유형별 방문 수 한도"
    description_en = (
        "Visits of a type (visit_types: visit, type label) on one vehicle beyond that type's limit (limits: "
        "type label, most visits per vehicle), such as at most two installations per technician a day. A type "
        "without a limit is free. One unit of cost is one visit too many; 0 means no vehicle exceeds a limit."
    )
    description_ko = (
        "한 차량에 배정된 어떤 유형(visit_types: 방문, 유형 이름)의 방문이 그 유형의 한도(limits: 유형 이름, 차량당 "
        "최대 방문 수)를 넘은 수입니다. 예를 들어 기사 한 명에게 설치 작업을 하루 두 건까지만 배정할 때 씁니다. "
        "한도가 없는 유형은 제한이 없습니다. 초과한 방문 하나가 비용 1이며, 0이면 한도를 넘는 차량이 없습니다."
    )
    kinds = {"visit_types": "index_labels", "limits": "label_counts"}
    default_level = "hard"
    visit_types: tuple[tuple[int, str], ...] = ()
    limits: tuple[tuple[str, int], ...] = ()
