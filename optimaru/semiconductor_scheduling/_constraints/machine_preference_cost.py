from ..._constraint import Constraint


class MachinePreferenceCost(Constraint):
    """Preference cost of the chosen equipment. Default: soft, weight 1."""

    name = "machine_preference_cost"
    label_en = "Equipment preference"
    label_ko = "설비 선호도"
    description_en = (
        "The qualification, yield or operating preference cost of the machine option each operation runs "
        "on. One unit is one unit of preference cost; 0 means only zero-cost tools are used."
    )
    description_ko = (
        "공정마다 실제로 쓴 설비 선택지의 인증·수율·운영 선호 비용을 더합니다. "
        "선호 비용 1이 비용 1이며, 0이면 선호 비용이 0인 설비만 사용합니다."
    )
