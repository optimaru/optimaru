from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassMaxGapsCost(EnterpriseConstraint):
    """Enterprise: a class's idle periods beyond a daily and a weekly allowance. Default: soft, weight 1."""

    name = "class_max_gaps_cost"
    label_en = "Class idle periods limit"
    label_ko = "학급 공강 한도"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the idle periods between lessons of a day "
        "beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no "
        "weekly allowance). One unit of cost is one idle period too many; 0 means every listed class stays within both "
        "allowances."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, 하루의 수업 사이 공강이 max_per_day(None이면 일일 "
        "한도 없음)를 넘는 만큼과 한 주의 공강 합이 max_per_week(None이면 주간 한도 없음)를 넘는 만큼을 더합니다. "
        "넘은 공강 한 교시가 비용 1이며, 0이면 지정한 학급이 두 한도 안에 있습니다."
    )
    kinds = {"classes": "labels", "max_per_day": "whole", "max_per_week": "whole"}
    classes: tuple[str, ...] = ()
    max_per_day: int | None = 0
    max_per_week: int | None = None
