from ..._constraint import Constraint


class NonPreferredPeriodCost(Constraint):
    """Lessons outside their subject's preferred periods, when it has some. Default: soft, weight 1."""

    name = "non_preferred_period_cost"
    label_en = "Non-preferred periods"
    label_ko = "선호 교시 이탈"
    description_en = (
        "Lessons whose subject lists preferred_periods but that sit in another period (a subject without "
        "preferences never counts). One unit of cost is one such lesson; 0 means every lesson with a "
        "preference sits in a preferred period."
    )
    description_ko = (
        "과목에 preferred_periods가 있는데 그 밖의 교시에 놓인 수업 수입니다(선호 교시가 없는 과목은 제외합니다). "
        "해당 수업마다 비용 1을 더하며, 0이면 선호 교시가 있는 수업이 모두 선호 교시에 놓입니다."
    )
