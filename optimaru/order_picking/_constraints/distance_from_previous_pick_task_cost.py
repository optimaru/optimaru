from ..._constraint import Constraint


class DistanceFromPreviousPickTaskCost(Constraint):
    """Travel distance from each pick to the next. Default: soft, weight 1.

    For the first pick, the trolley's parking spot stands in as the "previous location"."""

    name = "distance_from_previous_pick_task_cost"
    label_en = "Distance between picks"
    label_ko = "피킹 지점 간 이동 거리"
    description_en = (
        "The distance a trolley travels from its start location to its first pick and from "
        "each pick to the next, in meters (the way back is a separate constraint). One unit "
        "of cost is one meter; 0 means no trolley has to travel to its picks."
    )
    description_ko = (
        "트롤리가 출발 위치에서 첫 피킹 지점까지, 그리고 피킹 지점에서 다음 피킹 지점까지 이동하는 "
        "거리(미터)를 더합니다(돌아오는 길은 별도 제약입니다). 1미터가 비용 1이며, 0이면 어떤 "
        "트롤리도 피킹하러 이동할 필요가 없습니다."
    )
