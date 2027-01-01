"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.box_sizing as bs
from optimaru.box_sizing.constraints import DisruptionCost, get_constraints

from .._settings import step_limited


def _problem(parcel_count=20):
    return bs.generate_demo_data(parcel_count=parcel_count)


def _moved(plan, earlier):
    boxes = {parcel.id: parcel.box for parcel in earlier.parcels if parcel.box is not None}
    return sorted(parcel.id for parcel in plan.parcels if parcel.id in boxes and parcel.box != boxes[parcel.id])


def test_the_report_counts_the_parcels_that_left_their_box():
    reference = bs.solve(_problem(), config=step_limited(bs, 10_000), random_seed=1)
    assert bs.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first = changed.parcels[0]
    second = next(parcel for parcel in changed.parcels if parcel.box != first.box)
    third = next(parcel for parcel in changed.parcels[1:] if parcel is not second)
    left = {first.box: 1, second.box: 1}
    left[third.box] = left.get(third.box, 0) + 1
    first.box, second.box = second.box, first.box
    third.box = None  # in no box now: it left its box too
    report = bs.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 3
    assert report.by_unit == left  # keyed by the box id the parcels left


def test_a_parcel_counts_once_whatever_its_quantity(nested):
    reference = bs.solve(nested(), time_limit_seconds=0)
    assert {parcel.id: parcel.box for parcel in reference.parcels} == {"small": "S", "medium": "M", "large": "L"}
    changed = reference.model_copy(deep=True)
    changed.parcels[0].box = "L"  # the small parcels, quantity 10
    assert bs.disruption(changed, reference) == (1, {"S": 1}, None)


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_boxes_of_a_grown_problem(as_dict):
    smaller = _problem()
    smaller.parcels = smaller.parcels[:-1]
    reference = bs.solve(smaller, config=step_limited(bs, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=10**9)]
    kept = bs.solve(_problem(), config=step_limited(bs, 10_000), random_seed=2, constraints=picks)  # one parcel more
    assert _moved(kept, reference) == []
    assert bs.disruption(kept, reference).changed == 0
