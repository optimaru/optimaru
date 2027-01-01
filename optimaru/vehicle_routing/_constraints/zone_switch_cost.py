from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ZoneSwitchCost(EnterpriseConstraint):
    """Enterprise: a route going back and forth between zones. Default: soft, weight 1."""

    name = "zone_switch_cost"
    label_en = "Zone changes"
    label_ko = "구역 간 이동"
    description_en = (
        "Times a route moves from a stop in one zone to a stop in another (visit_zones: visit, zone label), so "
        "that a route finishes one area before entering the next. Visits without a zone and reload stops are "
        "passed over. One unit of cost is one change of zone; 0 means every route stays in a single zone."
    )
    description_ko = (
        "경로가 한 구역의 방문에서 다른 구역의 방문으로 넘어가는 횟수입니다(visit_zones: 방문, 구역 이름). 한 지역을 "
        "마치고 다음 지역으로 가게 합니다. 구역이 없는 방문과 재적재 지점은 건너뜁니다. 구역이 한 번 바뀔 때마다 "
        "비용 1이며, 0이면 모든 경로가 한 구역 안에 머뭅니다."
    )
    kinds = {"visit_zones": "index_labels"}
    visit_zones: tuple[tuple[int, str], ...] = ()
