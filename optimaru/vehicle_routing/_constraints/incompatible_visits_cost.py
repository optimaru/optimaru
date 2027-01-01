from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class IncompatibleVisitsCost(EnterpriseConstraint):
    """Enterprise: pairs of visits that must not ride the same vehicle. Default: hard, weight 1."""

    name = "incompatible_visits_cost"
    label_en = "Incompatible visits"
    label_ko = "함께 배정할 수 없는 방문"
    description_en = (
        "Pairs of visits that must not be served by the same vehicle, such as food and chemicals, or two "
        "customers who must not share a truck. One unit of cost is one listed pair on one route; 0 means no "
        "route holds both visits of a pair."
    )
    description_ko = (
        "같은 차량이 함께 맡으면 안 되는 방문의 쌍입니다(예: 식품과 화학 제품, 한 차에 실을 수 없는 두 고객). "
        "한 경로에 쌍 하나가 함께 있으면 비용 1이며, 0이면 어느 경로에도 쌍의 두 방문이 함께 없습니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (visit, visit): positions in plan.visits
