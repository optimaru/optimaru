from ..._constraint import Constraint


class AssignmentCountImbalanceCost(Constraint):
    """LoadBalance unfairness of assignment counts per team. Default: medium, weight 1.

    Only teams that actually have assignments enter the balance (a team without
    assignments is not counted as load 0). The statistic crosses units, so this is a global constraint. The weight
    is in medium units; the domain folds the medium level into the engine soft level
    as `medium * 1e6`."""

    name = "assignment_count_imbalance_cost"
    label_en = "Uneven assignment counts across teams"
    label_ko = "팀별 배정 수 불균형"
    description_en = (
        "How unevenly the match slots are spread over the teams that play, on the medium level: "
        "sqrt(sum(count^2) - sum(count)^2 / n) over the n teams with at least one assignment, rounded to "
        "6 significant figures. One unit of cost is one unit of that spread; 0 means every playing team "
        "holds the same number of assignments."
    )
    description_ko = (
        "경기에 나서는 팀들 사이에 경기 슬롯이 얼마나 고르지 않게 나뉘었는지를 미디엄 수준에서 매깁니다. "
        "배정이 하나 이상인 n개 팀의 배정 수로 sqrt(제곱합 - 합의 제곱 / n)을 유효숫자 6자리로 계산합니다. "
        "이 값이 그대로 비용이며, 0이면 경기하는 모든 팀의 배정 수가 같습니다."
    )
