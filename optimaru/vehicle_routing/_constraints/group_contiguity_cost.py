from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class GroupContiguityCost(EnterpriseConstraint):
    """Enterprise: visits of one group interrupted by other visits. Default: soft, weight 1."""

    name = "group_contiguity_cost"
    label_en = "Groups served together"
    label_ko = "그룹 연속 방문"
    description_en = (
        "For each route and each group label (visit_groups: visit, group label), the number of separate runs "
        "of that group's visits beyond one: a building, a street or a customer whose stops should be served "
        "one after another. Visits without a label interrupt a run; reload stops do not. One unit of cost is "
        "one interruption; 0 means every route serves each group in one go."
    )
    description_ko = (
        "경로마다, visit_groups(방문, 그룹 이름)의 그룹마다, 그 그룹 방문이 이어진 구간의 수에서 1을 뺀 값입니다. 한 "
        "건물, 한 거리, 한 고객의 방문을 연달아 돌게 합니다. 그룹이 없는 방문은 구간을 끊고, 재적재 지점은 끊지 "
        "않습니다. 한 번 끊길 때마다 비용 1이며, 0이면 모든 경로가 같은 그룹을 이어서 방문합니다."
    )
    kinds = {"visit_groups": "index_labels"}
    visit_groups: tuple[tuple[int, str], ...] = ()
