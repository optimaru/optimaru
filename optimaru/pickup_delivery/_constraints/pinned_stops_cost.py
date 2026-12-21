from ..._constraint import Constraint


class PinnedStopsCost(Constraint):
    """Routes that do not start with their vehicle's pinned stops. Default: hard, weight 1e12.

    Each misplaced stop counts once. Silent for a vehicle that pins nothing. The weight is far above
    what the other hard constraints total on real input, so no trade between them moves a pinned stop."""

    name = "pinned_stops_cost"
    label_en = "Pinned stops"
    label_ko = "고정 정차지"
    description_en = (
        "Positions at the start of a route that do not hold the vehicle's pinned stops, in order. One "
        "unit of cost is one misplaced pinned stop; 0 means every route starts with its pinned stops. "
        "The weight 1e12 keeps any trade between other hard constraints from moving a pinned stop."
    )
    description_ko = (
        "경로 앞부분에서 차량의 고정 정차지가 정해진 순서대로 놓이지 않은 자리를 셉니다. 어긋난 고정 "
        "정차지 하나가 비용 1이며, 0이면 모든 경로가 고정 정차지로 시작합니다. 가중치가 1e12로 매우 커서, "
        "다른 하드 규칙의 위반을 줄이려고 고정 정차지를 옮기는 일이 생기지 않습니다."
    )
