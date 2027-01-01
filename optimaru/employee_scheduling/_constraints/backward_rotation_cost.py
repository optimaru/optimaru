from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class BackwardRotationCost(_Scoped, EnterpriseConstraint):
    """Enterprise: a shift that starts earlier in the day than the one the day before. Default: soft, weight 1."""

    name = "backward_rotation_cost"
    label_en = "Forward rotation"
    label_ko = "정방향 교대"
    description_en = (
        "Pairs of consecutive worked days on which the second day's shift starts more than min_minutes earlier "
        "in the day than the first day's (an evening shift followed by a morning one). Rotating forward, "
        "morning to evening to night, is easier on sleep. One unit of cost is one such pair; 0 means every "
        "rotation goes forward."
    )
    description_ko = (
        "연이어 일한 두 날 가운데 둘째 날 근무의 하루 중 시작 시각이 첫째 날보다 min_minutes 넘게 이른 경우의 "
        "수입니다(예: 저녁 근무 다음 날 아침 근무). 아침에서 저녁, 밤으로 도는 정방향 교대가 수면에 덜 해롭습니다. "
        "그런 경우 하나가 비용 1이며, 0이면 모든 교대가 정방향입니다."
    )
    bounds = {"min_minutes": {"ge": 0}}
    min_minutes: int = 0
