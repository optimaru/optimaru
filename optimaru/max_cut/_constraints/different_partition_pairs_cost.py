from ..._constraint import Constraint


class DifferentPartitionPairsCost(Constraint):
    """Must-be-apart pairs on one side, per side. Default: hard, weight 1."""

    name = "different_partition_pairs_cost"
    label_en = "Different-side pairs"
    label_ko = "다른 쪽 쌍"
    description_en = (
        "Pairs in different_partition_pairs whose vertices end up on the same side, counted on that side. "
        "One unit of cost is one pair left together; 0 means every pair is split across the cut."
    )
    description_ko = (
        "different_partition_pairs의 두 정점이 같은 쪽에 놓인 쌍의 수입니다. 함께 놓인 쪽의 비용으로 한 번만 "
        "계산합니다. 함께 놓인 쌍 하나가 비용 1이며, 0이면 모든 쌍이 서로 다른 쪽으로 나뉘어 있습니다."
    )
