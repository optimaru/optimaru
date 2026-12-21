from ..._constraint import Constraint


class DifferentDayTalksCost(Constraint):
    """Two talks sharing content or a theme track placed on **different** days.
    Attendees have to come twice. Default: soft, weight 10."""

    name = "different_day_talks_cost"
    label_en = "Related talks on different days"
    label_ko = "다른 날에 열리는 관련 발표"
    description_en = (
        "For every pair of talks on different days, the shared content tags plus the shared theme tracks, times their "
        "combined duration in minutes. 0 means related talks are on the same day."
    )
    description_ko = (
        "서로 다른 날에 열리는 발표 쌍마다 (공통 내용 태그 수 + 공통 테마 트랙 수)에 두 발표 길이(분)의 합을 곱해 "
        "더합니다. 0이면 관련 발표가 모두 같은 날에 열립니다."
    )
