from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxParallelJobsCost(EnterpriseConstraint):
    """Enterprise: jobs running at once beyond `value`. Default: hard, weight 1."""

    name = "max_parallel_jobs_cost"
    label_en = "Jobs at once"
    label_ko = "동시 작업 수"
    description_en = (
        "Per day, the jobs in progress beyond value, such as a site's limit on lanes closed or machines down "
        "at once. One unit of cost is one job too many on one day; 0 means no day has more than value jobs."
    )
    description_ko = (
        "날마다 진행 중인 작업이 value를 넘는 수입니다. 동시에 통제할 수 있는 차로나 멈출 수 있는 설비 수가 정해져 "
        "있을 때 씁니다. 하루에 초과한 작업 하나가 비용 1이며, 0이면 어느 날도 value개보다 많은 작업이 없습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 3
