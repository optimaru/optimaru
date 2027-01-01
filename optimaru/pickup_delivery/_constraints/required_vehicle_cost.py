from ..._constraint import Constraint


class RequiredVehicleCost(Constraint):
    """Requests off the vehicle they must ride on. Default: hard, weight 1000.

    Unassigned counts once, another vehicle twice, so a request with no place on its vehicle stays unassigned.
    Its place on the route is free.
    """

    name = "required_vehicle_cost"
    label_en = "Required vehicle"
    label_ko = "지정 차량"
    description_en = (
        "Requests that are not on their `required_vehicle`: 1 while unassigned, 2 on another vehicle, "
        "so a request with no room on its vehicle waits rather than rides the wrong one. 0 means every "
        "bound request rides its vehicle."
    )
    description_ko = (
        "지정 차량(`required_vehicle`)에 배정되지 않은 요청마다 비용을 더합니다. 미배정이면 1, 다른 차량에 배정되면 "
        "2이므로, 지정 차량에 자리가 없는 요청은 다른 차량에 배정되지 않고 미배정으로 남습니다. 0이면 "
        "차량이 지정된 요청이 모두 그 차량에 배정됩니다."
    )
