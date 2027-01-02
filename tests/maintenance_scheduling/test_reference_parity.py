"""The engine against `reference_maintenance_scheduling`, an independent Python scorer, on random schedules."""

import random

import pytest

import optimaru.maintenance_scheduling as mnt

from .._reference import check_reference
from . import reference_maintenance_scheduling as ref

MONDAY = 18659  # 2021-02-01


@pytest.mark.parametrize("row", mnt.constraint_info(), ids=lambda row: row.name)
def test_a_constraint_has_a_reference(row):
    check_reference(row, ref.WEIGHTS)


@pytest.mark.parametrize("seed", range(40))
def test_random_schedules_match_the_reference(seed):
    """With jobs over weekends, jobs of no length, repeated tags and jobs without a place."""
    rng = random.Random(seed)
    crews = [mnt.Crew(str(c), f"Crew {c}") for c in range(rng.randint(1, 3))]
    jobs = [
        {
            "duration": rng.randint(0, 10),
            "tags": rng.choices("abc", k=rng.randint(0, 3)),
            "min_start": rng.choice([None, MONDAY + rng.randint(0, 20)]),
            "max_end": rng.choice([None, MONDAY + rng.randint(5, 30)]),
            "ideal_end": rng.choice([None, MONDAY + rng.randint(5, 30)]),
        }
        for _ in range(rng.randint(1, 12))
    ]
    schedule = mnt.MaintenanceSchedule(
        MONDAY,
        MONDAY + 21,
        crews,
        [
            mnt.Job(
                str(i),
                f"Job {i}",
                job["duration"],
                min_start_date=job["min_start"],
                max_end_date=job["max_end"],
                ideal_end_date=job["ideal_end"],
                tags=job["tags"],
            )
            for i, job in enumerate(jobs)
        ],
    )
    starts = [day for day in range(MONDAY, MONDAY + 21) if not ref.is_weekend(day)]
    assert schedule.start_dates() == starts
    cells = []
    for job in jobs:
        date, job["crew"] = rng.randrange(len(starts)), rng.randrange(len(crews))
        job["start"] = starts[date]
        cells.append(schedule.crew_date_of(date, job["crew"]) if rng.random() < 0.9 else -1)
    schedule.set_assignment(cells)

    expected = ref.constraint_costs([job for job, cell in zip(jobs, cells, strict=True) if cell >= 0])
    raw = mnt.constraint_costs(schedule)
    assert {name: sum(raw[name]["costs"]) for name in expected} == expected
    score = mnt.calculate_score(schedule)
    assert (score.hard, score.soft) == tuple(
        -sum(cost * ref.WEIGHTS[name][level] for name, cost in expected.items()) for level in (0, 1)
    )
