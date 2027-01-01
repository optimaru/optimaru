from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class RouteCompactnessCost(EnterpriseConstraint):
    """Enterprise: how far each visit lies from the middle of its route. Default: soft, weight 1."""

    name = "route_compactness_cost"
    label_en = "Route compactness"
    label_ko = "경로 밀집도"
    description_en = (
        "Meters, in a straight line, between each visit and the centre of the visits on its route, so that "
        "routes cover tight areas that do not overlap. One unit of cost is one meter; 0 means every route "
        "serves a single place."
    )
    description_ko = (
        "방문마다 같은 경로 방문들의 중심까지의 직선 거리(미터)를 더합니다. 경로가 겹치지 않는 좁은 지역을 맡게 합니다. "
        "1미터가 비용 1이며, 0이면 모든 경로가 한 곳만 방문합니다."
    )
