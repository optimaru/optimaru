from ..._constraint import Constraint


class FixedPartitionCost(Constraint):
    """Fixed vertices on the other side, per side. Default: hard, weight 1."""

    name = "fixed_partition_cost"
    label_en = "Fixed partition"
    label_ko = "고정 파티션"
    description_en = (
        "Vertices pinned by fixed_partition that sit on the other side, counted on the side they sit on. "
        "One unit of cost is one misplaced fixed vertex; 0 means every fixed vertex is on its side. "
        "The search never moves a fixed vertex, so only a warm-start seed can make it positive."
    )
    description_ko = (
        "fixed_partition으로 고정했는데 반대쪽 파티션에 놓인 정점의 수입니다. 정점이 놓인 쪽의 비용으로 계산합니다. "
        "잘못 놓인 고정 정점 하나가 비용 1이며, 0이면 모든 고정 정점이 제자리에 있습니다. "
        "탐색은 고정 정점을 옮기지 않으므로 웜 스타트로 넣은 초기 분할만 이 값을 0보다 크게 만들 수 있습니다."
    )
