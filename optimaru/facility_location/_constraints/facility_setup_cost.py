from ..._constraint import Constraint


class FacilitySetupCost(Constraint):
    """Setup cost of every facility serving at least one consumer. Default: soft, weight 2.

    A step function of "is this facility used", so moving one consumer cannot
    cross it — that is why the domain carries a separate CloseFacilityMove."""

    name = "facility_setup_cost"
    label_en = "Facility setup cost"
    label_ko = "시설 개설 비용"
    description_en = (
        "The setup cost of every facility that serves at least one consumer, paid once per facility. "
        "0 means no facility is open."
    )
    description_ko = "고객을 한 명 이상 맡은 시설마다 개설 비용을 한 번씩 더합니다. 0이면 문을 연 시설이 없습니다."
