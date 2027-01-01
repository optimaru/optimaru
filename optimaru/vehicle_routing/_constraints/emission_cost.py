from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class EmissionCost(EnterpriseConstraint):
    """Enterprise: the carbon emitted on the routes. Default: soft, weight 1."""

    name = "emission_cost"
    label_en = "Carbon emission"
    label_ko = "탄소 배출"
    description_en = (
        "Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or "
        "grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit "
        "of cost is one gram; 0 means nothing is driven."
    )
    description_ko = (
        "경로의 CO2 배출량(그램)입니다. 주행 거리(미터)에 차량의 미터당 배출량(per_vehicle 또는 grams_per_meter)을 "
        "곱하고, 적재량에 비례해 늘립니다(만재일 때 load_factor만큼). 1그램이 비용 1이며, 0이면 운행하는 차량이 "
        "없습니다."
    )
    kinds = {"grams_per_meter": "amount", "per_vehicle": "index_numbers", "load_factor": "amount"}
    grams_per_meter: float = 0.2
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, grams per meter)
    load_factor: float = 0.0  # 0.25 = a full vehicle emits 25 % more per meter
