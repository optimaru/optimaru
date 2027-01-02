from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class ShiftCountGapCost(_EsConstraint):
    """The shifts of the busiest employee minus those of the least busy, beyond `tolerance`, as one total. Default:
    soft, weight 1.
    """

    name = "shift_count_gap_cost"
    in_defaults = False
    label_en = "Shift count gap"
    label_ko = "근무 수 격차"
    description_en = (
        "How far the busiest employee's shift count is above the least busy one's, beyond tolerance (default 0). "
        "One unit of cost is one shift of gap; 0 means the counts are within tolerance of each other."
    )
    description_ko = (
        "근무가 가장 많은 직원과 가장 적은 직원의 근무 수 차이가 tolerance(기본 0)를 넘는 만큼입니다. "
        "허용치를 넘는 근무 수 차이 1이 비용 1이며, 0이면 근무 수가 허용 범위 안에 있습니다."
    )
    bounds = {"tolerance": {"ge": 0}}
    tolerance: int = 0
