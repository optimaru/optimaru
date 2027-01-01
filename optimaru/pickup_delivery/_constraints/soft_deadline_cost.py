from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class SoftDeadlineCost(EnterpriseConstraint):
    """Enterprise: lateness of a dropoff past a soft deadline, weighted per request. Default: soft, weight 1."""

    name = "soft_deadline_cost"
    label_en = "Soft deadline"
    label_ko = "희망 도착 기한"
    description_en = (
        "Seconds a request's dropoff starts after its soft deadline (seconds on the plan's clock, like the "
        "time windows), times the request's priority in priorities (1 when not listed). Unlike a time window, "
        "being late is allowed but costs. One unit of cost is one weighted second late; 0 means every "
        "deadline is met."
    )
    description_ko = (
        "요청의 하차가 희망 기한(시간 창과 같은 기준의 초)보다 늦게 시작한 시간(초)에 priorities의 우선순위(없으면 "
        "1)를 곱합니다. 시간 창과 달리 늦어도 되지만 비용이 듭니다. 우선순위를 곱한 지연 1초가 비용 1이며, 0이면 "
        "모든 기한을 지킵니다."
    )
    kinds = {"deadlines": "index_numbers", "priorities": "index_numbers"}
    deadlines: tuple[tuple[int, float], ...] = ()  # (request, seconds)
    priorities: tuple[tuple[int, float], ...] = ()  # (request, multiplier)
