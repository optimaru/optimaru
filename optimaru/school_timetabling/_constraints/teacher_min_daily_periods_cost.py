from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherMinDailyPeriodsCost(EnterpriseConstraint):
    """Enterprise: teaching days with fewer than `min_periods` periods. Default: soft, weight 1."""

    name = "teacher_min_daily_periods_cost"
    label_en = "Teacher minimum periods per day"
    label_ko = "교사 일일 최소 교시"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, the periods short "
        "of min_periods, so that nobody comes in for a single lesson. One unit of cost is one missing period; 0 means "
        "every listed teacher teaches at least min_periods periods on each of their days."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사)마다, 수업이 있는 날의 수업 교시 수가 min_periods에 "
        "모자라는 교시 수를 더합니다. 한 시간만 가르치러 출근하는 날을 줄입니다. 모자란 한 교시가 비용 1이며, 0이면 "
        "지정한 교사가 출근하는 날마다 min_periods 교시 이상 가르칩니다."
    )
    kinds = {"teachers": "labels", "min_periods": "count"}
    teachers: tuple[str, ...] = ()
    min_periods: int = 2
