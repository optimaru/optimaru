from ..._constraint import Constraint


class RequiredSkillCost(Constraint):
    """Skills a task needs and its employee lacks. Default: hard, weight 1.

    One missing skill outweighs 10^9 unassigned tasks.
    """

    name = "required_skill_cost"
    label_en = "Required skills"
    label_ko = "필요 기술"
    description_en = (
        "Required skills of each assigned task's type that its employee does not have, summed over "
        "the employee's tasks (one task can miss several). One unit of cost is one missing skill; "
        "0 means every assigned task is done by a fully skilled employee."
    )
    description_ko = (
        "배정된 작업마다 작업 유형이 요구하는 기술 가운데 담당 직원에게 없는 기술의 수를 더합니다(작업 하나에서 "
        "여러 개가 빠질 수 있습니다). 빠진 기술 1개가 비용 1이며, 0이면 모든 작업을 필요한 기술을 다 갖춘 "
        "직원이 맡습니다."
    )
