from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class SeparateVehicleRequestsCost(EnterpriseConstraint):
    """Enterprise: listed pairs of requests served by one vehicle. Default: hard, weight 1."""

    name = "separate_vehicle_requests_cost"
    label_en = "Requests on separate vehicles"
    label_ko = "요청 차량 분리"
    description_en = (
        "Pairs of requests that must not be served by the same vehicle at all, even one after the other, such "
        "as loads of competing customers. A request is served by the vehicle that picks it up. One unit of "
        "cost is one listed pair on one vehicle; 0 means every pair is split over two vehicles."
    )
    description_ko = (
        "차례로 싣더라도 한 차량이 맡으면 안 되는 요청 쌍(예: 경쟁 관계인 고객의 화물) 가운데 같은 차량에 배정된 쌍의 "
        "수입니다. 요청의 차량은 픽업을 맡은 차량입니다. 같은 차량에 배정된 쌍 하나가 비용 1이며, 0이면 모든 쌍이 서로 "
        "다른 차량에 배정됩니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (request, request): positions in plan.deliveries
