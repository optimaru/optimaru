from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class SynchronizedArrivalCost(EnterpriseConstraint):
    """Enterprise: visits of one job that do not start together. Default: hard, weight 1."""

    name = "synchronized_arrival_cost"
    label_en = "Synchronized visits"
    label_ko = "동시 방문"
    description_en = (
        "For each group of visits (visit_groups: visit, group label), such as a job that needs two crews at "
        "once, the seconds between the earliest and the latest service start of its served visits beyond "
        "tolerance_seconds. The visits may be on different vehicles. One unit of cost is one second apart; 0 "
        "means every group starts within the tolerance."
    )
    description_ko = (
        "visit_groups(방문, 그룹 이름)로 묶은 그룹마다, 배정된 방문 가운데 가장 이른 서비스 시작과 가장 늦은 서비스 "
        "시작의 차이가 tolerance_seconds를 넘는 시간(초)입니다. 두 팀이 동시에 해야 하는 작업 같은 경우에 씁니다. "
        "방문들은 다른 차량에 있어도 됩니다. 초과한 1초가 비용 1이며, 0이면 모든 그룹이 허용 범위 안에서 함께 "
        "시작합니다."
    )
    kinds = {"visit_groups": "index_labels", "tolerance_seconds": "amount"}
    default_level = "hard"
    visit_groups: tuple[tuple[int, str], ...] = ()
    tolerance_seconds: float = 0.0
