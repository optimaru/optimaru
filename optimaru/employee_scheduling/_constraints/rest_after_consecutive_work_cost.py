from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class RestAfterConsecutiveWorkCost(_Scoped):
    """After `work_days` or more worked days in a row, the days off missing to `rest_days` before the next work. A
    run at the end of the schedule costs nothing. Default: hard, weight 1.
    """

    name = "rest_after_consecutive_work_cost"
    in_defaults = False
    label_en = "Rest after a work stretch"
    label_ko = "연속 근무 후 휴식"
    description_en = (
        "After work_days (default 6) or more worked days in a row, the employee needs rest_days (default 3) days off "
        "before working again; a run at the end of the horizon is not counted. "
        "One unit of cost is one rest day missing; 0 means every long stretch is followed by enough rest."
    )
    description_ko = (
        "work_days(기본 6)일 이상 연속으로 일한 뒤에는 다시 일하기 전에 rest_days(기본 3)일을 쉬어야 합니다. "
        "계획 기간 끝에 걸친 묶음은 제외합니다. "
        "모자란 휴식일 하루가 비용 1이며, 0이면 긴 연속 근무 뒤에 늘 충분히 쉽니다."
    )
    bounds = {"work_days": {"ge": 1}, "rest_days": {"ge": 1}}
    work_days: int = 6
    rest_days: int = 3
