from ..._constraint import Constraint


class TrolleyCapacityCost(Constraint):
    """Buckets a trolley is short of. Default: hard, weight 1.

    Orders never share buckets, so bucket counts round up the volume of **each
    order** on the trolley — that rounding is exactly why splitting an order over
    several trolleys wastes capacity."""

    name = "trolley_capacity_cost"
    label_en = "Trolley bucket capacity"
    label_ko = "트롤리 버킷 용량"
    description_en = (
        "Buckets a trolley needs beyond the buckets it carries. Each order on the trolley "
        "rounds its own volume up to whole buckets (orders never share a bucket). One unit "
        "of cost is one missing bucket on one trolley; 0 means every trolley has enough buckets."
    )
    description_ko = (
        "트롤리에 필요한 버킷 수가 실제로 실은 버킷 수를 넘는 만큼을 더합니다. 주문끼리는 버킷을 "
        "나눠 쓰지 않으므로 트롤리 위의 주문마다 부피를 버킷 단위로 올림해 셉니다. 모자란 버킷 "
        "1개가 비용 1이며, 0이면 모든 트롤리의 버킷이 충분합니다."
    )
