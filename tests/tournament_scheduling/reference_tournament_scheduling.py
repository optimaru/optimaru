"""An independent Python scorer of tournament schedules, for test_reference_parity.py."""

import math
from collections import Counter
from itertools import combinations


def unfairness(loads) -> float:
    """sqrt(sum(load^2) - sum(load)^2 / n) over the loads that are not 0, to six significant digits."""
    loads = [load for load in loads if load]
    if not loads:
        return 0.0
    squares = sum(load * load for load in loads)
    return float(f"{math.sqrt(squares - sum(loads) ** 2 / len(loads)):.6g}")


def constraint_costs(slots, penalties) -> dict[str, float]:
    """Each constraint's total: ``slots`` are (day, team or None), ``penalties`` are (team, day)."""
    played = [(day, team) for day, team in slots if team is not None]
    cells = Counter(played)
    meetings = Counter(
        tuple(sorted((left, right)))
        for (d1, left), (d2, right) in combinations(played, 2)
        if d1 == d2 and left != right
    )
    return {
        "team_conflict_cost": sum(math.comb(count, 2) for count in cells.values()),
        "team_unavailability_cost": sum((day, team) in cells for team, day in penalties),
        "assignment_count_imbalance_cost": unfairness(Counter(team for _, team in played).values()),
        "confrontation_count_imbalance_cost": unfairness(meetings.values()),
    }
