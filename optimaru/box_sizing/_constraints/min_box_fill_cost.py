from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinBoxFillCost(EnterpriseConstraint):
    """Enterprise: shipments that fill too little of their box. Default: soft, weight 1."""

    name = "min_box_fill_cost"
    label_en = "Minimum box fill"
    label_ko = "상자 최소 채움률"
    description_en = (
        "For every parcel in a box, quantity x (min_ratio x box volume - parcel volume) when that is positive, "
        "so that nothing ships in a box that is mostly air. One unit of cost is one unit of volume missing in "
        "one shipment; 0 means every shipment fills min_ratio of its box at least."
    )
    description_ko = (
        "상자에 담긴 화물마다, 화물 부피가 상자 부피의 min_ratio배에 모자란 양에 수량을 곱한 값입니다. 상자 안이 "
        "대부분 비는 포장을 막습니다. 한 건의 배송에서 모자란 부피 1이 비용 1이며, 0이면 모든 배송이 상자의 "
        "min_ratio 이상을 채웁니다."
    )
    kinds = {"min_ratio": "fraction"}
    min_ratio: float = 0.5
