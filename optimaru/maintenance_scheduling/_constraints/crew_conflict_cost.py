from ..._constraint import Constraint


class CrewConflictCost(Constraint):
    """Calendar days two jobs of the same crew overlap. Default: hard, weight 1.

    Each crew owns one row, so a job occupies exactly one row for the days it runs.
    Two jobs of the same crew can sit in different (start date, crew) cells, so this is
    a global constraint."""

    name = "crew_conflict_cost"
    label_en = "Crew conflict"
    label_ko = "정비조 중복 배정"
    description_en = (
        "Calendar days on which two jobs of the same crew overlap, summed over every pair of "
        "jobs on one crew. One unit of cost is one day a pair of same-crew jobs runs at once; "
        "0 means no crew has two jobs on the same day."
    )
    description_ko = (
        "같은 정비조에 배정된 두 작업이 겹치는 날수를 작업 쌍마다 모두 더합니다. "
        "같은 정비조의 두 작업이 하루 겹칠 때마다 비용 1이며, 0이면 어느 정비조도 같은 날 두 작업을 맡지 않습니다."
    )
