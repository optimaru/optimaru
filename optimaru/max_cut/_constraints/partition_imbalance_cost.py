from ..._constraint import Constraint


class PartitionImbalanceCost(Constraint):
    """Size difference between the two sides, an opt-in objective. Default: soft, weight 0."""

    name = "partition_imbalance_cost"
    label_en = "Partition imbalance"
    label_ko = "파티션 불균형"
    description_en = (
        "The absolute difference between the numbers of vertices on the two sides. One unit of cost is one vertex "
        "of difference; 0 means the sides are equal. Its default weight is 0, so it only counts once you give it "
        "a weight."
    )
    description_ko = (
        "두 쪽에 놓인 정점 수의 차이(절댓값)입니다. 정점 하나만큼의 차이가 비용 1이며, 0이면 두 쪽의 크기가 같습니다. "
        "기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
