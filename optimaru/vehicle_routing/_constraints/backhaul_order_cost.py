from ..._constraint import Constraint


class BackhaulOrderCost(Constraint):
    """Backhauls served before a delivery of their trip on a rear-loaded vehicle. Default: hard, weight 1000.

    Only vehicles with `backhauls_last` are counted: there every `backhaul` visit of a trip
    comes after the visits that deliver a load from the depot. Engine-only (no CP-SAT plugin)."""

    name = "backhaul_order_cost"
    label_en = "Backhauls last"
    label_ko = "회수는 배송 뒤에"
    description_en = (
        "On a vehicle with `backhauls_last` (a rear-loaded truck), pairs of a `backhaul` visit and a visit "
        "that delivers a load from the depot, in one trip, with the backhaul served first: what it "
        "collected would block what is still to be unloaded. One unit of cost is one such pair; 0 means "
        "every such vehicle serves its deliveries before its backhauls in each trip. A reload stop starts "
        "a new trip; pickup-and-delivery visits and visits with nothing to unload are not counted."
    )
    description_ko = (
        "`backhauls_last`인 차량(뒷문으로만 싣고 내리는 차량)에서, 한 운행 안의 회수 방문지(`backhaul`)와 "
        "출발지에서 실은 짐을 내리는 배송 방문지 쌍 가운데 회수를 먼저 한 쌍을 셉니다. 먼저 실은 회수 짐이 "
        "아직 내릴 짐을 막기 때문입니다. 그런 쌍마다 비용 1을 더하며, 0이면 그런 차량이 운행마다 배송을 모두 "
        "마친 뒤에 회수합니다. 재적재 지점에서 새 운행이 시작되고, 픽업 배송 방문지와 내릴 짐이 없는 방문지는 "
        "세지 않습니다."
    )
