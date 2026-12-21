from ..._constraint import Constraint


class MachineUnavailabilityCost(Constraint):
    """Processing time inside machine downtime windows. Default: hard, weight 1."""

    name = "machine_unavailability_cost"
    label_en = "Equipment unavailability"
    label_ko = "설비 사용 불가 시간"
    description_en = (
        "The processing time that falls inside a machine's unavailable windows (preventive maintenance or "
        "other downtime). One unit is one time unit of work during downtime; 0 means nothing runs while its "
        "machine is down."
    )
    description_ko = (
        "설비의 사용 불가 시간대(예방 정비나 기타 정지) 안에 걸친 처리 시간을 더합니다. "
        "정지 중 처리 시간 1단위가 비용 1이며, 0이면 정지 중인 설비에서 처리되는 작업이 없습니다."
    )
