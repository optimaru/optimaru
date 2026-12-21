from ..._constraint import Constraint


class TeamConflictCost(Constraint):
    """Pairs of assignments one team has on the same day (C(c, 2) per team-day cell). Default: hard, weight 1."""

    name = "team_conflict_cost"
    label_en = "Team double-booked on a day"
    label_ko = "같은 날 중복 배정된 팀"
    description_en = (
        "A team given more than one match slot on the same day. Each pair of a team's assignments on one "
        "day costs 1 (c assignments on a day give c(c-1)/2); 0 means every team plays at most once a day."
    )
    description_ko = (
        "한 팀이 같은 날 경기 슬롯을 두 개 이상 받은 경우입니다. 한 팀이 같은 날 받은 배정을 두 개씩 짝지은 "
        "쌍마다 비용 1이며(하루에 c개면 c(c-1)/2), 0이면 모든 팀이 하루에 한 번 이하로 경기합니다."
    )
