from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class LocationRunLengthCost(_Scoped):
    """Days by which a run of consecutive days at `location` (empty = any work) is shorter than `min_run` or longer
    than `max_run` (< 0 = no cap). Default: soft, weight 1.
    """

    name = "location_run_length_cost"
    in_defaults = False
    label_en = "Location run length"
    label_ko = "장소 연속 근무 일수"
    description_en = (
        "Each run of consecutive days an employee works at location (empty: any work) should last min_run to "
        "max_run days (-1: no cap); the cost is the shortfall or excess per run. "
        "One unit of cost is one day; 0 means every run is within bounds."
    )
    description_ko = (
        "직원이 location(비우면 모든 근무)에서 연속으로 일한 묶음은 min_run일에서 max_run일(-1이면 상한 없음) "
        "사이여야 하며, 묶음마다 모자라거나 넘는 일수를 더합니다. "
        "하루가 비용 1이며, 0이면 모든 묶음이 범위 안에 있습니다."
    )
    bounds = {"min_run": {"ge": 0}, "max_run": {"ge": -1}}
    location: str = ""
    min_run: int = 0
    max_run: int = -1
    # A run that reaches the last day may continue after the schedule, so it is not charged for being short.
    # False charges it.
    waive_min_at_end: bool = True
