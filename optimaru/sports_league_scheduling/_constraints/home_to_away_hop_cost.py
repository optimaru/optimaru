from ..._constraint import Constraint


class HomeToAwayHopCost(Constraint):
    """Km traveled by a team going away in the round after a home match. Default: soft, weight 1.

    For pairs (m1 in round i, m2 in i+1) with m2.away == m1.home,
    dist(m1.home, m2.home) is charged."""

    name = "home_to_away_hop_cost"
    label_en = "Home-to-away travel"
    label_ko = "홈에서 원정으로 이동"
    description_en = (
        "Kilometres a team travels from its home ground to the next host "
        "when it plays at home in one round and away in the next. "
        "One unit of cost is one kilometre; 0 means no such trip."
    )
    description_ko = (
        "한 라운드를 홈에서 치르고 다음 라운드를 원정으로 치르는 팀이 연고지에서 다음 상대의 연고지까지 "
        "이동하는 거리(km)를 더합니다. 1km가 비용 1이며, 0이면 그런 이동이 없습니다."
    )
