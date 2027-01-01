from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherRoomChangeCost(EnterpriseConstraint):
    """Enterprise: a teacher changing rooms between back-to-back lessons. Default: soft, weight 1."""

    name = "teacher_room_change_cost"
    label_en = "Teacher room changes"
    label_ko = "교사 교실 이동"
    description_en = (
        "Times a teacher moves to another room between two lessons in consecutive periods of a day. One unit "
        "of cost is one move; 0 means no teacher changes rooms between back-to-back lessons."
    )
    description_ko = (
        "교사가 하루 중 연달은 두 교시의 수업 사이에 다른 교실로 옮기는 횟수입니다. 이동 한 번이 비용 1이며, 0이면 "
        "어느 교사도 연속 수업 사이에 교실을 바꾸지 않습니다."
    )
