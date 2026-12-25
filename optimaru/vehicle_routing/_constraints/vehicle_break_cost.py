from ..._constraint import Constraint


class VehicleBreakCost(Constraint):
    """Minutes (rounded up) by which a driver's break starts after its latest start. Default: hard, weight 1.

    The route takes each of ``Vehicle.breaks`` inside its window wherever it can; this
    counts the breaks it reaches too late. Evaluates only the vehicles that list breaks.
    Engine-only (no CP-SAT plugin)."""

    name = "vehicle_break_cost"
    label_en = "Driver breaks"
    label_ko = "운전자 휴게"
    description_en = (
        "The minutes, rounded up, by which each break of a vehicle's driver starts after its "
        "latest start. One unit of cost is one minute late; 0 means every break the routes take "
        "starts in its window."
    )
    description_ko = (
        "차량 운전자의 휴게가 가장 늦은 시작 시각보다 늦게 시작한 시간을 분 단위로 올림해 더합니다. 1분 늦을 때마다 "
        "비용 1이며, 0이면 경로에 넣은 모든 휴게가 정해진 시간대 안에 시작합니다."
    )
