from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class RestAfterLocationRunCost(_Scoped):
    """Worked days among the `rest_days` days after a run of days at `location`, which must be free. Default: hard,
    weight 1.
    """

    name = "rest_after_location_run_cost"
    in_defaults = False
    label_en = "Rest after location run"
    label_ko = "장소 근무 후 휴식"
    description_en = (
        "After each run of days at location (empty: any work) the next rest_days (default 1) days must be fully off; "
        "the cost is the worked days inside those windows. "
        "One unit of cost is one day worked that should be off; 0 means every stint is followed by its rest."
    )
    description_ko = (
        "location(비우면 모든 근무)에서 연속으로 일한 뒤 이어지는 rest_days(기본 1)일은 완전히 쉬어야 하며, "
        "그 기간에 일한 날의 수를 더합니다. "
        "쉬어야 할 날에 일한 하루가 비용 1이며, 0이면 모든 근무 묶음 뒤에 휴식이 지켜집니다."
    )
    bounds = {"rest_days": {"ge": 1}}
    location: str = ""
    rest_days: int = 1
