from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Vertices on the other side than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `MaxCutProblemModel` (or its dict),
    matched by vertex id; per side (0, 1), the vertices the reference put there that are now on the other
    side. Vertices the reference partition leaves out never count. The two sides are compared as they
    are: the same cut with its sides swapped moves every vertex."""

    description_en = (
        "Vertices on the other side of the partition than in the reference plan, counted at the side they left. "
        "Vertices the reference partition leaves out never count; the same cut with its two sides swapped moves "
        "every vertex. 0 means every vertex keeps its reference side."
    )
    description_ko = (
        "기준 계획과 반대쪽 파티션에 놓인 정점의 수입니다. 기준 계획의 파티션별로 집계합니다. 기준 계획의 분할에 "
        "없던 정점은 세지 않으며, 같은 컷이라도 두 쪽을 맞바꾸면 모든 정점이 옮겨진 것으로 셉니다. 0이면 모든 정점이 "
        "기준 계획의 쪽에 그대로 있습니다."
    )
