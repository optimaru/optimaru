from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class StandbyTeacherCost(EnterpriseConstraint):
    """Enterprise: periods with too few teachers free to cover a lesson (global). Default: soft, weight 1."""

    name = "standby_teacher_cost"
    label_en = "Teachers free for cover"
    label_ko = "보강 대기 교사"
    description_en = (
        "For every period of the week, how many of the listed teachers (teacher ids; empty = every teacher) without a "
        "lesson then fall short of min_free, so that someone can stand in for an absent colleague. One unit of cost is "
        "one missing free teacher in one period; 0 means min_free listed teachers are free in every period."
    )
    description_ko = (
        "한 주의 교시마다, teachers에 지정한 교사(교사 id, 비우면 모든 교사) 가운데 그 교시에 수업이 없는 교사가 "
        "min_free명보다 적으면 모자란 인원을 더합니다. 결근한 교사를 대신할 사람을 남겨 둡니다. 한 교시에 모자란 교사 "
        "한 명이 비용 1이며, 0이면 모든 교시에 지정한 교사 min_free명이 비어 있습니다."
    )
    kinds = {"teachers": "labels", "min_free": "count"}
    teachers: tuple[str, ...] = ()
    min_free: int = 1
