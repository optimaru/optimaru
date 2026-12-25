from ..._constraint import Constraint


class BoxTypeCost(Constraint):
    """The number of distinct boxes in use. Default: soft, weight 0 (opt-in).

    Pick it with a weight to give every size a fixed cost: the weight is what
    stocking one more size costs, in the units of the soft level."""

    name = "box_type_cost"
    label_en = "Box types in use"
    label_ko = "사용하는 상자 종류 수"
    description_en = (
        "The number of distinct boxes in use (those a parcel ships in and the required ones). "
        "Its weight is the fixed cost of stocking one more size; at the default weight 0 it scores nothing."
    )
    description_ko = (
        "사용하는 상자 종류(화물이 나가는 상자와 required 상자)의 수입니다. 가중치는 상자 종류를 하나 추가할 때 드는 "
        "고정 비용이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )
