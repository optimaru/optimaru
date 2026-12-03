"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import random

import pytest

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import DisruptionCost, get_constraints
from optimaru.facility_location.models import (
    ConsumerModel,
    FacilityLocationProblemModel,
    FacilityModel,
    LocationModel,
)


def _problem(facility_count=6, consumer_count=16):
    rng = random.Random(0)

    def location():
        return LocationModel(latitude=rng.uniform(51.44, 51.56), longitude=rng.uniform(-0.16, -0.01))

    return FacilityLocationProblemModel(
        facilities=[
            FacilityModel(id=f"f{i}", location=location(), setup_cost=rng.randint(1000, 5000), capacity=200)
            for i in range(facility_count)
        ],
        consumers=[ConsumerModel(id=f"c{i}", location=location(), demand=10) for i in range(consumer_count)],
    )


def _moved(plan, earlier):
    facilities = {consumer.id: consumer.facility for consumer in earlier.consumers if consumer.facility >= 0}
    return sorted(c.id for c in plan.consumers if c.id in facilities and c.facility != facilities[c.id])


def test_the_report_counts_the_consumers_that_left_their_facility():
    reference = fl.solve(_problem(), time_limit_seconds=0.2, random_seed=1)
    assert fl.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first = changed.consumers[0]
    second = next(consumer for consumer in changed.consumers if consumer.facility != first.facility)
    third = next(consumer for consumer in changed.consumers[1:] if consumer is not second)
    left = {}
    for consumer in (first, second, third):
        facility = reference.facilities[consumer.facility].id
        left[facility] = left.get(facility, 0) + 1
    first.facility, second.facility = second.facility, first.facility
    third.facility = -1  # unassigned: it left its facility too
    report = fl.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 3
    assert report.by_unit == left  # keyed by the facility id the consumers left


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_facilities_of_a_grown_problem(as_dict):
    reference = fl.solve(_problem(consumer_count=15), time_limit_seconds=0.2, random_seed=1)
    grown = _problem()  # the same facilities and consumers, and one consumer more
    assert [c.id for c in grown.consumers[:15]] == [c.id for c in reference.consumers]
    given = reference.model_dump(mode="json") if as_dict else reference
    # Each consumer costs 1 on the soft level, where distances are meters: a weight in those units.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=10**7)]
    kept = fl.solve(grown, time_limit_seconds=0.3, random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert fl.disruption(kept, reference).changed == 0
