from ..._constraint import Constraint


class ThemeTrackConflictCost(Constraint):
    """Two overlapping talks of the same theme track. Valued by shared themes × overlap —
    attendees following that track must give one up. Default: soft, weight 10."""

    name = "theme_track_conflict_cost"
    label_en = "Theme track conflict"
    label_ko = "테마 트랙 충돌"
    description_en = (
        "For every pair of overlapping talks, the theme tracks they share times the overlapping minutes. 0 means no "
        "two talks of one theme track overlap."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 공통 테마 트랙 수에 겹치는 시간(분)을 곱해 더합니다. 0이면 같은 테마 트랙의 "
        "발표끼리 겹치지 않습니다."
    )
