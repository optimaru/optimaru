from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class LocationRunGapCost(_Scoped):
    """Consecutive runs of `location` at least `min_gap` days apart; the shortfall per
    too-close pair. Default: soft, weight 1."""

    name = "location_run_gap_cost"
    label_en = "Location run gap"
    label_ko = "장소 근무 간격"
    description_en = (
        "Two consecutive runs of days at location (empty: any work) should be at least min_gap days apart; "
        "the cost is the missing days per pair of runs. "
        "One unit of cost is one day too close; 0 means the stints are far enough apart."
    )
    description_ko = (
        "location(비우면 모든 근무)에서 연속으로 일한 묶음 둘 사이는 min_gap일 이상 떨어져야 하며, 묶음 쌍마다 "
        "모자란 일수를 비용으로 셉니다. "
        "모자란 하루가 비용 1이며, 0이면 근무 묶음 사이 간격이 충분합니다."
    )
    bounds = {"min_gap": {"ge": 0}}
    location: str = ""
    min_gap: int = 0
