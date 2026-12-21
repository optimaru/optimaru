from ..._constraint import Constraint


class MachineLoadImbalanceCost(Constraint):
    """Processing-load range between the tools of each equipment group. Default: soft, weight 1."""

    name = "machine_load_imbalance_cost"
    label_en = "Equipment-group load imbalance"
    label_ko = "설비 그룹 부하 불균형"
    description_en = (
        "In every equipment group with two or more machines, the difference between the most and the least "
        "loaded machine, a load being the summed processing time. One unit is one time unit of difference; "
        "0 means every group is evenly loaded."
    )
    description_ko = (
        "설비가 둘 이상인 설비 그룹마다 부하(처리 시간 합)가 가장 큰 설비와 가장 작은 설비의 차이를 더합니다. "
        "차이 시간 1단위가 비용 1이며, 0이면 모든 그룹에서 설비 부하가 같습니다."
    )
