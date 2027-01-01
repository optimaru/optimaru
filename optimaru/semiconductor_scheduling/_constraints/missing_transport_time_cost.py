from ..._constraint import Constraint


class MissingTransportTimeCost(Constraint):
    """Material-handling time missing between consecutive route steps. Default: hard, weight 1."""

    name = "missing_transport_time_cost"
    label_en = "Missing transport time"
    label_ko = "부족한 반송 시간"
    description_en = (
        "Between consecutive route steps, the part of the transport time between their equipment groups that "
        "does not fit into the wait (without a transport entry, an overlap of the two steps counts too). One "
        "unit is one time unit short; 0 means every transfer fits."
    )
    description_ko = (
        "연속한 두 공정 사이에서 설비 그룹 간 반송 시간 중 대기 시간 안에 들어가지 못한 부분을 더합니다(반송 시간 "
        "항목이 없어도 두 공정이 겹치면 그만큼 더합니다). 모자란 반송 시간 1단위가 비용 1이며, 0이면 모든 반송이 시간 "
        "안에 이뤄집니다."
    )
