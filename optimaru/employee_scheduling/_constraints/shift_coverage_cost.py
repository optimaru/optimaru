from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class ShiftCoverageCost(_EsConstraint):
    """Per day and location, how far the number of assigned employees with `worker_skill` (empty = anyone) is
    outside [`min_count`, `max_count`] (max_count < 0 = no cap), as one total. Default: soft, weight 1.

    ``shift_indices`` limit the shifts that form the groups, ``worker_indices`` the employees that count. Here
    None and an empty tuple both mean all.
    """

    name = "shift_coverage_cost"
    in_defaults = False
    label_en = "Shift coverage"
    label_ko = "근무 인원 충족"
    description_en = (
        "Per day and location, the assigned shifts held by employees with worker_skill (empty: anyone) below "
        "min_count or above max_count (-1: no cap). "
        "One unit of cost is one person missing or too many; 0 means every day and location is staffed within range."
    )
    description_ko = (
        "날짜와 장소별로 worker_skill을 가진 직원(비우면 누구나)이 맡은 배정 근무 수가 min_count보다 적거나 "
        "max_count(-1이면 상한 없음)보다 많은 만큼을 더합니다. "
        "모자라거나 남는 한 명이 비용 1이며, 0이면 모든 날짜와 장소의 인원이 범위 안에 있습니다."
    )
    bounds = {"min_count": {"ge": 0}, "max_count": {"ge": -1}}
    worker_skill: str = ""
    min_count: int = 0
    max_count: int = -1
    worker_indices: tuple[int, ...] | None = None
    shift_indices: tuple[int, ...] | None = None
