from ..._constraint import Constraint


class SectorConflictCost(Constraint):
    """Two overlapping talks targeting the same sector. Valued by shared sectors × overlap.
    Default: soft, weight 10."""

    name = "sector_conflict_cost"
    label_en = "Sector conflict"
    label_ko = "산업 분야 충돌"
    description_en = (
        "For every pair of overlapping talks, the sectors they share times the overlapping minutes. 0 means no two "
        "talks for the same sector overlap."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 공통 산업 분야 수에 겹치는 시간(분)을 곱해 더합니다. 0이면 같은 분야를 겨냥한 "
        "발표끼리 겹치지 않습니다."
    )
