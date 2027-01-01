from ..._constraint import Constraint


class AvoidedPeriodCost(Constraint):
    """Lessons in a period their subject avoids. Default: soft, weight 5.

    A parallel group counts once per member subject."""

    name = "avoided_period_cost"
    label_en = "Avoided periods"
    label_ko = "기피 교시"
    description_en = (
        "Lessons placed in a period their subject lists in avoided_periods (a parallel group counts once per "
        "member course). One unit of cost is one such lesson; 0 means no lesson sits in an avoided period."
    )
    description_ko = (
        "과목이 avoided_periods로 피하려는 교시에 놓인 수업 수입니다(분반 묶음은 강좌마다 1건으로 계산합니다). "
        "해당 수업마다 비용 1을 더하며, 0이면 기피 교시에 놓인 수업이 없습니다."
    )
