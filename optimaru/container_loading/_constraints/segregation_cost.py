from ..._constraint import Constraint


class SegregationCost(Constraint):
    """Items a segregation rule keeps apart that are not. Default: hard, weight 1.

    Each pair of placed items in one container whose `segregation_class`es a rule of the
    problem's `segregation_rules` keeps out of one container counts 1, and so does each pair
    whose classes must keep a `distance` and stand closer than it in the floor plane."""

    name = "segregation_cost"
    label_en = "Segregation"
    label_ko = "혼적 금지"
    description_en = (
        "The pairs of items in one container whose segregation classes may not share a "
        "container, plus the pairs whose classes must keep a distance and stand closer than it "
        "(the larger of the gaps between their footprints along the length and across). One "
        "unit of cost is one such pair; 0 means every segregation rule holds."
    )
    description_ko = (
        "한 컨테이너에 함께 실으면 안 되는 혼적 금지 등급(segregation_class)의 물품 쌍과, "
        "일정 거리를 두어야 하는데 그보다 가까이 놓인 물품 쌍(길이 방향과 폭 방향으로 바닥 면 "
        "사이 간격 중 큰 값)을 셉니다. 한 쌍이 비용 1이며, 0이면 모든 혼적 금지 규칙이 "
        "지켜졌습니다."
    )
