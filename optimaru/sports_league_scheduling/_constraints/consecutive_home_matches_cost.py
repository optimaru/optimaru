from ..._constraint import Constraint


class ConsecutiveHomeMatchesCost(Constraint):
    """Teams playing at home four or more rounds in a row. Default: hard, weight 1.

    The cost is the whole run length (a run of 4 costs 4, not the excess over 3).
    Several home matches in one round count once — what makes the run is the round
    being there at all."""

    name = "consecutive_home_matches_cost"
    label_en = "Consecutive home matches"
    label_ko = "연속 홈 경기"
    description_en = (
        "For each team, the full length of every run of four or more consecutive rounds played at home "
        "(a run of 4 costs 4). One unit of cost is one round of such a run; "
        "0 means no team plays at home more than three rounds in a row."
    )
    description_ko = (
        "팀마다 네 라운드 이상 연속으로 홈 경기를 치르는 구간의 길이를 모두 더합니다(4연속이면 4). "
        "그런 구간의 라운드 하나가 비용 1이며, 0이면 어느 팀도 세 라운드를 넘게 연속으로 홈 경기를 치르지 않습니다."
    )
