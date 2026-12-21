from ..._constraint import Constraint


class ConsecutiveAwayMatchesCost(Constraint):
    """The away mirror of `consecutive_home_matches_cost`. Default: hard, weight 1.

    This is the one that actually keeps teams from living on the road for weeks."""

    name = "consecutive_away_matches_cost"
    label_en = "Consecutive away matches"
    label_ko = "연속 원정 경기"
    description_en = (
        "For each team, the full length of every run of four or more consecutive rounds played away "
        "(a run of 4 costs 4). One unit of cost is one round of such a run; "
        "0 means no team plays away more than three rounds in a row."
    )
    description_ko = (
        "팀마다 네 라운드 이상 연속으로 원정 경기를 치르는 구간의 길이를 모두 더합니다(4연속이면 4). "
        "그런 구간의 라운드 하나가 비용 1이며, 0이면 어느 팀도 세 라운드를 넘게 연속으로 원정 경기를 치르지 않습니다."
    )
