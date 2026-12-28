from ..._constraint import Constraint


class UnassignedStaysCost(Constraint):
    """Nights of the stays without a bed. Default: medium, weight 1.

    The weight is in units of its level: the factor 10^9 that folds medium into soft is added later.
    """

    name = "unassigned_stays_cost"
    label_en = "Unassigned stays"
    label_ko = "병상 미배정 입원"
    description_en = (
        'The nights of the stays left without a bed (the solver\'s "no bed" value). '
        "One unit of cost is one night without a bed; 0 means every stay has a bed."
    )
    description_ko = (
        "병상을 배정받지 못한 입원(솔버의 '병상 없음' 값)의 재원 밤을 모두 더합니다. "
        "비용은 병상 없이 보내는 밤 1박당 1이며, 0이면 모든 입원이 병상을 배정받았습니다."
    )
