from ..._constraint import Constraint


class WeightedTardinessCost(Constraint):
    """Lot tardiness multiplied by its priority. Default: soft, weight 10."""

    name = "weighted_tardiness_cost"
    label_en = "Weighted lot tardiness"
    label_ko = "가중 로트 납기 지연"
    description_en = (
        "For every lot with a completed route, the time its completion passes its due time, multiplied by "
        "the lot's priority. One unit is one priority-weighted time unit late; 0 means every lot is on time."
    )
    description_ko = (
        "공정을 모두 마친 로트마다 완료 시각이 납기를 넘긴 시간에 로트 우선순위를 곱해 더합니다. "
        "우선순위를 곱한 지연 시간 1단위가 비용 1이며, 0이면 모든 로트가 납기를 지킵니다."
    )
