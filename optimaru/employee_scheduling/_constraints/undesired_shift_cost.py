from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class UndesiredShiftCost(_Scoped, EnterpriseConstraint):
    """Enterprise: shifts given to an employee who asked not to work them. Default: soft, weight 1."""

    name = "undesired_shift_cost"
    label_en = "Shift-off requests"
    label_ko = "근무 기피 요청"
    description_en = (
        "Assignments listed in pairs: each [employee index, shift index] names a shift that employee asked "
        "not to work (a single shift, finer than an undesired day). One unit of cost is one such assignment; "
        "0 means every shift-off request is granted."
    )
    description_ko = (
        "pairs에 기피 근무로 지정했는데도 배정된 근무의 수입니다. [직원 색인, 근무 색인] 쌍마다 그 직원이 맡고 싶어 "
        "하지 않는 근무를 지정합니다(기피일보다 세밀한, 근무 하나 단위의 요청). 그런 배정 하나가 비용 1이며, 0이면 "
        "모든 기피 요청이 반영됩니다."
    )
    kinds = {"pairs": "index_pairs"}
    pairs: tuple[tuple[int, int], ...] = ()
