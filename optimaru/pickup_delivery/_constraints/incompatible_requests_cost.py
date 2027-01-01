from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class IncompatibleRequestsCost(EnterpriseConstraint):
    """Enterprise: pairs of requests on board at the same time. Default: hard, weight 1."""

    name = "incompatible_requests_cost"
    label_en = "Incompatible loads"
    label_ko = "동시 적재 불가"
    description_en = (
        "Pairs of requests that must not be on board together, such as food and chemicals. They may ride the "
        "same vehicle one after the other. One unit of cost is one listed pair on board at once; 0 means no "
        "vehicle ever carries both loads of a pair."
    )
    description_ko = (
        "함께 실려 있으면 안 되는 요청의 쌍입니다(예: 식품과 화학 제품). 같은 차량이 차례로 나르는 것은 됩니다. "
        "쌍 하나가 동시에 실리면 비용 1이며, 0이면 어느 차량도 쌍의 두 짐을 함께 싣지 않습니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (request, request): positions in plan.deliveries
