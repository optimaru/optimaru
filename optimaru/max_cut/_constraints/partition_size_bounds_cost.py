from ..._constraint import Constraint


class PartitionSizeBoundsCost(Constraint):
    """Vertices a side has below the minimum or above the maximum size. Default: hard, weight 1."""

    name = "partition_size_bounds_cost"
    label_en = "Partition size bounds"
    label_ko = "파티션 크기 범위"
    description_en = (
        "For each side, how many vertices it has fewer than min_partition_size or more than max_partition_size. "
        "One unit of cost is one vertex outside the bounds; 0 means both sides are within them."
    )
    description_ko = (
        "각 쪽의 정점 수가 min_partition_size보다 모자라거나 max_partition_size를 넘는 만큼입니다. "
        "범위를 벗어난 정점 하나가 비용 1이며, 0이면 두 쪽 모두 범위 안에 있습니다."
    )
