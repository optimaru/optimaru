from ..._constraint import Constraint


class MissingSetupTimeCost(Constraint):
    """Sequence-dependent setup time missing between consecutive runs. Default: hard, weight 1."""

    name = "missing_setup_time_cost"
    label_en = "Missing setup time"
    label_ko = "부족한 셋업 시간"
    description_en = (
        "Between consecutive runs on a machine that need a setup for their recipe change, the part of the "
        "setup time that does not fit before the next run starts. One unit is one time unit of missing "
        "setup; 0 means every required setup fits."
    )
    description_ko = (
        "한 설비에서 레시피가 바뀌어 셋업이 필요한 연속 작업 사이에, 다음 작업 시작 전에 들어가지 못한 셋업 시간을 더합니다. "
        "모자란 셋업 시간 1단위가 비용 1이며, 0이면 필요한 셋업 시간이 모두 확보됩니다."
    )
