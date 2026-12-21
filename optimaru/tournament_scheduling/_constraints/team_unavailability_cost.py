from ..._constraint import Constraint


class TeamUnavailabilityCost(Constraint):
    """(team, day) unavailability facts with at least one assignment on them. Default: hard, weight 1.

    Counted **per fact**, not per assignment — two facts in one cell give 2, three
    assignments on one fact still give 1."""

    name = "team_unavailability_cost"
    label_en = "Team plays on an unavailable day"
    label_ko = "출전할 수 없는 날의 경기"
    description_en = (
        "A team scheduled on a day it cannot play. Each unavailability fact whose team holds at least one "
        "assignment on that day costs 1, however many assignments it holds there; 0 means no team plays on "
        "an unavailable day."
    )
    description_ko = (
        "팀이 출전할 수 없는 날에 경기가 잡힌 경우입니다. 출전 불가 일정마다, 그날 그 팀에 배정이 하나라도 "
        "있으면 배정 수와 상관없이 비용 1이며, 0이면 어떤 팀도 출전할 수 없는 날에 경기하지 않습니다."
    )
