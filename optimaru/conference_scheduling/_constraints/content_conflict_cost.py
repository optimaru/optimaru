from ..._constraint import Constraint


class ContentConflictCost(Constraint):
    """Two overlapping talks of the same content. The most expensive soft constraint — the same
    audience wants both. Default: soft, weight 100."""

    name = "content_conflict_cost"
    label_en = "Content conflict"
    label_ko = "내용 충돌"
    description_en = (
        "For every pair of overlapping talks, the content tags they share times the overlapping minutes. 0 means no "
        "two talks on the same content overlap."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 공통 내용 태그 수에 겹치는 시간(분)을 곱해 더합니다. 0이면 같은 내용의 발표끼리 "
        "겹치지 않습니다."
    )
