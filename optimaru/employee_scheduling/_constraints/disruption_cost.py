from dataclasses import dataclass
from typing import ClassVar

from ..._constraint import Disruption


@dataclass(frozen=True)
class DisruptionCost(Disruption):
    """Shifts with another employee than in a reference plan (minimal-disruption replanning). Default:
    soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `models.ScheduleSolution` (or its dict),
    matched by shift and worker id: per employee, the shifts they had in the reference that went to
    someone else or were left unassigned. On the compiled path the reference is an `EmployeeSchedule`
    holding the earlier assignment, or one employee index per shift (-1 = none)."""

    bounds: ClassVar[dict[str, dict[str, float]]] = {}

    description_en = (
        "Shifts assigned to another employee than in the reference plan, or left unassigned, counted at the "
        "employee who had them. Shifts the reference leaves unassigned never count; 0 means every shift keeps "
        "its reference employee."
    )
    description_ko = (
        "기준 계획과 다른 직원에게 배정되었거나 미배정으로 남은 근무의 수로, 원래 맡았던 직원에게서 "
        "셉니다. 기준 계획에서 미배정이던 근무는 세지 않으며, 0이면 모든 근무가 기준 계획의 직원을 "
        "그대로 유지합니다."
    )
