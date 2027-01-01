from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class UnintendedDoubleCost(EnterpriseConstraint):
    """Enterprise: two lessons of a course back to back that are not a block. Default: soft, weight 1."""

    name = "unintended_double_cost"
    label_en = "Unplanned double periods"
    label_ko = "의도하지 않은 연강"
    description_en = (
        "For every course, the pairs of its lessons in consecutive periods of a day that are not part of a block. One "
        "unit of cost is one such pair; 0 means a course meets twice in a row only where a block asks for it."
    )
    description_ko = (
        "수업마다, 블록이 아닌데 하루의 연달은 두 교시에 놓인 수업 쌍의 수입니다. 그런 쌍 하나가 비용 1이며, 0이면 "
        "블록으로 정한 경우에만 같은 수업이 연달아 옵니다."
    )
