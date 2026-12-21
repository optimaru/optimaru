from ..._constraint import Constraint


class MakespanCost(Constraint):
    """Completion time of the last lot. Default: soft, weight 1."""

    name = "makespan_cost"
    label_en = "Makespan"
    label_ko = "메이크스팬"
    description_en = (
        "The latest completion time among the lots that completed their route. One unit is one time unit; "
        "0 means no lot has completed its route."
    )
    description_ko = (
        "공정을 모두 마친 로트 가운데 가장 늦은 완료 시각입니다. "
        "시간 1단위가 비용 1이며, 0이면 공정을 마친 로트가 없습니다."
    )
