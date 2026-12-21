from ..._constraint import Constraint


class StationCapacityCost(Constraint):
    """Processing time above the cycle time, per station. Default: hard, weight 1."""

    name = "station_capacity_cost"
    label_en = "Station capacity"
    label_ko = "작업장 용량"
    description_en = (
        "Processing time a station carries beyond the cycle time, summed over the stations. "
        "One unit of cost is one time unit over the cycle; 0 means every station finishes within the cycle time."
    )
    description_ko = (
        "작업장마다 배정된 작업 시간의 합이 사이클 타임을 넘는 만큼을 모든 작업장에 걸쳐 더합니다. "
        "초과 시간 1단위가 비용 1이며, 0이면 모든 작업장이 사이클 타임 안에 작업을 마칩니다."
    )
