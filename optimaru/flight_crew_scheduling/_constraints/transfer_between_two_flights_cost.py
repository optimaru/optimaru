from ..._constraint import Constraint


class TransferBetweenTwoFlightsCost(Constraint):
    """Arrival airport differing from the next departure airport. Default: hard, weight 1.

    Someone has to move the crew in between by plane or car. "Next" is by departure
    time — assignments with the same departure time do not start a pair, and
    all ties at the later end count."""

    name = "transfer_between_two_flights_cost"
    label_en = "Transfer between two flights"
    label_ko = "항공편 간 이동"
    description_en = (
        "Consecutive flights of one crew member where the next one departs from a different airport "
        "than the previous one arrived at, so the crew has to be moved in between. One unit of cost is "
        "one such pair; 0 means every itinerary is a connected chain."
    )
    description_ko = (
        "한 승무원의 연속한 두 항공편에서 앞 항공편의 도착 공항과 다음 항공편의 출발 공항이 달라 그 "
        "사이에 이동이 필요한 경우를 셉니다. 해당 쌍마다 비용 1을 더하며, 0이면 모든 일정이 끊김 없이 "
        "이어집니다."
    )
