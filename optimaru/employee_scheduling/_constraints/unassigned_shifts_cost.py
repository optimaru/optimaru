from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class UnassignedShiftsCost(_EsConstraint):
    """The number of shifts without an employee, as one total. Default: hard, weight 1."""

    name = "unassigned_shifts_cost"
    in_defaults = False
    label_en = "Shifts left unassigned"
    label_ko = "미배정 근무"
    description_en = (
        "Shifts left without an employee. One unit of cost is one empty shift; 0 means every shift is covered."
    )
    description_ko = "직원이 배정되지 않은 근무의 수입니다. 빈 근무 하나가 비용 1이며, 0이면 모든 근무가 채워졌습니다."
