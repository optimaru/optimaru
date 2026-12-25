from ..._constraint import Constraint


class CrowdControlRiskCost(Constraint):
    """A crowd-risk talk in a timeslot that holds two or more other risky talks — the
    hallway overflows. Default: hard, weight 1."""

    name = "crowd_control_risk_cost"
    label_en = "Crowd control risk"
    label_ko = "혼잡 위험 발표 집중"
    description_en = (
        "The timeslot's duration in minutes for each talk with a crowd-control risk in a timeslot that holds three or "
        "more such talks. 0 means no timeslot has more than two risky talks."
    )
    description_ko = (
        "사람이 몰릴 위험이 있는 발표(crowd_control_risk)가 세 개 이상 몰린 시간대에서 그런 발표마다 시간대의 "
        "길이(분)를 더합니다. 0이면 어느 시간대에도 그런 발표가 두 개를 넘지 않습니다."
    )
