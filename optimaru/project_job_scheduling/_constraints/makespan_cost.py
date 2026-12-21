from ..._constraint import Constraint


class MakespanCost(Constraint):
    """Latest SINK end date — when the last project finishes. Default: soft, weight 1.

    One penalty for the whole schedule, not per project (a max, not a sum), so
    pulling in a project that is not last is free in this term. The value is a
    day index counted from day 0 (release dates do not move it), not a duration."""

    name = "makespan_cost"
    label_en = "Makespan"
    label_ko = "전체 완료일(메이크스팬)"
    description_en = (
        "The day the last project finishes: the latest end date of any project's last job (its "
        "sink), as a day index counted from day 0 (release dates do not shift the schedule; they "
        "only set the project-delay reference). One value for the whole schedule, so only the "
        "project that finishes last moves it. One unit of cost is one day; 0 means every project "
        "ends on day 0."
    )
    description_ko = (
        "가장 늦게 끝나는 프로젝트의 종료일, 곧 모든 프로젝트의 마지막 작업(싱크) 가운데 가장 늦은 "
        "종료일을 0일부터 센 날짜 번호로 나타냅니다(착수 가능일은 일정을 늦추지 않고 프로젝트 지연의 "
        "기준일에만 쓰입니다). 일정 전체에 값이 하나뿐이어서 가장 늦게 끝나는 프로젝트만 이 값을 "
        "바꿉니다. 하루가 비용 1이며, 0이면 모든 프로젝트가 0일에 끝납니다."
    )
