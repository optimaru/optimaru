from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ParcelClearanceCost(EnterpriseConstraint):
    """Enterprise: too little room around a parcel for cushioning. Default: hard, weight 1."""

    name = "parcel_clearance_cost"
    label_en = "Cushioning clearance"
    label_ko = "완충 여유 공간"
    description_en = (
        "For every listed parcel in a box, the length by which the box's sides fall short of the parcel's "
        "sides plus clearance, compared side by side from the shortest to the longest, so that fragile "
        "goods have room for cushioning. clearance is the room added to each of the three sides in total "
        "(both faces together). parcels lists positions in the problem's parcels; empty means every parcel. "
        "One unit of cost is one unit of length missing, counted once per parcel whatever its quantity; 0 "
        "means every listed parcel has clearance to spare on each side."
    )
    description_ko = (
        "parcels에 지정한 화물마다, 그 상자의 각 변이 화물의 변에 clearance를 더한 길이에 모자란 양입니다. 변은 짧은 "
        "것부터 긴 것까지 순서대로 비교합니다. 깨지기 쉬운 물품에 완충재를 넣을 공간을 남길 때 씁니다. clearance는 "
        "세 변 각각에 더하는 여유의 합(양쪽 면을 합친 값)입니다. parcels에 문제의 화물 목록에서의 위치를 지정하고, "
        "비워 두면 모든 화물입니다. 모자란 길이 1이 비용 1이고 수량과 상관없이 화물마다 한 번만 계산하며, 0이면 지정한 "
        "모든 화물의 각 변에 clearance 이상의 여유가 있습니다."
    )
    kinds = {"clearance": "amount", "parcels": "indices"}
    default_level = "hard"
    clearance: float = 0.0
    parcels: tuple[int, ...] = ()  # positions in problem.parcels; empty: every parcel
