from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class WorkerPairingCost(_EsConstraint):
    """A directional worker pairing over the (``bucket_days``, ``bucket_locations``)
    buckets both workers are eligible for. ``penalty=False``: they should share the
    same shift, so a bucket where exactly one works it costs 1; ``penalty=True``:
    they should not, so a bucket where both work it costs 1. Raw >= 0 in both modes
    (not a reward). ``anchor`` / ``paired`` are engine worker indices (global).
    Default: soft, weight 1."""

    name = "worker_pairing_cost"
    label_en = "Worker pairing"
    label_ko = "직원 함께·따로 근무"
    description_en = (
        "Over the given (bucket_days, bucket_locations) buckets, whether anchor and paired work together: with "
        "penalty=False they should share, so a bucket where only one of them works costs 1; with penalty=True they "
        "should not, so a bucket where both work costs 1. "
        "The raw cost is never negative; 0 means the pairing holds everywhere."
    )
    description_ko = (
        "bucket_days와 bucket_locations로 주어진 (날짜, 장소) 칸마다 anchor와 paired 직원이 함께 일하는지 "
        "확인합니다. penalty=False이면 함께 일해야 하므로 한 명만 일한 칸이 비용 1이고, penalty=True이면 함께 일하면 "
        "안 되므로 둘 다 일한 칸이 비용 1입니다. 원시 비용은 음수가 아니며, 0이면 모든 칸에서 조건이 지켜집니다."
    )
    anchor: int = -1
    paired: int = -1
    bucket_days: tuple[int, ...] = ()
    bucket_locations: tuple[str, ...] = ()
    penalty: bool = False
