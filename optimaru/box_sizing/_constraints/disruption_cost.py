from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Parcels in another box than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `BoxSizingProblemModel` (or its dict),
    matched by parcel id: per candidate box, the parcels it took in the reference that now ship in another
    box (each parcel 1, whatever its quantity)."""

    description_en = (
        "Parcels that ship in another box than in the reference plan, counted at the box they left; each parcel "
        "costs 1, whatever its quantity. Parcels the reference does not box never count; 0 means every parcel "
        "keeps its reference box."
    )
    description_ko = (
        "기준 계획과 다른 상자로 나가는 화물의 수입니다. 기준 계획의 상자별로 집계합니다. 화물마다 수량과 관계없이 "
        "비용 1입니다. 기준 계획에서 상자가 없던 화물은 세지 않으며, 0이면 모든 화물이 기준 계획의 상자를 그대로 "
        "씁니다."
    )
