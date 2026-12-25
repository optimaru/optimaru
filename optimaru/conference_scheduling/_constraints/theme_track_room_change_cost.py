from ..._constraint import Constraint


class ThemeTrackRoomChangeCost(Constraint):
    """Two talks of one theme track on the same day in different rooms. The audience
    following that track has to pack up and move. Default: soft, weight 10."""

    name = "theme_track_room_change_cost"
    label_en = "Theme track room change"
    label_ko = "테마 트랙 방 이동"
    description_en = (
        "For every same-day pair of talks in different rooms, the theme tracks they share times their combined "
        "duration in minutes. 0 means each theme track stays in one room per day."
    )
    description_ko = (
        "같은 날 서로 다른 방에 있는 발표 쌍마다 공통 테마 트랙 수에 두 발표 길이(분)의 합을 곱해 더합니다. 0이면 "
        "같은 테마 트랙의 발표가 하루 동안 모두 한 방에서 열립니다."
    )
