from ..._constraint import Constraint


class FixedSlotsCost(Constraint):
    """Lessons off their course's fixed slots. Default: hard, weight 1; structural, not flippable.

    Always 0 in the engine: every fixed slot becomes a pinned lesson the
    search never moves. ``level="soft"`` is refused."""

    name = "fixed_slots_cost"
    label_en = "Fixed slots"
    label_ko = "고정 시간"
    description_en = (
        "Lessons of a course that are not at the course's fixed_slots. The engine pins every fixed lesson, "
        "so the cost is 0 by construction; it cannot be made soft."
    )
    description_ko = (
        "강좌의 fixed_slots에 놓이지 않은 수업 수입니다. 엔진이 고정 수업을 그 시간에 고정해 두므로 비용은 늘 0이며, "
        "소프트 제약으로 바꿀 수 없습니다."
    )
