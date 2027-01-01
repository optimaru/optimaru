from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class BinExtraCapacityCost(EnterpriseConstraint):
    """Enterprise: a second measure of the items beyond what a bin holds. Default: hard, weight 1."""

    name = "bin_extra_capacity_cost"
    label_en = "Second capacity"
    label_ko = "추가 용량 한도"
    description_en = (
        "The sum of a second measure of a bin's items (volume, pieces, the weight of one ingredient) beyond "
        "the bin's limit: limit, or the bin's own entry in per_bin. amounts gives each item's amount; an item "
        "without an entry adds nothing, and a bin without a limit is never counted. Pick it once per extra "
        "measure. One unit of cost is one unit of that measure over; 0 means every bin is within its limit."
    )
    description_ko = (
        "상자에 담긴 물품들의 무게 외에 제한할 양(부피, 개수, 특정 성분의 무게 등)의 합이 상자의 한도(limit, 또는 "
        "per_bin에 지정한 그 상자의 값)를 넘긴 양입니다. amounts에 물품별 양을 지정하며, 지정하지 않은 물품은 0으로 "
        "계산하고 한도가 없는 상자는 제외합니다. 제한할 양이 여러 가지면 양마다 이 제약을 하나씩 추가합니다. 초과한 양 "
        "1단위가 비용 1이며, 0이면 모든 상자가 한도 안에 있습니다."
    )
    kinds = {"amounts": "index_numbers", "limit": "amount", "per_bin": "index_numbers"}
    default_level = "hard"
    amounts: tuple[tuple[int, float], ...] = ()  # (item, amount)
    limit: float | None = None  # None = only the bins in per_bin have a limit
    per_bin: tuple[tuple[int, float], ...] = ()  # (bin, limit)
