from ..._constraint import Constraint


class AwayToEndHopCost(Constraint):
    """Km the away team travels home after a match in a round with no round index right
    after it (the season's **last** round, or the last round before a gap in the indices).
    Default: soft, weight 1."""

    name = "away_to_end_hop_cost"
    label_en = "Travel home after the last round"
    label_ko = "마지막 라운드 후 귀환 이동"
    description_en = (
        "Kilometres each away team travels home after a match in a round with no round index "
        "right after it (the season's last round, or the last round before a gap in the indices). "
        "One unit of cost is one kilometre; 0 means no such trip."
    )
    description_ko = (
        "바로 다음 라운드 번호가 없는 라운드(시즌 마지막 라운드, 또는 라운드 번호가 비는 구간 바로 앞의 "
        "라운드)의 경기마다 원정 팀이 연고지로 돌아가는 거리(km)를 더합니다. "
        "1km가 비용 1이며, 0이면 그런 이동이 없습니다."
    )
