from ..._constraint import Constraint


class WorkdayClassicMatchesCost(Constraint):
    """Derbies played in a round that is neither a weekend nor a holiday. Default: soft, weight 1000.

    Expensive enough against the km travel terms that the search takes long detours
    to put a derby on a Saturday."""

    name = "workday_classic_matches_cost"
    label_en = "Derby on a workday"
    label_ko = "평일 더비 경기"
    description_en = (
        "Classic matches (derbies) played in a round that is neither a weekend nor a holiday. "
        "One unit of cost is one such derby (default weight 1000); "
        "0 means every derby is on a weekend or holiday."
    )
    description_ko = (
        "주말도 공휴일도 아닌 라운드에 열리는 더비(클래식 매치)의 수입니다. "
        "그런 더비 하나가 비용 1(기본 가중치 1000)이며, 0이면 모든 더비가 주말이나 공휴일에 열립니다."
    )
