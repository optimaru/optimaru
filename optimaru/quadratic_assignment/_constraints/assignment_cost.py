from ..._constraint import Constraint


class AssignmentCost(Constraint):
    """Direct facility-to-location assignment cost. Default: soft, weight 1."""

    name = "assignment_cost"
    label_en = "Assignment cost"
    label_ko = "배치 비용"
    description_en = (
        "The direct cost of placing each facility at its location (assignment_costs), summed over the "
        "facilities; 0 without a cost matrix. One unit of cost is one unit of that cost; the matrix may hold "
        "negative entries, which lower the cost."
    )
    description_ko = (
        "각 시설을 현재 위치에 두는 직접 비용(assignment_costs)을 모든 시설에 대해 더한 값이며, 비용 행렬이 "
        "없으면 0입니다. 행렬 값 1이 비용 1이며, 음수 값은 그만큼 비용을 줄입니다."
    )
