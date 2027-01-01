from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxContainersCost(EnterpriseConstraint):
    """Enterprise: containers in use beyond `value` (global). Default: hard, weight 1."""

    name = "max_containers_cost"
    label_en = "Max containers in use"
    label_ko = "최대 사용 컨테이너 수"
    description_en = (
        "Containers that hold at least one placed item beyond value, for a fixed number of trucks or dock "
        "slots. One unit of cost is one container too many; 0 means at most value containers are in use."
    )
    description_ko = (
        "놓인 물품이 하나라도 있는 컨테이너 수가 value를 넘는 만큼입니다. 차량이나 도크 수가 정해져 있을 때 씁니다. "
        "초과한 컨테이너 하나가 비용 1이며, 0이면 value개 이하의 컨테이너만 씁니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 1
