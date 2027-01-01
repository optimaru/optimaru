from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class BinPriceCost(EnterpriseConstraint):
    """Enterprise: what the bins in use cost, each at its own price. Default: soft, weight 1."""

    name = "bin_price_cost"
    label_en = "Bin prices"
    label_ko = "상자 가격"
    description_en = (
        "The price of every bin that holds an item: the bin's entry in prices, or price for a bin without "
        "one, the bin being its position among the bins (0 is the first). One unit of cost is one unit of "
        "price; 0 means only free bins are in use."
    )
    description_ko = (
        "물품이 담긴 상자마다 가격을 더합니다. 가격은 prices에 지정한 그 상자의 값이고, 지정하지 않은 상자는 "
        "price입니다. 상자는 목록에서의 위치(첫 상자가 0)로 지정합니다. 가격 1이 비용 1이며, 0이면 가격이 0인 상자만 "
        "사용합니다."
    )
    kinds = {"prices": "index_numbers", "price": "amount"}
    prices: tuple[tuple[int, float], ...] = ()  # (bin, price)
    price: float = 0.0  # for a bin without an entry
