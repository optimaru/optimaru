from ..._constraint import Constraint


class LatencyCost(Constraint):
    """Sum of the times taken to reach each stop. Default: soft, weight 0 (opt-in)."""

    name = "latency_cost"
    label_en = "Latency"
    label_ko = "누적 도착 시간"
    description_en = (
        "The time from each vehicle's departure to its arrival at every stop, summed over the stops. "
        "One unit of cost is one second; 0 means no stop is served. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량이 출발한 뒤 각 정차지에 도착하기까지 걸린 시간을 모든 정차지에 대해 더합니다. 1초가 비용 "
        "1이며, 방문하는 정차지가 없으면 0입니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
