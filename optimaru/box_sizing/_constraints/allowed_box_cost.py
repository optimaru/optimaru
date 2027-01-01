from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class AllowedBoxCost(EnterpriseConstraint):
    """Enterprise: parcels shipped in a box they may not use. Default: hard, weight 1."""

    name = "allowed_box_cost"
    label_en = "Allowed boxes"
    label_ko = "허용 상자"
    description_en = (
        "Parcels that ship in a box that is not among their allowed boxes, such as goods that need a "
        "reinforced or an insulated box. allowed lists (parcel, box) pairs, both positions in the problem's "
        "lists; a parcel with no pair may use any box. One unit of cost is one shipment (the parcel's "
        "quantity) in such a box; 0 means every parcel ships in a box it may use."
    )
    description_ko = (
        "허용된 상자가 아닌 상자로 나가는 화물입니다. 보강 상자나 보냉 상자가 필요한 물품에 씁니다. allowed에 (화물, "
        "상자) 쌍을 문제 목록에서의 위치로 지정하며, 쌍이 없는 화물은 어느 상자든 쓸 수 있습니다. 그런 상자로 나가는 "
        "배송 한 건(화물의 수량)이 비용 1이며, 0이면 모든 화물이 허용된 상자로 나갑니다."
    )
    kinds = {"allowed": "index_pairs"}
    default_level = "hard"
    allowed: tuple[tuple[int, int], ...] = ()  # (parcel, box): positions in problem.parcels / problem.boxes
