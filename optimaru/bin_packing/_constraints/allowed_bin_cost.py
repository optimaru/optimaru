from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class AllowedBinCost(EnterpriseConstraint):
    """Enterprise: items in a bin outside their allowed bins. Default: hard, weight 1."""

    name = "allowed_bin_cost"
    label_en = "Allowed bins"
    label_ko = "허용 상자"
    description_en = (
        "Items placed in a bin that is not among their allowed bins. allowed lists (item, bin) pairs, the bin "
        "being its position among the bins (0 is the first); an item with no pair may go in any bin. One unit "
        "of cost is one such item; 0 means every item is in a bin it may use."
    )
    description_ko = (
        "허용되지 않은 상자에 담긴 물품의 수입니다. allowed에 (물품, 상자) 쌍을 지정하며, 상자는 목록에서의 "
        "위치(첫 상자가 0)로 지정합니다. 쌍이 없는 물품은 어느 상자에나 담을 수 있습니다. 그런 물품 하나가 비용 "
        "1이며, 0이면 모든 물품이 허용된 상자에 있습니다."
    )
    kinds = {"allowed": "index_pairs"}
    default_level = "hard"
    allowed: tuple[tuple[int, int], ...] = ()  # (item, bin)
