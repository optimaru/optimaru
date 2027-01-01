"""Made-up rosters. The same arguments always give the same one.

`generate_demo_data` is a small request: numbered workers, lettered locations and skills, three eight-hour shift
codes. `make_random_roster` is an engine object with random skills and days.
"""

import random
from collections import Counter

from ._core import Employee, EmployeeSchedule, Shift, minutes
from .constraints import MaxConsecutiveDaysCost, MaxWeeklyMinutesCost, ShiftCoverageCost, UnassignedShiftsCost
from .models import (
    ScheduleRequest,
    SchedulingInput,
    ShiftModel,
    SolverSettings,
    WorkerModel,
    default_constraints,
)

__all__ = ["generate_demo_data", "make_random_roster"]

SKILLS = ("Skill A", "Skill B", "Skill C")
START_HOURS = {"Night": 0, "Morning": 8, "Evening": 16}
SHIFT_MINUTES = 8 * 60

# (shift code, location, required skill), repeated until the day's demand is met.
DAILY_DEMAND = (
    ("Morning", "Location A", "Skill A"),
    ("Evening", "Location A", "Skill A"),
    ("Morning", "Location B", "Skill B"),
    ("Evening", "Location B", "Skill B"),
    ("Night", "Location A", "Skill C"),
)


def _worker(index: int, days: int, rng: random.Random, unavailable_on: Counter, max_unavailable: int) -> WorkerModel:
    # Everyone has two of the three skills, so every skill has spare holders; a few workers have all three.
    skills = [skill for position, skill in enumerate(SKILLS) if position != (index + 1) % len(SKILLS)]
    if rng.random() < 0.25:
        skills = list(SKILLS)

    shuffled = rng.sample(range(days), days)
    unavailable = [day for day in shuffled[:2] if unavailable_on[day] < max_unavailable]
    unavailable_on.update(unavailable)
    return WorkerModel(
        id=f"Worker {index + 1:02d}",
        skills=skills,
        unavailable_dates=sorted(unavailable),
        undesired_dates=sorted(shuffled[2:4]),
        desired_dates=sorted(shuffled[4:6]),
    )


def _shifts(day: int, count: int) -> list[ShiftModel]:
    shifts = []
    seen: Counter = Counter()
    for position in range(count):
        code, location, skill = DAILY_DEMAND[position % len(DAILY_DEMAND)]
        seen[code, location] += 1
        start = minutes(day, START_HOURS[code])
        shifts.append(
            ShiftModel(
                id=f"Day {day + 1:02d} {code} {location} {seen[code, location]}",
                start=start,
                end=start + SHIFT_MINUTES,
                location=location,
                required_skill=skill,
            )
        )
    return shifts


def generate_demo_data(seed: int = 7, workers: int = 12, days: int = 14) -> ScheduleRequest:
    """A `ScheduleRequest` for `workers` people over `days` days, nothing assigned.

    Half as many shifts as workers per day, with skills and days drawn from `seed`. The constraints are the
    defaults, no open shift, caps on consecutive days and weekly hours, and softly a Skill A holder at every
    location each day. Solves to hard 0 at the default size.
    """
    if workers < 1 or days < 1:
        raise ValueError(f"workers and days must be positive, got workers={workers}, days={days}")
    rng = random.Random(seed)
    unavailable_on: Counter = Counter()
    max_unavailable = max(1, workers // 4)
    return ScheduleRequest(
        name="Demo roster",
        time_limit_seconds=5.0,
        settings=SolverSettings(random_seed=seed),
        model_input=SchedulingInput(
            workers=[_worker(index, days, rng, unavailable_on, max_unavailable) for index in range(workers)],
            shifts=[shift for day in range(days) for shift in _shifts(day, max(1, workers // 2))],
            constraints=[
                *default_constraints(),
                UnassignedShiftsCost(),
                MaxConsecutiveDaysCost(value=6),
                MaxWeeklyMinutesCost(minutes=40 * 60),
                ShiftCoverageCost(worker_skill="Skill A", min_count=1, weight=100.0),
            ],
        ),
    )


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
