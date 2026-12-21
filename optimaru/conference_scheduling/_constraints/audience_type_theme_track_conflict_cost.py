from ..._constraint import Constraint


class AudienceTypeThemeTrackConflictCost(Constraint):
    """Two overlapping talks sharing **both** a theme track and an audience type. Default: soft, weight 1."""

    name = "audience_type_theme_track_conflict_cost"
    label_en = "Audience type and theme track conflict"
    label_ko = "청중 유형·테마 트랙 충돌"
    description_en = (
        "For every pair of overlapping talks, the shared theme tracks times the shared audience types times the "
        "overlapping minutes. 0 means no overlapping talks share both a theme track and an audience type."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 공통 테마 트랙 수 × 공통 청중 유형 수 × 겹치는 시간(분)을 더합니다. 0이면 테마 "
        "트랙과 청중 유형을 모두 공유하면서 겹치는 발표가 없습니다."
    )
