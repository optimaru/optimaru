from ..._constraint import Constraint


class RequiredSkillCost(Constraint):
    """Crew assignments lacking the skill the seat requires. Default: hard, weight 100.

    The heaviest hard constraint — a crew member who cannot take the seat is
    worse than any scheduling inconvenience."""

    name = "required_skill_cost"
    label_en = "Required skill"
    label_ko = "필수 자격"
    description_en = (
        "Assignments whose crew member does not hold the skill the seat requires, such as an attendant "
        "on a pilot seat. One unit of cost is one such assignment; 0 means every seat is flown by a "
        "qualified crew member."
    )
    description_ko = (
        "좌석에 필요한 자격이 없는 승무원이 배정된 경우를 셉니다(예: 조종사 좌석에 객실 승무원). "
        "해당 배정마다 비용 1을 더하며, 0이면 모든 좌석을 자격을 갖춘 승무원이 맡습니다."
    )
