from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class WorkerLocationCountCost(_Scoped):
    """How far the number of shifts at `location` of an employee with `worker_skill` (empty = all) is outside
    [`min_count`, `max_count`] (max_count < 0 = no cap), over the whole schedule. Default: soft, weight 1.
    """

    name = "worker_location_count_cost"
    in_defaults = False
    label_en = "Worker location count"
    label_ko = "직원별 장소 근무 수"
    description_en = (
        "Per employee with worker_skill (empty: everyone), the number of shifts at location (empty: any) over the "
        "horizon should be min_count to max_count (-1: no cap); pinned shifts do not count. "
        "One unit of cost is one shift short or over; 0 means everyone is within bounds."
    )
    description_ko = (
        "worker_skill을 가진 직원(비우면 모두)마다 계획 기간 동안 location(비우면 모든 장소)에서 맡은 근무 수가 "
        "min_count에서 max_count(-1이면 상한 없음) 사이여야 합니다. 고정 근무는 제외합니다. "
        "모자라거나 넘는 근무 하나가 비용 1이며, 0이면 모두 범위 안에 있습니다."
    )
    bounds = {"min_count": {"ge": 0}, "max_count": {"ge": -1}}
    location: str = ""
    worker_skill: str = ""
    min_count: int = 0
    max_count: int = -1
