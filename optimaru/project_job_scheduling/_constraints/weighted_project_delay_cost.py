from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class WeightedProjectDelayCost(EnterpriseConstraint):
    """Enterprise: project delays weighted by project. Default: soft, weight 1."""

    name = "weighted_project_delay_cost"
    label_en = "Weighted project delay"
    label_ko = "가중 프로젝트 지연"
    description_en = (
        "Each project's delay beyond its critical path, times its weight in weights (1 when not listed), so "
        "that important projects finish first. One unit of cost is one weighted period; 0 means no project "
        "is delayed."
    )
    description_ko = (
        "프로젝트마다 임계 경로보다 늦어진 기간에 weights의 가중치(없으면 1)를 곱합니다. 중요한 프로젝트를 먼저 "
        "끝내게 합니다. 가중치를 곱한 한 기간이 비용 1이며, 0이면 어떤 프로젝트도 늦지 않습니다."
    )
    kinds = {"weights": "index_numbers"}
    weights: tuple[tuple[int, float], ...] = ()  # (project, weight)
