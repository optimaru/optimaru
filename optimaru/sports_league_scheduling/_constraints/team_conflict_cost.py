from ..._constraint import Constraint


class TeamConflictCost(Constraint):
    """Pairs of matches in the same round sharing at least one team. Default: hard, weight 1.

    A pair sharing **both** teams (a fixture and its return) also counts once."""

    name = "team_conflict_cost"
    label_en = "Team conflict"
    label_ko = "팀 일정 충돌"
    description_en = (
        "Pairs of matches in the same round that share a team; a pair sharing both teams counts once. "
        "One unit of cost is one such pair; 0 means no team plays twice in a round."
    )
    description_ko = (
        "같은 라운드에 열리면서 한 팀 이상이 겹치는 경기 쌍의 수이며, 두 팀이 모두 겹치는 쌍도 한 번만 셉니다. "
        "해당 쌍마다 비용 1을 더하며, 0이면 한 라운드에 두 번 경기하는 팀이 없습니다."
    )
