from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherPeriodBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread across teachers of lessons in one period (global). Default: soft, weight 1."""

    name = "teacher_period_balance_cost"
    label_en = "Fair share of one period"
    label_ko = "특정 교시 공평 배분"
    description_en = (
        "The gap, among the listed teachers (teacher ids; empty = every teacher), between the teacher with the most days "
        "teaching in period and the one with the fewest, such as an even share of first periods. One unit of cost is one "
        "day; 0 means every listed teacher teaches in that period on as many days."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사) 가운데 period 교시에 수업하는 날이 가장 많은 교사와 가장 "
        "적은 교사의 일수 차이입니다. 1교시 수업을 고르게 나눌 때 씁니다. 하루가 비용 1이며, 0이면 지정한 교사가 그 "
        "교시에 같은 일수만큼 수업합니다."
    )
    kinds = {"teachers": "labels", "period": "count"}
    teachers: tuple[str, ...] = ()
    period: int = 1
