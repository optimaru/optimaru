"""An independent Python scorer of facility location, for test_reference_parity.py."""

from math import ceil, hypot

WEIGHTS = {  # (hard, soft) per unit of raw cost
    "facility_capacity_cost": (1, 0),
    "facility_setup_cost": (0, 2),
    "distance_from_facility_cost": (0, 6),
}


def meters(a: tuple[float, float], b: tuple[float, float]) -> int:
    """111 km per degree of latitude or longitude, rounded up."""
    return ceil(hypot(a[0] - b[0], a[1] - b[1]) * 111_000)


def constraint_costs(facilities, consumers, distances=()) -> dict[str, int]:
    """Each constraint's total. facilities: (location, setup cost, capacity); consumers: (location, demand, distance
    weight, facility or -1).
    """
    totals = dict.fromkeys(WEIGHTS, 0)
    for f, (place, setup_cost, capacity) in enumerate(facilities):
        served = [(c, consumer) for c, consumer in enumerate(consumers) if consumer[3] == f]
        if not served:
            continue
        totals["facility_setup_cost"] += setup_cost
        totals["facility_capacity_cost"] += max(0, sum(demand for _, (_, demand, _, _) in served) - capacity)
        for c, (home, _, weight, _) in served:
            length = distances[c][f] if distances else meters(home, place)
            totals["distance_from_facility_cost"] += int(length * weight + 0.5)
    return totals
