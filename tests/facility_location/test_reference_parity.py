"""The engine against `reference_facility_location`, an independent Python scorer, on random assignments."""

import random

import pytest

import optimaru.facility_location as fl

from .._reference import check_reference
from . import reference_facility_location as ref


@pytest.mark.parametrize("row", fl.constraint_info(), ids=lambda row: row.name)
def test_a_constraint_has_a_reference(row):
    check_reference(row, ref.WEIGHTS)


@pytest.mark.parametrize("seed", range(40))
def test_random_assignments_match_the_reference(seed):
    """With distance weights, unassigned consumers, and a given distance matrix on every other seed."""
    rng = random.Random(seed)

    def place():
        return rng.uniform(51.4, 51.6), rng.uniform(-0.2, 0.0)

    facilities = [(place(), rng.randint(0, 80_000), rng.randint(0, 60)) for _ in range(rng.randint(1, 6))]
    consumers = [
        (place(), rng.randint(0, 20), rng.choice([0.0, 1.0, 2.5]), rng.randrange(-1, len(facilities)))
        for _ in range(rng.randint(1, 20))
    ]
    distances = [[rng.randint(0, 200_000) for _ in facilities] for _ in consumers] if seed % 2 else []
    problem = fl.FacilityLocationProblem(
        [fl.Facility(str(i), fl.Location(*at), cost, room) for i, (at, cost, room) in enumerate(facilities)],
        [
            fl.Consumer(str(i), fl.Location(*at), demand, distance_weight=weight)
            for i, (at, demand, weight, _) in enumerate(consumers)
        ],
        distances=distances,
    )
    problem.set_assignment([consumer[3] for consumer in consumers])

    expected = ref.constraint_costs(facilities, consumers, distances)
    raw = fl.constraint_costs(problem)
    assert {name: sum(raw[name]["costs"]) for name in expected} == expected
    score = fl.calculate_score(problem)
    assert (score.hard, score.soft) == tuple(
        -sum(cost * ref.WEIGHTS[name][level] for name, cost in expected.items()) for level in (0, 1)
    )
