from ..._constraint import Constraint


class ProfileForbiddenRequestCost(Constraint):
    """Stops of requests on a vehicle whose profile forbids them (`TravelProfile.forbidden_requests`); a whole
    request costs 2. Default: hard, weight 1000; always on.

    On a plan with forbidden requests, a selection without a hard instance of it at a weight above 0 gets one at
    its defaults, beside any softer or weight-0 pick. A request that no vehicle may carry stays unassigned,
    which costs only medium.
    """

    name = "profile_forbidden_request_cost"
    label_en = "Forbidden requests"
    label_ko = "운송 불가 요청"
    description_en = (
        "Stops of requests that a vehicle carries although its travel profile lists them in "
        "`forbidden_requests`, such as a load the vehicle cannot take. Each such stop adds 1 to the cost, "
        "so a whole request counts 2; 0 means every vehicle carries only requests it may. Always scored, "
        "even when a constraint list leaves it out."
    )
    description_ko = (
        "차량에 배정된 요청이 이동 프로필의 `forbidden_requests`에 있으면 정차지마다 비용 1을 더합니다. "
        "픽업과 배송이 모두 배정된 요청의 비용은 2입니다. 비용이 0이면 모든 차량에 운송 가능한 요청만 배정된 것입니다. "
        "제약 조건 목록에서 생략해도 항상 적용됩니다."
    )
