from ..._constraint import Constraint


class RenewableResourceCapacityCost(Constraint):
    """Demand on a renewable resource above its capacity, day by day, of the jobs that run that day. One total.
    Default: hard, weight 1.
    """

    name = "renewable_resource_capacity_cost"
    label_en = "Renewable resource over daily capacity"
    label_ko = "재생 자원 일별 용량 초과"
    description_en = (
        "For every renewable resource (capacity that is available again each day, such as people "
        "or machines) and every day, the requirement of the jobs running that day beyond its "
        "capacity, summed over resources and days. One unit of cost is one resource unit over "
        "capacity on one day; 0 means no resource is overbooked on any day."
    )
    description_ko = (
        "재생 자원(사람이나 기계처럼 날마다 다시 쓸 수 있는 자원)과 날짜마다 그날 진행 중인 작업들의 "
        "요구량 합계가 용량을 넘는 양을 자원과 날짜에 걸쳐 모두 더합니다. 하루 동안 용량을 넘은 자원 1단위가 "
        "비용 1이며, 0이면 어느 날에도 용량을 넘는 자원이 없습니다."
    )
