from ..._constraint import Constraint


class RequiredSkillCost(Constraint):
    """Skills the task type requires that the assigned employee lacks. Default: hard, weight 1.

    hard[0]; the domain's below-hard fold puts one missing skill 10^9 engine-hard
    units above one unassigned task, so the weight is in plain hard units."""

    name = "required_skill_cost"
    label_en = "Required skills"
    label_ko = "필요 기술"
    description_en = (
        "Required skills of each assigned task's type that its employee does not have, summed over "
        "the employee's tasks (one task can miss several). One unit of cost is one missing skill; "
        "0 means every assigned task is done by a fully skilled employee."
    )
    description_ko = (
        "배정된 작업마다 작업 유형이 요구하는 기술 가운데 담당 직원에게 없는 기술을 모두 셉니다(작업 하나에서 "
        "여러 개가 빠질 수 있습니다). 빠진 기술 1개가 비용 1이며, 0이면 모든 작업을 필요한 기술을 다 갖춘 "
        "직원이 맡습니다."
    )
