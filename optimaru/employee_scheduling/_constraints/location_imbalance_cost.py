from dataclasses import dataclass
from typing import Literal

from ._common import _EsConstraint


@dataclass(frozen=True)
class LocationImbalanceCost(_EsConstraint):
    """How unevenly a count is spread over the employees with `worker_skill` (empty = all): their shifts at
    `location` (empty = all work), or their days off among `off_target_days` when given. `metric` is "ssd"
    (square root of the summed squared deviations) or "gap" (max - min beyond `tolerance`). One total. Default:
    soft, weight 1.
    """

    name = "location_imbalance_cost"
    in_defaults = False
    label_en = "Location imbalance"
    label_ko = "장소 근무 불균형"
    description_en = (
        "How unevenly a count is spread over the employees with worker_skill (empty: everyone): shifts at location "
        "(empty: all work), or with off_target_days the days off among those days. metric 'ssd' is the square root "
        "of the summed squared deviations, 'gap' the max-min difference beyond tolerance. 0 means the counts are even."
    )
    description_ko = (
        "worker_skill을 가진 직원(비우면 모두) 사이에 근무가 얼마나 고르지 않게 나뉘었는지 나타냅니다. 비교하는 값은 "
        "location(비우면 모든 근무)의 근무 수이며, off_target_days를 지정하면 그 날들 가운데 쉰 날 수입니다. "
        "metric이 'ssd'이면 편차 제곱합의 제곱근, 'gap'이면 최댓값과 최솟값의 차이가 tolerance를 넘는 만큼입니다. "
        "0이면 고르게 나뉘었습니다."
    )
    bounds = {"tolerance": {"ge": 0}}
    location: str = ""
    worker_skill: str = ""
    metric: Literal["ssd", "gap"] = "ssd"
    tolerance: int = 0
    off_target_days: tuple[int, ...] = ()
