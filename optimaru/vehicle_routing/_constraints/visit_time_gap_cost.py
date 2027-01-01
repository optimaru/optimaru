from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class VisitTimeGapCost(EnterpriseConstraint):
    """Enterprise: a visit that starts too soon or too long after another. Default: hard, weight 1."""

    name = "visit_time_gap_cost"
    label_en = "Time between visits"
    label_ko = "방문 간 시간 간격"
    description_en = (
        "For each listed pair (first, second), the seconds by which the second visit's service starts outside "
        "the allowed gap after the first: no sooner than min_gap_seconds and, when set, no later than "
        "max_gap_seconds, counted from the end of the first visit's service (from its start with from_end "
        "off). The two visits may be on different vehicles; a pair with an unassigned visit is not counted. "
        "One unit of cost is one second outside the gap; 0 means every pair keeps its gap."
    )
    description_ko = (
        "pairs에 지정한 쌍(먼저, 나중)마다 나중 방문의 서비스 시작이 허용 간격을 벗어난 시간(초)입니다. 먼저 방문의 "
        "서비스가 끝난 때(from_end를 끄면 시작한 때)부터 min_gap_seconds 이상, max_gap_seconds를 정했으면 그 "
        "이하여야 합니다. 두 방문은 다른 차량에 있어도 되며, 배정되지 않은 방문이 있는 쌍은 제외합니다. 벗어난 "
        "1초가 비용 1이며, 0이면 모든 쌍이 간격을 지킵니다."
    )
    kinds = {"pairs": "index_pairs", "min_gap_seconds": "amount", "max_gap_seconds": "amount", "from_end": "flag"}
    default_level = "hard"
    ordered = (("min_gap_seconds", "max_gap_seconds"),)
    pairs: tuple[tuple[int, int], ...] = ()  # (first, second) positions in plan.visits
    min_gap_seconds: float = 0.0
    max_gap_seconds: float | None = None  # None = no latest start
    from_end: bool = True  # count from the end of the first visit's service
