from ..._constraint import Constraint


class AwayToAwayHopCost(Constraint):
    """Km a team with two away matches in consecutive rounds travels from one host to the next. One total. Default:
    soft, weight 1.
    """

    name = "away_to_away_hop_cost"
    label_en = "Away-to-away travel"
    label_ko = "원정에서 원정으로 이동"
    description_en = (
        "Kilometres a team playing away in two consecutive rounds travels straight from one host's ground "
        "to the next. One unit of cost is one kilometre; 0 means no such trip."
    )
    description_ko = (
        "두 라운드 연속으로 원정을 치르는 팀이 한 상대의 연고지에서 다음 상대의 연고지로 곧장 이동하는 "
        "거리(km)를 더합니다. 1km가 비용 1이며, 0이면 그런 이동이 없습니다."
    )
