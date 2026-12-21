from ..._constraint import Constraint


class VoidVolumeCost(Constraint):
    """The air shipped: box volume not filled by the parcel. Default: soft, weight 1."""

    name = "void_volume_cost"
    label_en = "Void volume"
    label_ko = "빈 공간 부피"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x (box volume - parcel volume): "
        "the air shipped. 0 means every parcel fills its box."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x (상자 부피 - 화물 부피)를 모두 더합니다. "
        "배송되는 빈 공간이며, 0이면 모든 화물이 상자를 가득 채웁니다."
    )
