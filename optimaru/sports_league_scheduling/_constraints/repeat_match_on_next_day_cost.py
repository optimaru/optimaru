from ..._constraint import Constraint


class RepeatMatchOnNextDayCost(Constraint):
    """Matches whose return fixture is played in the very next round. Default: hard, weight 1.

    At most 1 point per match however many return fixtures are there."""

    name = "repeat_match_on_next_day_cost"
    label_en = "Return match in the next round"
    label_ko = "다음 라운드 리턴 매치"
    description_en = (
        "Matches whose return fixture (home and away swapped) is played in the very next round, "
        "counted at most once per match. One unit of cost is one such match; "
        "0 means no return fixture follows immediately."
    )
    description_ko = (
        "홈과 원정을 바꾼 리턴 매치가 바로 다음 라운드에 열리는 경기의 수이며, 경기마다 한 번만 셉니다. "
        "해당 경기마다 비용 1을 더하며, 0이면 리턴 매치가 곧바로 이어지는 경우가 없습니다."
    )
