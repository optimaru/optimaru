from ..._constraint import Constraint


class TalkMutuallyExclusiveTalksTagsCost(Constraint):
    """Two overlapping talks with the same mutually exclusive tag. Valued by shared
    tags × overlap. Default: hard, weight 1."""

    name = "talk_mutually_exclusive_talks_tags_cost"
    label_en = "Mutually exclusive talks"
    label_ko = "동시 진행 금지 발표"
    description_en = (
        "For every pair of overlapping talks, the mutually-exclusive tags they share times the overlapping minutes. 0 "
        "means no two talks with such a common tag overlap."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 함께 가진 상호 배타 태그 수에 겹치는 시간(분)을 곱해 더합니다. 0이면 같은 상호 배타 "
        "태그를 가진 발표끼리 겹치지 않습니다."
    )
