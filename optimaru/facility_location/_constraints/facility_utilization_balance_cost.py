from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class FacilityUtilizationBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of utilization across the open facilities. Default: soft, weight 1."""

    name = "facility_utilization_balance_cost"
    label_en = "Utilization balance"
    label_ko = "가동률 균형"
    description_en = (
        "The gap, in percentage points, between the most and the least utilized open facility (demand served "
        "over capacity). One unit of cost is one percentage point; 0 means every open facility is as full."
    )
    description_ko = (
        "사용 중인 시설 가운데 가동률(맡은 수요 ÷ 용량)이 가장 높은 것과 낮은 것의 차이(퍼센트포인트)입니다. 1퍼센트포인트가 "
        "비용 1이며, 0이면 사용 중인 시설의 가동률이 모두 같습니다."
    )
