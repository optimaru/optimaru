from dataclasses import dataclass

from .._core import MAX_DAY
from ._common import _Scoped


@dataclass(frozen=True)
class WorkerDayCountInRangeCost(_Scoped):
    """How far the number of worked days (at `location`; empty = any) from day `lo` to day `hi` is outside
    [`min_count`, `max_count`] (max_count < 0 = no cap). Usually for one worker, with ``worker_indices``. At
    least K days off in a range is `max_count` = its length - K. Default: soft, weight 1.
    """

    name = "worker_day_count_in_range_cost"
    in_defaults = False
    label_en = "Worked days in a range"
    label_ko = "기간 내 근무일 수"
    description_en = (
        "Per employee, the distinct days worked (at location; empty: any) between days lo and hi should be min_count "
        "to max_count (-1: no cap); usually scoped to one employee and window. "
        "One unit of cost is one day short or over; 0 means within bounds."
    )
    description_ko = (
        "직원마다 lo일부터 hi일까지 location(비우면 모든 장소)에서 일한 날 수가 min_count에서 "
        "max_count(-1이면 상한 없음) 사이여야 하며, 하루에 근무가 여럿이어도 하루로 계산합니다. "
        "보통 직원 한 명과 기간 하나로 범위를 정해 씁니다. "
        "모자라거나 넘는 하루가 비용 1이며, 0이면 범위 안에 있습니다."
    )
    bounds = {
        "lo": {"ge": 0, "le": MAX_DAY},
        "hi": {"ge": -1, "le": MAX_DAY},
        "min_count": {"ge": 0},
        "max_count": {"ge": -1},
    }
    location: str = ""  # empty = any work; else count only that location's days
    lo: int = 0
    hi: int = -1
    min_count: int = 0
    max_count: int = -1
