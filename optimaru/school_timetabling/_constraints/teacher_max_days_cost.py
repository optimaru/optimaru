from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a teacher teaches beyond `value`. Default: hard, weight 1."""

    name = "teacher_max_days_cost"
    label_en = "Teacher working days"
    label_ko = "교사 출근 일수"
    description_en = (
        "Days with at least one lesson beyond value for each listed teacher (teacher ids; empty = every "
        "teacher), for part-time staff. One unit of cost is one day too many; 0 means every listed teacher "
        "comes in on at most value days."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사)마다 수업이 있는 날이 value를 넘는 일수입니다. 시간제 "
        "교사에 씁니다. 초과한 하루가 비용 1이며, 0이면 지정한 교사가 모두 value일 이하로 출근합니다."
    )
    kinds = {"teachers": "labels", "value": "count"}
    default_level = "hard"
    teachers: tuple[str, ...] = ()
    value: int = 3
