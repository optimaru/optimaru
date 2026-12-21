from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class RequiredSkillCost(_Scoped):
    """1 per assigned shift whose required skill the employee lacks. Default: hard, weight 1."""

    name = "required_skill_cost"
    label_en = "Required skill"
    label_ko = "필수 기술"
    description_en = (
        "Assigned shifts whose required skill the employee lacks (pinned shifts are not judged again). "
        "One unit of cost is one such shift; 0 means every shift is staffed by someone with its skill."
    )
    description_ko = (
        "배정된 근무 가운데 맡은 직원에게 그 근무의 필수 기술이 없는 근무를 셉니다(고정 근무는 다시 따지지 않습니다). "
        "해당 근무마다 비용 1을 더하며, 0이면 모든 근무를 그 기술을 가진 사람이 맡습니다."
    )
