"""Helpers in Python on top of the C++ core."""

import random

from ._core import CONSTRAINT_NAMES, Employee, EmployeeSchedule, Shift, minutes

__all__ = [
    "list_constraints",
    "make_random_roster",
    "summary",
    "to_dataframe",
]


def list_constraints():
    """Every constraint name `DecomposedCalculator.add` accepts. `constraint_info()` has their defaults, and one
    more row for ``disruption_cost``, which needs a reference plan.
    """
    return list(CONSTRAINT_NAMES)


def make_random_roster(days=5, shifts_per_day=4, employees=6, skills=("Skill A", "Skill B", "Skill C"), seed=0):
    """A random unassigned EmployeeSchedule for demos and tests.

    Each employee has some of the `skills` and a few unavailable and desired days; each shift needs one skill.
    """
    rng = random.Random(seed)
    emps = []
    for e in range(employees):
        subset = {s for s in skills if rng.random() < 0.6} or {rng.choice(skills)}
        emps.append(
            Employee(
                name=f"Employee {e}",
                skills=subset,
                unavailable_dates={d for d in range(days) if rng.random() < 0.1},
                desired_dates={d for d in range(days) if rng.random() < 0.15},
            )
        )
    shifts = []
    sid = 0
    for d in range(days):
        for k in range(shifts_per_day):
            start = minutes(d, 7 if k % 2 == 0 else 15, 0)
            shifts.append(Shift(f"Shift {sid}", start, start + 8 * 60, "Location A", skills[sid % len(skills)]))
            sid += 1
    return EmployeeSchedule(emps, shifts)


def summary(schedule):
    """The score and the number of shifts per employee, as text."""
    load = [0] * len(schedule.employees)
    for shift in schedule.shifts:
        if shift.employee_index >= 0:
            load[shift.employee_index] += 1
    lines = [f"score: {schedule.score}  feasible: {schedule.score.is_feasible()}"]
    for emp, n in zip(schedule.employees, load):
        lines.append(f"  {emp.name}: {n} shifts")
    return "\n".join(lines)


def to_dataframe(schedule):
    """The roster as a pandas DataFrame, one row per shift."""
    try:
        import pandas as pd
    except ImportError as exc:  # pragma: no cover
        raise ImportError("to_dataframe needs pandas: pip install pandas") from exc

    employees = schedule.employees
    rows = [
        {
            "shift": s.id,
            "start_min": s.start,
            "end_min": s.end,
            "day": s.start // 1440,
            "skill": s.required_skill,
            "employee": employees[s.employee_index].name if s.employee_index >= 0 else None,
        }
        for s in schedule.shifts
    ]
    return pd.DataFrame(rows)
