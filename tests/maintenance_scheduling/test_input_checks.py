"""Jobs with no crew or no working day to go to, and fields assigned after a score."""

from datetime import date

import pytest

import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import get_constraints
from optimaru.maintenance_scheduling.models import CrewModel, JobModel, MaintenanceScheduleModel

MONDAY, FRIDAY, SATURDAY = date(2026, 1, 5), date(2026, 1, 9), date(2026, 1, 10)
CREW = [CrewModel(id="c", name="Crew")]
JOBS = [JobModel(id="j", name="Job", duration_in_days=1)]


@pytest.mark.parametrize(
    "fields",
    [
        {"from_date": MONDAY, "to_date": FRIDAY, "crews": []},
        {"from_date": SATURDAY, "to_date": date(2026, 1, 12), "crews": CREW},  # a weekend
        {"from_date": FRIDAY, "to_date": MONDAY, "crews": CREW},  # ends before it starts
    ],
)
def test_jobs_with_nowhere_to_go_are_refused(fields):
    """They used to come back unassigned under a perfect (0, 0) score: unassigned jobs cost nothing."""
    model = MaintenanceScheduleModel(jobs=JOBS, **fields)
    for constraints in (None, get_constraints()):
        with pytest.raises(ValueError, match="jobs but no crew or no working day"):
            mnt.solve(model, time_limit_seconds=0.05, constraints=constraints)
        with pytest.raises(ValueError, match="jobs but no crew or no working day"):
            mnt.solve(model.to_core(), time_limit_seconds=0.05, constraints=constraints)


def test_no_jobs_is_still_an_empty_solve():
    solved = mnt.solve(MaintenanceScheduleModel(from_date=MONDAY, to_date=FRIDAY, crews=[], jobs=[]))
    assert (solved.score_hard, solved.score_soft) == (0, 0.0)


def test_a_field_assigned_after_a_score_is_prepared_again():
    core = MaintenanceScheduleModel(from_date=MONDAY, to_date=FRIDAY, crews=CREW, jobs=JOBS).to_core()
    mnt.calculate_score(core)
    assert core.start_dates() == [20458, 20459, 20460, 20461]
    core.to_date = core.to_date + 3  # the Friday too
    assert core.start_dates() == [20458, 20459, 20460, 20461, 20462]
    core.jobs = [mnt.Job("long", "Long", 30)]  # longer than the end-date table of the first score
    solved = mnt.solve(core, time_limit_seconds=0.1, random_seed=1)
    assert solved.jobs[0].crew_date >= 0
