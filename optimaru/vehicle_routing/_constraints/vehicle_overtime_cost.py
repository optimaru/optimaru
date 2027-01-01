from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class VehicleOvertimeCost(EnterpriseConstraint):
    """Enterprise: route time past the end of the regular shift. Default: soft, weight 1."""

    name = "vehicle_overtime_cost"
    label_en = "Overtime"
    label_ko = "초과 근무"
    description_en = (
        "Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every "
        "vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of "
        "overtime; 0 means every route ends within regular hours."
    )
    description_ko = (
        "경로가 기사의 정규 근무 종료(모든 차량에 같은 regular_end_seconds 또는 per_vehicle의 차량별 값) 뒤에 끝난 "
        "시간(초)입니다. 초과 근무에 수당이 따로 들 때 씁니다. 1초가 비용 1이며, 0이면 모든 경로가 정규 시간 안에 "
        "끝납니다."
    )
    kinds = {"regular_end_seconds": "amount", "per_vehicle": "index_numbers"}
    regular_end_seconds: float | None = None  # None = no regular end for the vehicles per_vehicle leaves out
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, seconds)
