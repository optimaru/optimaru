from ..._constraint import Constraint


class ClassGapCost(Constraint):
    """Idle periods inside a class's day. Default: soft, weight 10."""

    name = "class_gap_cost"
    label_en = "Class gaps"
    label_ko = "학급 공강"
    description_en = (
        "Free periods between a class's first and last lesson of a day, summed over classes and days. "
        "One unit of cost is one idle period; 0 means every class day is one compact run."
    )
    description_ko = (
        "학급의 하루 첫 수업과 마지막 수업 사이에 빈 교시 수를 학급과 요일에 걸쳐 더합니다. "
        "빈 교시 1개가 비용 1이며, 0이면 모든 학급의 하루가 빈틈없이 이어집니다."
    )
