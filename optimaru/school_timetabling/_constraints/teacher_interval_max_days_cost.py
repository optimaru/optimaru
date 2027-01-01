from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherIntervalMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a teacher teaches inside a period range, beyond `max_days`. Default: hard, weight 1."""

    name = "teacher_interval_max_days_cost"
    label_en = "Teacher days in a period range"
    label_ko = "교사 특정 교시대 일수"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher), the days with a lesson in the periods "
        "first_period to last_period (None = the end of the day) beyond max_days, such as at most two afternoons a week. "
        "One unit of cost is one day too many; 0 means every listed teacher teaches in that range on at most max_days "
        "days."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사)마다, first_period 교시부터 last_period 교시(None이면 하루 "
        "끝)까지에 수업이 있는 날이 max_days를 넘는 일수입니다. '오후 수업은 주 2일까지' 같은 조건입니다. 넘은 "
        "하루가 비용 1이며, 0이면 지정한 교사가 그 교시대에 max_days일 이하로 가르칩니다."
    )
    kinds = {"teachers": "labels", "first_period": "count", "last_period": "count", "max_days": "whole"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    teachers: tuple[str, ...] = ()
    first_period: int = 5
    last_period: int | None = None
    max_days: int = 2
