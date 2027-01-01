from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ProjectDeadlineCost(EnterpriseConstraint):
    """Enterprise: projects finishing after their deadline. Default: hard, weight 1."""

    name = "project_deadline_cost"
    label_en = "Project deadline"
    label_ko = "프로젝트 마감"
    description_en = (
        "Periods a project finishes after its deadline in deadlines (on the schedule's clock). One unit of "
        "cost is one period late; 0 means every listed project meets its deadline."
    )
    description_ko = (
        "프로젝트가 deadlines의 마감(일정과 같은 기준) 뒤에 끝난 기간입니다. 한 기간 지연이 비용 1이며, 0이면 지정한 "
        "프로젝트가 모두 마감을 지킵니다."
    )
    kinds = {"deadlines": "index_numbers"}
    default_level = "hard"
    deadlines: tuple[tuple[int, float], ...] = ()  # (project, period)
