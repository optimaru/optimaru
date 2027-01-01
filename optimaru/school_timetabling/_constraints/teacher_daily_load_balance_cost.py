from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherDailyLoadBalanceCost(EnterpriseConstraint):
    """Enterprise: uneven teaching days for a teacher. Default: soft, weight 1."""

    name = "teacher_daily_load_balance_cost"
    label_en = "Even teaching days"
    label_ko = "교사 일별 수업 균형"
    description_en = (
        "Per teacher, the gap between their fullest and their lightest teaching day (days without lessons "
        "left out), so that no day is overloaded. One unit of cost is one period; 0 means every teacher "
        "teaches as many periods on each of their days."
    )
    description_ko = (
        "교사마다 수업이 가장 많은 날과 가장 적은 날(수업 없는 날 제외)의 교시 수 차이입니다. 하루에 수업이 몰리지 않게 합니다. "
        "한 교시가 비용 1이며, 0이면 모든 교사가 출근하는 날마다 같은 수의 수업을 합니다."
    )
