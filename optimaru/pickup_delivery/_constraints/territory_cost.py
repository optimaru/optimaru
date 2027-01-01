from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TerritoryCost(EnterpriseConstraint):
    """Enterprise: requests served outside the vehicle's territories. Default: soft, weight 1."""

    name = "territory_cost"
    label_en = "Territory"
    label_ko = "담당 구역"
    description_en = (
        "Requests served by a vehicle whose territories do not include the request's zone. A request without "
        "a zone, or a vehicle without territories, is never counted. One unit of cost is one such request; 0 "
        "means every vehicle stays in its own territories."
    )
    description_ko = (
        "차량이 맡은 요청 가운데 그 차량의 담당 구역 밖에 있는 요청의 수입니다. 구역이 없는 요청이나 담당 구역이 없는 "
        "차량은 제외합니다. 그런 요청 하나가 비용 1이며, 0이면 모든 차량이 자기 구역 안에서만 일합니다."
    )
    kinds = {"request_zones": "index_labels", "vehicle_zones": "index_labels"}
    request_zones: tuple[tuple[int, str], ...] = ()  # (request, zone)
    vehicle_zones: tuple[tuple[int, str], ...] = ()  # (vehicle, zone); a vehicle may have several
