"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.project_job_scheduling as pjs
from optimaru.project_job_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.project_job_scheduling.demo import generate_demo_data

from .._settings import step_limited


def _decisions(schedule):
    return {a.id: (a.execution_mode_id, a.delay) for a in schedule.allocations}


def _moved(plan, earlier):
    before = {key: value for key, value in _decisions(earlier).items() if value[0] is not None}
    return sorted(key for key, value in _decisions(plan).items() if key in before and value != before[key])


@pytest.fixture(scope="module")
def reference():
    return pjs.solve(generate_demo_data(), config=step_limited(pjs, 10_000), random_seed=1)


def test_the_report_counts_the_allocations_whose_mode_or_delay_changed(reference):
    assert pjs.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    standard = {job.id for job in changed.jobs if job.job_type == "STANDARD"}
    first, second = [a for a in changed.allocations if a.job_id in standard][:2]
    first.delay += 1
    second.delay += 2
    report = pjs.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert sum(report.by_unit.values()) == 2


def test_a_heavy_disruption_cost_keeps_the_reference(reference):
    picks = [*get_constraints(), DisruptionCost(reference=reference, weight=1000)]
    kept = pjs.solve(generate_demo_data(), config=step_limited(pjs, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert pjs.disruption(kept, reference).changed == 0


def test_an_allocation_a_dict_reference_leaves_out_is_new_and_never_counts(reference):
    given = reference.model_dump(mode="json")
    standard = {job.id for job in reference.jobs if job.job_type == "STANDARD"}
    dropped = next(a["id"] for a in given["allocations"] if a["job_id"] in standard)
    given["allocations"] = [a for a in given["allocations"] if a["id"] != dropped]
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = pjs.solve(generate_demo_data(), config=step_limited(pjs, 10_000), random_seed=2, constraints=picks)
    assert set(_moved(kept, reference)) <= {dropped}
    assert pjs.disruption(kept, given).changed == 0
