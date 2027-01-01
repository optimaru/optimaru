"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import DisruptionCost, get_constraints
from optimaru.food_packaging.models import PackagingScheduleModel

from .._settings import step_limited


def _problem():
    return PackagingScheduleModel.from_core(fp.generate_demo_data(line_count=2, job_count=8))


def _grown():
    """The demo with a copy of its first job, which is new and never counts."""
    problem = _problem()
    problem.jobs.append(problem.jobs[0].model_copy(update={"id": "new-job", "name": "New job"}))
    return problem


def _lines(model):
    return {job_id: line.id for line in model.lines for job_id in line.job_ids}


def _moved(plan, earlier):
    now = _lines(plan)
    return sorted(job_id for job_id, line in _lines(earlier).items() if now.get(job_id) != line)


def test_the_report_counts_the_jobs_that_left_their_line():
    reference = fp.solve(_problem(), config=step_limited(fp, 10_000), random_seed=1)
    assert fp.disruption(reference, reference) == (0, {}, 0)
    changed = reference.model_copy(deep=True)
    full = next(line for line in changed.lines if len(line.job_ids) >= 2)
    other = next(line for line in changed.lines if line is not full)
    dropped, moved = full.job_ids.pop(), full.job_ids.pop()
    other.job_ids.append(moved)
    report = fp.disruption(changed, reference)
    assert dropped not in _lines(changed)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit == {full.id: 2}
    assert report.reordered >= 1  # the moved job follows another job now


def test_reordering_within_a_line_counts_only_as_reordered():
    reference = fp.solve(_problem(), config=step_limited(fp, 10_000), random_seed=1)
    changed = reference.model_copy(deep=True)
    full = next(line for line in changed.lines if len(line.job_ids) >= 2)
    full.job_ids.reverse()
    report = fp.disruption(changed, reference)
    assert (report.changed, report.by_unit) == (0, {})
    assert report.reordered >= 1


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_lines_of_a_grown_problem(as_dict):
    reference = fp.solve(_problem(), config=step_limited(fp, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    # Hard, because a soft weight of 1000 does not outweigh this use case's other costs on a solve from scratch.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = fp.solve(_grown(), config=step_limited(fp, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert fp.disruption(kept, reference).changed == 0
