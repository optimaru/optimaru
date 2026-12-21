from ..._constraint import Constraint


class UnassignedStaysCost(Constraint):
    """Nights spent on the "no bed" sentinel. Default: medium, weight 1 (medium units).

    The domain folds medium into the engine soft level as ``medium * 10^9``; the fold
    belongs to the domain (every ``constraint_costs()`` entry carries it as
    ``medium_fold``), so the weight carries no 10^9 factor."""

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
