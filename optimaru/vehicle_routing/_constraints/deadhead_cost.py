from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class DeadheadCost(EnterpriseConstraint):
    """Enterprise: long first and last legs. Default: soft, weight 1."""

    name = "deadhead_cost"
    label_en = "Stem distance"
    label_ko = "출발·복귀 구간 거리"
    description_en = (
        "Meters of a route's first leg (start depot to first stop) and last leg (last stop to end depot, when "
        "the route returns) together, beyond the vehicle's allowance: max_meters for every vehicle, or "
        "per_vehicle. One unit of cost is one meter over; 0 means every route works close to its depots."
    )
    description_ko = (
        "경로의 첫 구간(출발 차고지에서 첫 방문까지)과 마지막 구간(마지막 방문에서 도착 차고지까지, 복귀하는 "
        "경로만)의 미터 합이 차량의 허용치(모든 차량에 max_meters, 또는 per_vehicle)를 넘은 거리입니다. 초과한 "
        "1미터가 비용 1이며, 0이면 모든 경로의 출발·복귀 구간이 허용치 안에 있습니다."
    )
    kinds = {"max_meters": "amount", "per_vehicle": "index_numbers"}
    max_meters: float = 0.0
    per_vehicle: tuple[tuple[int, float], ...] = ()
