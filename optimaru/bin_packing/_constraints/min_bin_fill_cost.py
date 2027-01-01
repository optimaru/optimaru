from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinBinFillCost(EnterpriseConstraint):
    """Enterprise: how far a used bin's load falls short of a minimum fill. Default: soft, weight 1."""

    name = "min_bin_fill_cost"
    label_en = "Minimum fill"
    label_ko = "최소 적재율"
    description_en = (
        "For every bin that holds an item, the weight its load falls short of min_ratio times the bin "
        "capacity, so that no bin ships mostly empty. An empty bin is never counted. One unit of cost is one "
        "unit of weight missing; 0 means every used bin is filled to min_ratio at least."
    )
    description_ko = (
        "물품이 담긴 상자마다 적재량이 min_ratio × 상자 용량에 모자란 무게입니다. 거의 빈 상자를 내보내지 "
        "않게 합니다. 빈 상자는 제외합니다. 모자란 무게 1이 비용 1이며, 0이면 사용한 상자가 모두 min_ratio "
        "이상 찹니다."
    )
    kinds = {"min_ratio": "ratio"}
    min_ratio: float = 0.5
