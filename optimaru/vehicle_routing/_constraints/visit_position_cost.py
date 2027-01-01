from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class VisitPositionCost(EnterpriseConstraint):
    """Enterprise: visits that must open or close their route and do not. Default: hard, weight 1."""

    name = "visit_position_cost"
    label_en = "First and last stops"
    label_ko = "첫 방문·마지막 방문 지정"
    description_en = (
        "Visits listed in first that are not the first stop of their route, and visits listed in last that are "
        "not the last stop, such as a pickup that must come before everything else or a drop at the end of the "
        "day. Reload stops are not counted as stops. One unit of cost is one such visit; 0 means every listed "
        "visit that is served opens or closes its route as asked."
    )
    description_ko = (
        "first에 지정했지만 경로의 첫 방문이 아닌 방문과, last에 지정했지만 마지막 방문이 아닌 방문의 수입니다. "
        "무엇보다 먼저 들러야 하는 수거나 하루 끝에 들르는 납품에 씁니다. 재적재 지점은 방문으로 계산하지 않습니다. "
        "그런 방문 하나가 비용 1이며, 0이면 배정된 지정 방문이 모두 경로의 처음이나 끝에 있습니다."
    )
    kinds = {"first": "indices", "last": "indices"}
    default_level = "hard"
    first: tuple[int, ...] = ()  # positions in plan.visits
    last: tuple[int, ...] = ()
