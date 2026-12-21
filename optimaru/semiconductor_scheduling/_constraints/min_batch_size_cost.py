from ..._constraint import Constraint


class MinBatchSizeCost(Constraint):
    """Lots missing below a batch tool's preferred minimum run size. Default: soft, weight 1."""

    name = "min_batch_size_cost"
    label_en = "Batch below minimum size"
    label_ko = "최소 배치 크기 미달"
    description_en = (
        "For every batch run (one recipe family and batch id on a batch tool), the lots missing to reach the "
        "tool's minimum batch size. One unit is one missing lot; 0 means every batch run is full enough."
    )
    description_ko = (
        "배치 설비의 배치 작업(같은 레시피 계열·배치 ID)마다 최소 배치 크기에 모자란 로트 수를 더합니다. "
        "모자란 로트 하나가 비용 1이며, 0이면 모든 배치가 최소 크기를 채웁니다."
    )
