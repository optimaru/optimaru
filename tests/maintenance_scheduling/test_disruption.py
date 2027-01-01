"""Minimal-disruption replanning with `DisruptionCost` and `disruption()`."""

import pytest

import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.maintenance_scheduling.models import JobModel, MaintenanceScheduleModel

from .._settings import step_limited


def _problem():
    return MaintenanceScheduleModel.from_core(mnt.generate_demo_data("SMALL"))


def _grown():
    """The demo with one more job, which is new and never counts."""
    problem = _problem()
    problem.jobs.append(JobModel(id="new-job", name="New job", duration_in_days=1))
    return problem


def _plan(model):
    return {job.id: (job.crew_id, job.start_date) for job in model.jobs}


def _moved(plan, earlier):
    now, before = _plan(plan), _plan(earlier)
    return sorted(job for job, cell in before.items() if cell[0] is not None and now.get(job) != cell)


def test_the_report_counts_the_jobs_that_moved_cell():
    reference = mnt.solve(_problem(), config=step_limited(mnt, 10_000), random_seed=1)
    assert mnt.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first, second = changed.jobs[0], changed.jobs[1]
    left = (first.start_date, first.crew_id)
    first.crew_id, first.start_date = None, None  # unassigned: counts
    second.crew_id = next(crew.id for crew in changed.crews if crew.id != second.crew_id)  # another crew: counts
    report = mnt.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit[left] >= 1
    assert sum(report.by_unit.values()) == 2


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_cells_of_a_grown_problem(as_dict):
    reference = mnt.solve(_problem(), config=step_limited(mnt, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    # Hard, because a soft weight of 1000 does not outweigh this use case's other costs on a solve from scratch.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = mnt.solve(_grown(), config=step_limited(mnt, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert mnt.disruption(kept, reference).changed == 0
