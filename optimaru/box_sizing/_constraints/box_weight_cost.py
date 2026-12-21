from ..._constraint import Constraint


class BoxWeightCost(Constraint):
    """A parcel may not weigh more than its box carries. Default: hard, weight 1."""

    name = "box_weight_cost"
    label_en = "Box weight limit"
    label_ko = "상자 허용 무게"
    description_en = (
        "For each box, over the parcels that ship in it, the parcel's weight above the box's max_weight. "
        "0 means no parcel is too heavy for its box; a box without a max_weight never costs."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 무게가 상자의 허용 무게(max_weight)를 넘는 만큼을 모두 더합니다. "
        "0이면 허용 무게를 넘는 화물이 없으며, 허용 무게가 없는 상자는 비용이 없습니다."
    )
