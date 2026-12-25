from ..._constraint import Constraint


class CutWeightCost(Constraint):
    """Total weight of the cut edges, a reward (raw cost <= 0). Default: soft, weight 1; never hard."""

    name = "cut_weight_cost"
    label_en = "Cut weight"
    label_ko = "컷 가중치"
    description_en = (
        "The total weight of the edges whose endpoints are on different sides, scored as a reward: the raw cost is "
        "minus the cut weight (never positive), so a larger cut scores better. It is always soft; level='hard' is refused."
    )
    description_ko = (
        "양 끝 정점이 서로 다른 쪽에 놓인 간선의 가중치 합을 보상으로 계산합니다. 원시 비용은 컷 가중치에 음수를 "
        "붙인 값(0 이하)이므로 컷이 클수록 점수가 좋아집니다. 항상 소프트 제약이며 level='hard'는 거부됩니다."
    )
