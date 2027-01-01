from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherGapLengthCost(EnterpriseConstraint):
    """Enterprise: idle stretches between a teacher's lessons longer than `max_length`. Default: soft, weight 1."""

    name = "teacher_gap_length_cost"
    label_en = "Teacher long idle stretch"
    label_ko = "교사 연속 공강 길이"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each stretch of idle periods between "
        "two lessons of a day, the periods beyond max_length. One unit of cost is one period; 0 means no listed teacher "
        "waits more than max_length periods in a row between lessons."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사)마다, 하루의 두 수업 사이에 이어진 공강이 max_length를 "
        "넘는 교시 수를 더합니다. 한 교시가 비용 1이며, 0이면 지정한 교사가 수업 사이에 max_length 교시 넘게 연달아 "
        "기다리지 않습니다."
    )
    kinds = {"teachers": "labels", "max_length": "whole"}
    teachers: tuple[str, ...] = ()
    max_length: int = 1
