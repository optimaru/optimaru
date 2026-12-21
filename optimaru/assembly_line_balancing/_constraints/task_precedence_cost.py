from ..._constraint import Constraint


class TaskPrecedenceCost(Constraint):
    """Precedence arcs assigned in reverse station order. Default: hard, weight 1."""

    name = "task_precedence_cost"
    label_en = "Task precedence"
    label_ko = "작업 선후 관계"
    description_en = (
        "Precedence arcs whose earlier task sits on a later station than the task that must follow it. "
        "Each such arc costs 1; 0 means the line respects every precedence."
    )
    description_ko = (
        "먼저 해야 하는 작업이 뒤따르는 작업보다 뒤쪽 작업장에 놓인 선후 관계의 수입니다. "
        "해당 관계마다 비용 1을 더하며, 0이면 모든 선후 관계가 지켜집니다."
    )
