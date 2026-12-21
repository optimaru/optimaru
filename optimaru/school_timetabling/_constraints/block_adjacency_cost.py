from ..._constraint import Constraint


class BlockAdjacencyCost(Constraint):
    """How far a block (block_periods consecutive periods) is broken. Default: hard, weight 1."""

    name = "block_adjacency_cost"
    label_en = "Consecutive blocks"
    label_ko = "연강 배치"
    description_en = (
        "For each block of consecutive periods, the missing adjacencies on one day plus one per member left "
        "out while the rest is placed. 0 means every block sits on one day in consecutive periods."
    )
    description_ko = (
        "연강 묶음마다 같은 날 바로 이어지지 못한 곳의 수에, 일부만 배정됐을 때 빠진 수업 수를 더합니다. "
        "0이면 모든 연강이 하루 안에 연달아 놓인 것입니다."
    )
