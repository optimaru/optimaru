from ..._constraint import Constraint


class ProjectDelayCost(Constraint):
    """Days by which each project's SINK passes its critical path end. Default: medium,
    weight 1 (medium units).

    Measured from (releaseDate + criticalPathDuration); finishing early costs nothing —
    only delay counts. The domain folds medium into the engine soft level as
    ``medium * 10^9``; the fold belongs to the domain (every ``constraint_costs()`` entry
    carries it as ``medium_fold``), so the weight carries no 10^9 factor."""

    name = "project_delay_cost"
    label_en = "Project delay"
    label_ko = "프로젝트 지연"
    description_en = (
        "Days by which each project's last job (its sink) ends after the project's critical-path "
        "end date (release date + critical path duration), summed over the projects; finishing "
        "early earns nothing. One unit of cost is one day of delay; 0 means every project ends "
        "on time."
    )
    description_ko = (
        "프로젝트마다 마지막 작업(싱크)이 끝나는 날이 임계 경로 종료일보다 늦은 일수를 모두 더합니다. "
        "임계 경로 종료일은 프로젝트의 착수 가능일(릴리스일)에 임계 경로 기간을 더한 날입니다. 일찍 "
        "끝나도 이득은 없습니다. 하루 지연이 비용 1이며, 0이면 모든 프로젝트가 제때 끝납니다."
    )
