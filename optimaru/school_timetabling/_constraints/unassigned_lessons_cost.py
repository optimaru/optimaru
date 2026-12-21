from ..._constraint import Constraint


class UnassignedLessonsCost(Constraint):
    """Weekly periods left without a slot. Default: hard, weight 1.

    Demoting it with ``level="soft"`` gives **partial timetabling** (the CP-SAT
    reference's relaxed weekly-period counts): the search gains unassign moves,
    so "leave it out" becomes an option, and the unfilled periods are reported
    as ``penalties["unassigned_lessons_cost"]`` instead of a hard violation.
    The weight is then the price of one unassigned period: give it
    :data:`UNASSIGNED_LESSONS_SOFT_WEIGHT` (10000) — at the default 1 a lesson
    would be dropped to save a single teacher gap."""

    name = "unassigned_lessons_cost"
    label_en = "Unassigned lessons"
    label_ko = "미배정 수업"
    description_en = (
        "Weekly periods of a course that have no time slot. One unit of cost is one unplaced period; "
        "0 means every course gets all of its weekly periods."
    )
    description_ko = (
        "강좌의 주당 시수 가운데 시간이 배정되지 않은 수업 수입니다. 배정되지 않은 수업 1시간이 비용 1이며, "
        "0이면 모든 강좌가 주당 시수를 다 채운 것입니다."
    )
