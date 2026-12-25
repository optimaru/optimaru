from ..._constraint import Constraint


class SelectedValueCost(Constraint):
    """Total value of the selection, a reward (raw cost <= 0). Default: soft, weight 1; never hard."""

    name = "selected_value_cost"
    label_en = "Selected value"
    label_ko = "선택 물품 가치"
    description_en = (
        "The total value of the selected items, scored as a reward: the raw cost is minus the selected value "
        "(never positive), so a larger value scores better. It is always soft; level='hard' is refused."
    )
    description_ko = (
        "선택한 물품의 가치 합을 보상으로 계산합니다. 원시 비용은 이 가치 합에 음수를 붙인 값(0 이하)이므로 가치가 "
        "클수록 점수가 좋아집니다. 항상 소프트 제약이며 level='hard'는 거부됩니다."
    )
