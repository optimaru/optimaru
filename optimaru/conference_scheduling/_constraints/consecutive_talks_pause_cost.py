from ..._constraint import Constraint


class ConsecutiveTalksPauseCost(Constraint):
    """Two talks of one speaker without the minimum pause between them. Valued by the sum of both durations.
    Default: hard, weight 1.
    """

    name = "consecutive_talks_pause_cost"
    label_en = "Pause between a speaker's talks"
    label_ko = "발표자 발표 간 휴식"
    description_en = (
        "For every pair of talks sharing a speaker without the minimum pause between them (overlapping, or too close "
        "on the same day), the combined duration of both talks in minutes. 0 means every speaker gets the pause."
    )
    description_ko = (
        "공통 발표자가 있는 두 발표 사이에 최소 휴식 시간이 없을 때마다(시간이 겹치거나 같은 날 너무 가까울 때) 두 "
        "발표의 길이(분)를 합쳐 더합니다. 0이면 모든 발표자가 발표 사이에 최소 휴식 시간을 가집니다."
    )
