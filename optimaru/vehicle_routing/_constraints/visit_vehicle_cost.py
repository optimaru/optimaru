from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "costs에 (방문, 차량, 비용)으로 지정한 값을, 그 차량이 맡은 방문마다 더합니다. 주문당 수수료나 고객별로 "
        "선호하는 기사 순위를 반영할 때 씁니다. 지정하지 않은 조합은 비용이 없습니다. 지정한 값 1이 비용 1이며, "
        "0이면 비용을 지정한 (방문, 차량) 조합이 하나도 쓰이지 않습니다."
    )
    kinds = {"costs": "index_pair_numbers"}
    costs: tuple[tuple[int, int, float], ...] = ()  # (visit, vehicle, cost)
