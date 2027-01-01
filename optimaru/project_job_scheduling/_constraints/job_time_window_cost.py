from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class JobTimeWindowCost(EnterpriseConstraint):
    """Enterprise: jobs outside their own start-no-earlier / finish-no-later dates. Default: hard, weight 1."""

    name = "job_time_window_cost"
    label_en = "Job time window"
    label_ko = "작업 기간 제한"
    description_en = (
        "Periods a job starts before its earliest start in earliest_starts, plus periods it ends after its "
        "latest end in latest_ends (both on the schedule's clock, by job index): a delivery of material that "
        "a job must wait for, or a milestone inside a project. One unit of cost is one period too early or "
        "too late; 0 means every listed job runs inside its window."
    )
    description_ko = (
        "작업이 earliest_starts의 가장 이른 시작보다 일찍 시작한 기간과 latest_ends의 가장 늦은 종료보다 늦게 끝난 "
        "기간의 합입니다(둘 다 일정과 같은 기준, 작업 색인별). 자재가 들어와야 시작할 수 있는 작업이나 프로젝트 안의 "
        "중간 마감에 씁니다. 한 기간 이르거나 늦은 것이 비용 1이며, 0이면 지정한 작업이 모두 정해진 기간 안에 "
        "있습니다."
    )
    kinds = {"earliest_starts": "index_numbers", "latest_ends": "index_numbers"}
    default_level = "hard"
    earliest_starts: tuple[tuple[int, float], ...] = ()  # (job, period): positions in schedule.jobs
    latest_ends: tuple[tuple[int, float], ...] = ()  # (job, period)
