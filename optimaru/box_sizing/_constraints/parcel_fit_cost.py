from ..._constraint import Constraint


class ParcelFitCost(Constraint):
    """The length by which a parcel exceeds its box, in its best rotation. Default: hard, weight 1."""

    name = "parcel_fit_cost"
    label_en = "Parcel fits its box"
    label_ko = "상자에 들어가는 크기"
    description_en = (
        "For each box, over the parcels that ship in it, the length by which the parcel exceeds the box, "
        "summed over the three sides sorted by length (so any rotation counts). "
        "0 means every parcel fits its box."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물이 상자보다 긴 만큼을, 세 변을 길이순으로 비교해 모두 더합니다(어느 방향으로 "
        "돌려도 됩니다). 0이면 모든 화물이 상자에 들어갑니다."
    )
