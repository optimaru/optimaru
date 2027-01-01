from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class DirectShipmentCost(EnterpriseConstraint):
    """Enterprise: requests with another stop between pickup and dropoff. Default: hard, weight 1."""

    name = "direct_shipment_cost"
    label_en = "Direct shipment"
    label_ko = "직송"
    description_en = (
        "Requests whose vehicle makes any other stop between their pickup and their dropoff, for loads that "
        "must go straight to their destination. requests lists them (None = every request). One unit of cost "
        "is one such request; 0 means every listed request is driven directly."
    )
    description_ko = (
        "픽업과 하차 사이에 차량이 다른 정차지에 들르는 요청의 수입니다. 목적지로 곧장 가야 하는 화물에 씁니다. "
        "requests에 대상 요청을 지정합니다(None이면 모든 요청). 그런 요청 하나가 비용 1이며, 0이면 지정한 요청이 "
        "모두 직행합니다."
    )
    kinds = {"requests": "indices"}
    default_level = "hard"
    requests: tuple[int, ...] | None = None  # positions in plan.deliveries; None = every request
