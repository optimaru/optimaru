from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ItemGroupSplitCost(EnterpriseConstraint):
    """Enterprise: item groups spread over several bins. Default: soft, weight 1."""

    name = "item_group_split_cost"
    label_en = "Keep groups together"
    label_ko = "묶음 유지"
    description_en = (
        "For every group in groups (items sharing a label, such as one customer's order), the number of bins "
        "beyond one that hold its items. One unit of cost is one extra bin; 0 means every group is in one bin."
    )
    description_ko = (
        "groups에서 같은 이름을 가진 물품 묶음(예: 한 고객의 주문)마다 그 물품이 담긴 상자가 하나를 넘는 수입니다. "
        "추가 상자 하나가 비용 1이며, 0이면 모든 묶음이 한 상자에 담깁니다."
    )
    kinds = {"groups": "index_labels"}
    groups: tuple[tuple[int, str], ...] = ()  # (item, group): positions in problem.items
