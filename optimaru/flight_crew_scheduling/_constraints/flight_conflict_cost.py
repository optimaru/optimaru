from ..._constraint import Constraint


class FlightConflictCost(Constraint):
    """Pairs of the same crew member's assignments that overlap in time. Default: hard, weight 10.

    The plain sum over pairs **within** one itinerary, so the exact delta an assignment
    brings in or out is its overlap count with the other members."""

    name = "flight_conflict_cost"
    label_en = "Flight conflict"
    label_ko = "항공편 시간 겹침"
    description_en = (
        "Pairs of one crew member's flights whose times overlap (a flight landing exactly when the next "
        "departs does not overlap). One unit of cost is one overlapping pair; 0 means nobody is booked "
        "on two flights at once."
    )
    description_ko = (
        "한 승무원이 맡은 항공편 가운데 비행 시간이 겹치는 쌍을 셉니다(앞 항공편이 도착하는 순간 다음 "
        "항공편이 출발하면 겹치지 않습니다). 겹치는 쌍 하나가 비용 1이며, 0이면 아무도 두 항공편에 "
        "동시에 배정되지 않습니다."
    )
