"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru import bed_allocation
from optimaru.bed_allocation import constraint_costs, disruption, solve
from optimaru.bed_allocation.constraints import DisruptionCost, get_constraints
from optimaru.bed_allocation.demo import generate_demo_data

from .._settings import step_limited


def _moved(plan, earlier):
    beds = {stay.id: stay.bed_id for stay in earlier.stays if stay.bed_id is not None}
    return sorted(stay.id for stay in plan.stays if stay.id in beds and stay.bed_id != beds[stay.id])


def _without_last_stay():
    plan = generate_demo_data()
    plan.stays = plan.stays[:-1]
    return plan


def test_the_report_counts_the_stays_that_left_their_bed():
    reference = solve(generate_demo_data(), config=step_limited(bed_allocation, 200_000), random_seed=1)
    assert disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    placed = [stay for stay in changed.stays if stay.bed_id is not None]
    first = placed[0]
    second = next(stay for stay in placed if stay.bed_id != first.bed_id)
    third = next(stay for stay in placed[1:] if stay is not second)
    left = {first.bed_id: 1, second.bed_id: 1}
    left[third.bed_id] = left.get(third.bed_id, 0) + 1
    first.bed_id, second.bed_id = second.bed_id, first.bed_id
    third.bed_id = None  # now without a bed: it left its bed too
    report = disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 3
    assert report.by_unit == left  # keyed by the bed id the stays left


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_beds_of_a_grown_plan(as_dict):
    reference = solve(_without_last_stay(), config=step_limited(bed_allocation, 200_000), random_seed=1)
    grown = generate_demo_data()  # one stay more: it never counts
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve(grown, config=step_limited(bed_allocation, 200_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert disruption(kept, reference).changed == 0


def test_a_stay_without_a_bed_in_a_compiled_reference_never_counts():
    solved = solve(generate_demo_data(), config=step_limited(bed_allocation, 200_000), random_seed=1)
    plan, reference = solved.to_core(), solved.to_core()
    assert plan.stays[0].bed >= 0
    reference.stays[0].bed = len(reference.beds)  # "no bed" as the engine writes it

    def cost(now, earlier):
        return constraint_costs(now, constraints=[DisruptionCost(reference=earlier)])["disruption_cost"]["costs"]

    assert sum(cost(plan, reference)) == 0  # it got a bed: nothing was taken from it
    assert sum(cost(reference, plan)) == 1  # it lost its bed
