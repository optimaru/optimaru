from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class RequestVehicleCost(EnterpriseConstraint):
    """Enterprise: a cost for each listed (request, vehicle) assignment. Default: soft, weight 1."""

    name = "request_vehicle_cost"
    label_en = "Request-vehicle cost"
    label_ko = "요청·차량별 비용"
    description_en = (
        "The sum of the costs listed in costs as (request, vehicle, cost) for every request picked up by that "
        "vehicle: a carrier's fee per order, or a ranking of which driver suits which customer. A pair that is "
        "not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no listed "
        "assignment is used."
    )
    description_ko = (
        "costs에 (요청, 차량, 비용)으로 지정한 값을, 그 차량이 픽업한 요청마다 더합니다. 운송사의 건당 요금이나 "
        "고객별로 선호하는 기사 순위를 반영할 때 씁니다. 지정하지 않은 조합은 비용이 없습니다. 지정한 값 1이 비용 "
        "1이며, 0이면 비용을 지정한 (요청, 차량) 조합이 하나도 쓰이지 않습니다."
    )
    kinds = {"costs": "index_pair_numbers"}
    costs: tuple[tuple[int, int, float], ...] = ()  # (request, vehicle, cost)
