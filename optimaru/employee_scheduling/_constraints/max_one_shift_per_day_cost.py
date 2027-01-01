from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MaxOneShiftPerDayCost(_Scoped):
    """1 per pair of shifts of one employee that start on the same day. Default: hard, weight 1."""

    name = "max_one_shift_per_day_cost"
    label_en = "One shift per day"
    label_ko = "하루 한 근무"
    description_en = (
        "Pairs of shifts of the same employee that start on the same day (three shifts on one day are three pairs). "
        "One unit of cost is one pair; 0 means everyone works at most one shift a day."
    )
    description_ko = (
        "한 직원의 근무 가운데 같은 날 시작하는 근무 쌍의 수입니다(하루에 근무가 셋이면 세 쌍). "
        "한 쌍이 비용 1이며, 0이면 모두 하루에 한 근무 이하로 일합니다."
    )
