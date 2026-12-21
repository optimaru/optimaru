from ..._constraint import Constraint


class PopularTalksRoomSizeCost(Constraint):
    """A less popular talk getting a bigger room than a more popular one. Valued by the sum
    of both durations. Default: soft, weight 10."""

    name = "popular_talks_room_size_cost"
    label_en = "Popular talks in small rooms"
    label_ko = "작은 방에 배정된 인기 발표"
    description_en = (
        "For every pair of talks where the talk with fewer favorites has the larger room, their combined duration in "
        "minutes. 0 means room sizes follow popularity."
    )
    description_ko = (
        "즐겨찾기가 더 적은 발표가 더 큰 방을 쓰는 발표 쌍마다 두 발표 길이(분)의 합을 더합니다. 0이면 방 크기가 인기 "
        "순서를 따릅니다."
    )
