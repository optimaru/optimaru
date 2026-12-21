from ..._constraint import Constraint


class ProfileForbiddenVisitCost(Constraint):
    """Visits served by a vehicle whose profile forbids them. Default: hard, weight 1000; always on.

    `TravelProfile.forbidden_visits` names the visits a vehicle on the profile may not
    serve. Every solve scores this constraint hard, listed or not: on a plan with forbidden
    visits, a selection without a hard instance of it at a weight above 0 gets one at its
    defaults, beside any softer or weight-0 pick, which scores as picked but does not
    switch the rule off (on a plan without forbidden visits nothing is added). Leaving
    a visit unassigned costs only medium, so one that no vehicle may serve waits.
    Engine-only (no CP-SAT plugin)."""

    name = "profile_forbidden_visit_cost"
    label_en = "Forbidden visits"
    label_ko = "차량별 방문 제한"
    description_en = (
        "Visits served by a vehicle whose travel profile lists them in `forbidden_visits`, such as a "
        "job that needs a skill the technician lacks. Each such visit adds 1 to the cost; 0 means "
        "every vehicle serves only visits it may. Always scored, even when a constraint list leaves it out."
    )
    description_ko = (
        "이동 프로필의 `forbidden_visits`에 들어 있는 방문지를 그 프로필의 차량이 맡은 경우를 셉니다. "
        "기사에게 없는 기술이 필요한 작업 같은 경우입니다. 위반한 방문지마다 비용 1을 더하며, 0이면 모든 "
        "차량이 맡을 수 있는 방문지만 맡습니다. 제약 조건 목록에서 생략해도 항상 적용됩니다."
    )
