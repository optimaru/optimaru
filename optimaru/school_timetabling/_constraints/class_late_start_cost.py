from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassLateStartCost(EnterpriseConstraint):
    """Enterprise: days a class starts after `first_period`, beyond `max_late_starts` a week. Default: soft, weight 1."""

    name = "class_late_start_cost"
    label_en = "Class late starts"
    label_ko = "학급 늦은 등교"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the days whose first lesson is after "
        "first_period, beyond max_late_starts a week. One unit of cost is one late start too many; 0 means every listed "
        "class starts by first_period on all but max_late_starts of its days."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, 첫 수업이 first_period 교시보다 늦게 시작하는 날이 "
        "주당 max_late_starts를 넘는 일수입니다. 넘은 하루가 비용 1이며, 0이면 지정한 학급이 max_late_starts일을 "
        "빼고는 모두 first_period 교시까지 수업을 시작합니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "max_late_starts": "whole"}
    classes: tuple[str, ...] = ()
    first_period: int = 1
    max_late_starts: int = 0
