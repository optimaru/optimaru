"""An independent Python scorer of maintenance schedules, for test_reference_parity.py. Days are epoch days."""

from itertools import combinations

WEIGHTS = {  # (hard, soft) per unit of raw cost
    "min_start_date_cost": (1, 0),
    "max_end_date_cost": (1, 0),
    "before_ideal_end_date_cost": (0, 1),
    "after_ideal_end_date_cost": (0, 1_000_000),
    "crew_conflict_cost": (1, 0),
    "tag_conflict_cost": (0, 1_000),
}


def is_weekend(day: int) -> bool:
    return (day + 3) % 7 >= 5  # 1970-01-01 was a Thursday


def end_date(start: int, working_days: int) -> int:
    """The day after the last of `working_days` weekdays from `start`."""
    day = start
    while working_days:
        working_days -= not is_weekend(day)
        day += 1
    return day


def constraint_costs(placed) -> dict[str, int]:
    """Each constraint's total over the placed jobs: dicts with crew, start, duration, tags and the three dates."""
    totals = dict.fromkeys(WEIGHTS, 0)
    for job in placed:
        job["end"] = end = end_date(job["start"], job["duration"])
        if job["min_start"] is not None:
            totals["min_start_date_cost"] += max(0, job["min_start"] - job["start"])
        if job["max_end"] is not None:
            totals["max_end_date_cost"] += max(0, end - job["max_end"])
        if job["ideal_end"] is not None:
            totals["before_ideal_end_date_cost"] += max(0, job["ideal_end"] - end)
            totals["after_ideal_end_date_cost"] += max(0, end - job["ideal_end"])
    for left, right in combinations(placed, 2):
        shared = max(0, min(left["end"], right["end"]) - max(left["start"], right["start"]))
        totals["crew_conflict_cost"] += shared * (left["crew"] == right["crew"])
        totals["tag_conflict_cost"] += shared * len(set(left["tags"]) & set(right["tags"]))
    return totals
