from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class ShiftOverlapCost(_Scoped):
    """Overlap minutes between two shifts of the same employee. Default: hard, weight 1."""

    name = "shift_overlap_cost"
    label_en = "Shift overlap"
    label_ko = "근무 시간 겹침"
    description_en = (
        "Minutes by which two shifts of the same employee overlap, summed over all pairs. "
        "One unit of cost is one overlapping minute; 0 means no employee holds overlapping shifts."
    )
    description_ko = (
        "같은 직원의 두 근무가 겹치는 시간을 모든 쌍에 대해 분 단위로 더합니다. "
        "겹치는 1분이 비용 1이며, 0이면 겹치는 근무를 맡은 직원이 없습니다."
    )
