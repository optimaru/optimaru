from ..._constraint import Constraint


class DisallowedSlotCost(Constraint):
    """Lessons on a time their course may not use. Default: hard, weight 1.

    Forbidden slots and teacher/class unavailability are folded into one
    allowed-slot table by the conversion. Engine-only: the CP-SAT reference
    never creates a variable for such a time."""

    name = "disallowed_slot_cost"
    label_en = "Disallowed times"
    label_ko = "배정 불가 시간"
    description_en = (
        "Lessons placed on a time the course may not use: a forbidden slot, or a time a teacher or the "
        "class is unavailable. One unit of cost is one such lesson; 0 means every lesson sits on an allowed time."
    )
    description_ko = (
        "강좌가 쓸 수 없는 시간(금지 시간, 교사나 학급의 불가 시간)에 놓인 수업 수입니다. "
        "해당 수업마다 비용 1을 더하며, 0이면 모든 수업이 허용된 시간에 있습니다."
    )
