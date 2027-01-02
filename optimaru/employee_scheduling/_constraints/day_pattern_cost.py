from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class DayPatternCost(_Scoped):
    """1 for every place where the days match `pattern`: comma-separated tokens, each a location, "OFF" (day off),
    "*" (any day), "WORK" (any worked day) or "!x" (a worked day not at location x). Example: "Location
    A,OFF,Location B". Default: soft, weight 1.
    """

    name = "day_pattern_cost"
    in_defaults = False
    label_en = "Forbidden day pattern"
    label_ko = "금지 근무 패턴"
    description_en = (
        "Occurrences of a forbidden sequence of days in an employee's roster. pattern is a comma-separated list of "
        "tokens: a location, OFF (no work), * (any day), WORK (any worked day) or !x (a worked day not at location x). "
        "One unit of cost is one matching window; 0 means the pattern never occurs."
    )
    description_ko = (
        "직원 근무표에 금지된 근무 패턴(연이은 날들의 순서)이 나타나는 횟수입니다. "
        "pattern은 쉼표로 구분한 토큰 목록이며, 각 토큰은 장소, OFF(휴무), *(아무 날), WORK(근무한 날), "
        "!x(장소 x가 아닌 곳에서 근무한 날) 가운데 하나입니다. "
        "일치하는 구간 하나가 비용 1이며, 0이면 패턴이 나타나지 않습니다."
    )
    pattern: str = ""
