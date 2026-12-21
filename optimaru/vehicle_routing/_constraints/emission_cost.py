from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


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
        "경로가 배출하는 CO2 그램입니다. 달린 미터에 차량의 미터당 그램(per_vehicle 또는 grams_per_meter)을 곱하고, "
        "실은 양에 비례해 만재 시 load_factor만큼 늘립니다. 1그램이 비용 1이며, 0이면 아무것도 달리지 않습니다."
    )
    kinds = {"grams_per_meter": "amount", "per_vehicle": "index_numbers", "load_factor": "amount"}
    grams_per_meter: float = 0.2
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, grams per meter)
    load_factor: float = 0.0  # 0.25 = a full vehicle emits 25 % more per meter
