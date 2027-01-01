from ..._constraint import Constraint


class SamePartitionPairsCost(Constraint):
    """Must-be-together pairs that are split, per side of the first vertex. Default: hard, weight 1."""

    name = "same_partition_pairs_cost"
    label_en = "Same-side pairs"
    label_ko = "같은 쪽 쌍"
    description_en = (
        "Pairs in same_partition_pairs whose vertices end up on different sides; each split pair is counted "
        "once, on the side of its first vertex. One unit of cost is one split pair; 0 means every pair is together."
    )
    description_ko = (
        "same_partition_pairs의 두 정점이 서로 다른 쪽에 놓인 쌍의 수입니다. 갈라진 쌍은 첫 번째 정점이 놓인 쪽의 "
        "비용으로 한 번만 계산합니다. 갈라진 쌍 하나가 비용 1이며, 0이면 모든 쌍의 두 정점이 같은 쪽에 있습니다."
    )
