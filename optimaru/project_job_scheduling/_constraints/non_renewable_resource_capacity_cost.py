from ..._constraint import Constraint


class NonRenewableResourceCapacityCost(Constraint):
    """Total demand on a non-renewable resource above its capacity. Default: hard, weight 1.

    Stock that is gone once used, so "when" things run does not matter — the only
    component that does not read the date chain."""

    name = "non_renewable_resource_capacity_cost"
    label_en = "Non-renewable resource over capacity"
    label_ko = "비재생 자원 용량 초과"
    description_en = (
        "For every non-renewable resource (a stock that is used up, such as a budget), the total "
        "requirement of the execution modes chosen for all jobs beyond its capacity, summed over "
        "those resources; when the jobs run does not matter. One unit of cost is one resource unit "
        "over capacity; 0 means every stock suffices."
    )
    description_ko = (
        "비재생 자원(예산처럼 한 번 쓰면 없어지는 자원)마다 각 작업에 선택된 실행 모드의 요구량 합계가 "
        "용량을 넘는 양을 모두 더합니다. 작업을 언제 하는지는 상관없습니다. 용량을 넘은 자원 1단위가 "
        "비용 1이며, 0이면 모든 비재생 자원이 용량 안에 있습니다."
    )
