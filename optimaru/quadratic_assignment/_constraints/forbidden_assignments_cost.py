from ..._constraint import Constraint


class ForbiddenAssignmentsCost(Constraint):
    """Facilities placed at a location they are forbidden at. Default: hard, weight 1."""

    name = "forbidden_assignments_cost"
    label_en = "Forbidden assignments"
    label_ko = "금지 배치"
    description_en = (
        "Facilities standing at a location a forbidden_assignments row forbids them; a pair listed twice counts "
        "once. One unit of cost is one forbidden placement; 0 means no forbidden pair is used."
    )
    description_ko = (
        "forbidden_assignments가 금지한 위치에 놓인 시설의 수이며, 같은 시설-위치 쌍이 두 번 나열되어도 한 번만 "
        "셉니다. 금지된 배치 하나가 비용 1이며, 0이면 금지된 배치가 하나도 없습니다."
    )
