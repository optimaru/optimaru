from ..._constraint import Constraint


class MachineCapacityCost(Constraint):
    """Overlapping processing time on unary tools. Default: hard, weight 1."""

    name = "machine_capacity_cost"
    label_en = "Unary equipment capacity"
    label_ko = "단일 처리 설비 용량"
    description_en = (
        "On every tool that processes one lot at a time, the time during which more than one lot runs, "
        "weighted by how many lots are too many. One unit is one lot-time unit of overload; 0 means no "
        "two lots overlap on a unary tool."
    )
    description_ko = (
        "한 번에 한 로트만 처리하는 설비마다 둘 이상의 로트가 겹쳐 처리되는 시간에 초과 로트 수를 곱해 더합니다. "
        "로트 하나가 시간 1단위만큼 초과하면 비용 1이며, 0이면 단일 처리 설비에서 겹치는 로트가 없습니다."
    )
