from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class RequiredCompanionCost(EnterpriseConstraint):
    """Enterprise: a visit on a vehicle that lacks a visit it depends on. Default: hard, weight 1."""

    name = "required_companion_cost"
    label_en = "Required companion visits"
    label_ko = "동반 방문 요구"
    description_en = (
        "Visits of a dependent type (visit_types: visit, type label) on a vehicle that serves no visit of the "
        "type it requires (requires: dependent type, required type), such as a delivery that needs the "
        "equipment another stop of the same route loads. One unit of cost is one such visit; 0 means every "
        "dependent visit rides with a visit of its required type."
    )
    description_ko = (
        "어떤 유형(visit_types: 방문, 유형 이름)의 방문이, 그 유형이 요구하는 유형(requires: 의존 유형, 필요한 "
        "유형)의 방문이 하나도 없는 차량에 배정된 경우의 수입니다. 예를 들어 같은 경로의 다른 정차지에서 실은 장비가 "
        "필요한 배송에 씁니다. 그런 방문 하나가 비용 1이며, 0이면 의존하는 방문이 모두 필요한 유형의 방문과 같은 "
        "차량에 있습니다."
    )
    kinds = {"visit_types": "index_labels", "requires": "label_pairs"}
    default_level = "hard"
    visit_types: tuple[tuple[int, str], ...] = ()
    requires: tuple[tuple[str, str], ...] = ()  # (dependent type, required type)
