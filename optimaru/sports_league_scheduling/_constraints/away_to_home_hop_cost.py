from ..._constraint import Constraint


class AwayToHomeHopCost(Constraint):
    """Km a team playing at home after an away round travels back. Default: soft, weight 1.

    The distance is dist(m1.home, m1.away) of the **earlier** match — it depends only on
    m1, so the later match contributes the earlier match's distance, not its own."""

    name = "away_to_home_hop_cost"
    label_en = "Away-to-home travel"
    label_ko = "원정에서 홈으로 이동"
    description_en = (
        "Kilometres a team travels back home when it plays away in one round and at home in the next "
        "(the distance of the earlier away match). One unit of cost is one kilometre; 0 means no such trip."
    )
    description_ko = (
        "한 라운드를 원정으로 치르고 다음 라운드를 홈에서 치르는 팀이 연고지로 돌아오는 거리(km, 앞선 원정 "
        "경기의 거리)를 더합니다. 1km가 비용 1이며, 0이면 그런 이동이 없습니다."
    )
