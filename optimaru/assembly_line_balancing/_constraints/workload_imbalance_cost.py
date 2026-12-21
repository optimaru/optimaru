from ..._constraint import Constraint


class WorkloadImbalanceCost(Constraint):
    """Load range of the used stations. Default: soft, weight 0 (opt-in)."""

    name = "workload_imbalance_cost"
    label_en = "Workload imbalance"
    label_ko = "작업량 불균형"
    description_en = (
        "The processing time of the most loaded used station minus that of the least loaded one. "
        "Off by default (weight 0); 0 means every used station carries the same load."
    )
    description_ko = (
        "사용 중인 작업장 가운데 작업 시간이 가장 많은 작업장과 가장 적은 작업장의 차이입니다. "
        "기본으로는 꺼져 있으며(가중치 0), 0이면 사용 중인 모든 작업장의 작업량이 같습니다."
    )
