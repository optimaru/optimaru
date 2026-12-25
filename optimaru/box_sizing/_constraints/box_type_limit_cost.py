from ..._constraint import Constraint


class BoxTypeLimitCost(Constraint):
    """At most max_box_types distinct boxes may be in use. Default: hard, weight 1.

    A step function of "is this box used at all", which is why the solver has
    its own moves that close, open and swap a size."""

    name = "box_type_limit_cost"
    label_en = "Box type limit"
    label_ko = "상자 종류 수 제한"
    description_en = (
        "The number of distinct boxes in use (those a parcel ships in and the required ones) above "
        "max_box_types. 0 means the limit holds; a problem without max_box_types never costs."
    )
    description_ko = (
        "사용하는 상자 종류(화물이 나가는 상자와 required 상자)의 수가 max_box_types를 넘는 만큼입니다. 0이면 제한을 "
        "지키며, max_box_types가 없으면 비용이 없습니다."
    )
