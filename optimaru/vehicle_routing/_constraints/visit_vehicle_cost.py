from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class VisitVehicleCost(EnterpriseConstraint):
    """Enterprise: what it costs to serve a visit with a given vehicle. Default: soft, weight 1."""

    name = "visit_vehicle_cost"
    label_en = "Visit-vehicle cost"
    label_ko = "방문-차량 배정 비용"
    description_en = (
        "The sum of the listed costs (visit, vehicle, cost) over the visits served by that vehicle: a fee per "
        "order, a technician's ranking for a customer, or any graded preference. A pair that is not listed "
        "costs nothing. One unit of cost is one unit of the listed cost; 0 means no visit is on a vehicle it "
        "has a cost with."
    )
    description_ko = (
        "costs에 적은 (방문, 차량, 비용) 가운데 그 차량이 그 방문을 맡은 것의 비용을 더합니다. 주문당 수수료, 고객별 "
        "기사 순위 같은 단계가 있는 선호에 씁니다. 적지 않은 조합은 비용이 없습니다. 적은 비용의 1이 비용 1이며, "
        "0이면 비용이 적힌 차량에 오른 방문이 없습니다."
    )
    kinds = {"costs": "index_pair_numbers"}
    costs: tuple[tuple[int, int, float], ...] = ()  # (visit, vehicle, cost)
