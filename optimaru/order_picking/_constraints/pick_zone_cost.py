from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PickZoneCost(EnterpriseConstraint):
    """Enterprise: picks a trolley makes outside its zones. Default: hard, weight 1."""

    name = "pick_zone_cost"
    label_en = "Picking zones"
    label_ko = "피킹 구역"
    description_en = (
        "Pick tasks done by a trolley whose zones do not include the task's zone, for pickers who may enter "
        "only some areas (cold store, high-value cage). A task without a zone, or a trolley without zones, is "
        "never counted. One unit of cost is one such pick; 0 means every trolley stays in its zones."
    )
    description_ko = (
        "트롤리가 맡은 피킹 작업 가운데 그 트롤리의 구역 밖에 있는 작업의 수입니다. 냉장 창고, 고가품 구역처럼 일부 "
        "작업자만 들어가는 곳에 씁니다. 구역이 없는 작업이나 구역이 없는 트롤리는 제외합니다. 그런 피킹 하나가 "
        "비용 1이며, 0이면 모든 트롤리가 자기 구역 안에서만 피킹합니다."
    )
    kinds = {"task_zones": "index_labels", "trolley_zones": "index_labels"}
    default_level = "hard"
    task_zones: tuple[tuple[int, str], ...] = ()  # (pick task, zone)
    trolley_zones: tuple[tuple[int, str], ...] = ()  # (trolley, zone); a trolley may have several
