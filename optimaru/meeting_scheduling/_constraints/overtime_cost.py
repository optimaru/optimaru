from ..._constraint import Constraint


class OvertimeCost(Constraint):
    """Meetings ending past the end of the calendar. Default: hard, weight 1.

    The case where no TimeGrain exists at the last grain index. The raw cost is
    that index, not the overrun, so
    running further over costs more."""

    name = "overtime_cost"
    label_en = "Overtime"
    label_ko = "달력 범위 초과"
    description_en = (
        "Meetings that run past the end of the calendar (no time grain exists at their last grain index). "
        "Such a meeting costs its last grain index, not the length of the overrun, so running further over "
        "costs more; 0 means every meeting ends on an existing time grain."
    )
    description_ko = (
        "달력 끝을 넘겨 끝나는 회의(마지막 그레인 인덱스에 해당하는 시간 그레인이 없는 회의)마다 마지막 "
        "그레인 인덱스를 비용으로 더합니다. 비용은 넘친 길이가 아니라 마지막 그레인 인덱스이므로 더 멀리 "
        "넘어갈수록 비용이 커집니다. 0이면 모든 회의가 실제로 존재하는 시간 그레인에서 끝납니다."
    )
