from ..._constraint import Constraint


class DistanceFromLastPickTaskToPathOriginCost(Constraint):
    """Distance from the last pick back to the starting point. Default: soft, weight 1.

    An empty trolley never leaves, so it costs nothing."""

    name = "distance_from_last_pick_task_to_path_origin_cost"
    label_en = "Distance back to the start"
    label_ko = "출발 위치로 돌아오는 거리"
    description_en = (
        "The distance from a trolley's last pick back to its start location, in meters. "
        "One unit of cost is one meter; 0 means every trolley ends its round where it "
        "started (an empty trolley never leaves)."
    )
    description_ko = (
        "트롤리의 마지막 피킹 지점에서 출발 위치로 돌아오는 거리(미터)를 더합니다. 1미터가 비용 1이며, "
        "0이면 모든 트롤리가 출발한 곳에서 피킹을 마칩니다(빈 트롤리는 출발하지 않습니다)."
    )
