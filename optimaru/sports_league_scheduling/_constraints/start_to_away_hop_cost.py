from ..._constraint import Constraint


class StartToAwayHopCost(Constraint):
    """Km the away team travels from its home to a match in a round with no round index
    right before it (the season's **first** round, or the first round after a gap in the
    indices). Default: soft, weight 1."""

    name = "start_to_away_hop_cost"
    label_en = "Travel to the first round"
    label_ko = "첫 라운드 원정 이동"
    description_en = (
        "Kilometres each away team travels from its home to a match in a round with no round index "
        "right before it (the season's first round, or the first round after a gap in the indices). "
        "One unit of cost is one kilometre; 0 means no such trip."
    )
    description_ko = (
        "바로 앞 라운드 번호가 없는 라운드(시즌 첫 라운드, 또는 라운드 번호가 비는 구간 바로 뒤의 라운드)의 "
        "경기마다 원정 팀이 연고지에서 경기장까지 이동하는 거리(km)를 더합니다. "
        "1km가 비용 1이며, 0이면 그런 이동이 없습니다."
    )
