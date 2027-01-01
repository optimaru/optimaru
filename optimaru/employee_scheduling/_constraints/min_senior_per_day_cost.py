from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MinSeniorPerDayCost(_Scoped, EnterpriseConstraint):
    """Enterprise: days with too few senior staff at work. Default: hard, weight 1."""

    name = "min_senior_per_day_cost"
    label_en = "Senior staff on duty"
    label_ko = "숙련자 배치"
    description_en = (
        "On every day with at least one assigned shift, how many of the senior_worker_indices employees are "
        "missing to reach min_count at work that day. One unit of cost is one missing senior on one day; 0 "
        "means every working day has enough experienced staff."
    )
    description_ko = (
        "배정된 근무가 있는 날마다 senior_worker_indices에 지정한 숙련 직원이 min_count명보다 적으면 모자란 인원을 "
        "더합니다. 하루에 모자란 숙련자 한 명이 비용 1이며, 0이면 근무가 있는 모든 날에 숙련자가 충분합니다."
    )
    kinds = {"senior_worker_indices": "indices"}
    default_level = "hard"
    bounds = {"min_count": {"ge": 1}}
    senior_worker_indices: tuple[int, ...] = ()
    min_count: int = 1
