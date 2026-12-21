from ..._constraint import Constraint


class StopZoneCost(Constraint):
    """Items outside their stop's zone. Default: hard, weight 1.

    With the problem's `stop_zones`, every container's length is cut into one zone per listed
    stop, door side first: the first ends at the door, each next one where the one before it
    starts, and the last reaches back to the closed end. An item whose `unload_order` has a
    zone counts 1 when it reaches outside that zone along the length. No zones, no cost."""

    name = "stop_zone_cost"
    label_en = "Stop zones"
    label_ko = "정차지 구획"
    description_en = (
        "With stop_zones, each container's length is cut into one zone per listed stop, from "
        "the door inwards (the last zone reaches the closed end). The items of a stop with a "
        "zone that reach outside it along the length are counted. One unit of cost is one such "
        "item; 0 means every item stands in its stop's zone (or there are no zones)."
    )
    description_ko = (
        "stop_zones가 있으면 각 컨테이너의 길이를 문 쪽부터 정차지마다 한 구간씩 나눕니다(마지막 "
        "구간은 안쪽 끝까지입니다). 구간이 있는 정차지의 물품 중 길이 방향으로 그 구간을 벗어난 "
        "물품을 셉니다. 해당 물품마다 비용 1을 더하며, 0이면 모든 물품이 자기 정차지 구간 안에 "
        "있습니다(또는 구간이 없습니다)."
    )
