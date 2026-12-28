from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class ShiftCountImbalanceCost(_EsConstraint):
    """How unevenly the shifts are spread over the employees: sqrt(sum of squared deviations from the mean count),
    as one total. Default: soft, weight 1.
    """

    name = "shift_count_imbalance_cost"
    label_en = "Shift count imbalance"
    label_ko = "근무 수 불균형"
    description_en = (
        "How unevenly the shifts are spread: the square root of the summed squared deviations of each employee's "
        "shift count from the mean, rounded to six significant figures; employees without a shift count too. "
        "0 means everyone holds the same number of shifts."
    )
    description_ko = (
        "근무가 직원들에게 얼마나 고르지 않게 나뉘었는지 나타냅니다. 직원별 근무 수가 평균에서 벗어난 정도의 "
        "제곱합에 제곱근을 씌운 값(유효숫자 6자리)이며, 근무가 없는 직원도 포함합니다. "
        "0이면 모두 같은 수의 근무를 맡습니다."
    )
