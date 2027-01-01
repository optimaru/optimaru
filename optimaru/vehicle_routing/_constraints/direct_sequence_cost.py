from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class DirectSequenceCost(EnterpriseConstraint):
    """Enterprise: a visit that is not served right after another. Default: hard, weight 1."""

    name = "direct_sequence_cost"
    label_en = "Direct sequence"
    label_ko = "연속 방문"
    description_en = (
        "Listed pairs (first, second) whose second visit is not the very next stop after the first on the same "
        "route; with either_order on, the two only have to be next to each other. A pair is counted when its "
        "first visit is served, wherever the second is; a reload stop between them breaks the sequence. One "
        "unit of cost is one broken pair; 0 means every served pair is driven back to back."
    )
    description_ko = (
        "pairs에 지정한 쌍(먼저, 나중)에서 나중 방문이 같은 경로에서 먼저 방문 바로 다음 정차지가 아닌 경우의 "
        "수입니다. either_order를 켜면 순서와 상관없이 붙어 있기만 하면 됩니다. 먼저 방문이 배정되어 있으면 나중 "
        "방문이 어디에 있든 계산에 포함하며, 둘 사이의 재적재 지점도 연속을 끊습니다. 끊긴 쌍 하나가 비용 1이며, 0이면 "
        "배정된 쌍이 모두 연달아 방문됩니다."
    )
    kinds = {"pairs": "index_pairs", "either_order": "flag"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()
    either_order: bool = False
