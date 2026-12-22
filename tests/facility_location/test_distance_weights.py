"""Consumer distance weights and a given distance matrix."""

import pytest
from pydantic import ValidationError

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import (
    DistanceFromFacilityCost,
    FacilityCapacityCost,
    FacilitySetupCost,
)
from optimaru.facility_location.models import FacilityLocationProblemModel

# Two facilities 1 degree apart; a small consumer next to F0, a big one next to F1. One facility
# must close (setup costs dominate unless distance is weighted), and which one depends on who is
# heavier.
_FACILITIES = [
    {"id": "F0", "location": {"latitude": 0.0, "longitude": 0.0}, "setup_cost": 1_000_000, "capacity": 100},
    {"id": "F1", "location": {"latitude": 1.0, "longitude": 0.0}, "setup_cost": 1_000_000, "capacity": 100},
]


def _model(small_weight=1.0, big_weight=1.0, **extra):
    return FacilityLocationProblemModel.model_validate(
        {
            "facilities": _FACILITIES,
            "consumers": [
                {
                    "id": "small",
                    "location": {"latitude": 0.1, "longitude": 0.0},
                    "demand": 1,
                    "distance_weight": small_weight,
                },
                {
                    "id": "big",
                    "location": {"latitude": 0.9, "longitude": 0.0},
                    "demand": 1,
                    "distance_weight": big_weight,
                },
            ],
            **extra,
        }
    )


def _open(model):
    solved = fl.solve(model, time_limit_seconds=1.0, random_seed=1)
    return {solved.facilities[c.facility].id for c in solved.consumers}


def test_weights_pick_the_facility_near_the_heavy_consumer():
    # Unweighted, 0.8 deg (88,800 m x 6) is cheaper than a second setup (1M x 2): one facility,
    # either. Weighted, the heavy consumer pulls everything to its side.
    assert _open(_model(small_weight=1.0, big_weight=1.0)) in ({"F0"}, {"F1"})
    assert _open(_model(small_weight=0.01, big_weight=1.0)) == {"F1"}
    assert _open(_model(small_weight=1.0, big_weight=0.01)) == {"F0"}


def test_the_default_weight_scores_as_before():
    plain = fl.FacilityLocationProblem(
        [fl.Facility("F0", fl.Location(0.0, 0.0), 10, 5)], [fl.Consumer("C0", fl.Location(0.25, 0.0), 1)]
    )
    plain.set_assignment([0])
    assert plain.consumers[0].distance_weight == 1.0
    assert fl.calculate_score(plain).soft == -(2 * 10 + 6 * 27750)
    weighted = fl.FacilityLocationProblem(
        [fl.Facility("F0", fl.Location(0.0, 0.0), 10, 5)],
        [fl.Consumer("C0", fl.Location(0.25, 0.0), 1, distance_weight=2.0)],
    )
    weighted.set_assignment([0])
    assert fl.calculate_score(weighted).soft == -(2 * 10 + 6 * 55500)
    assert weighted.total_distance_meters() == 27750


def test_a_given_matrix_replaces_the_euclidean_distance():
    # The matrix says F0 is far from both consumers: everything goes to F1.
    model = _model(distances=[[500_000, 1_000], [500_000, 1_000]])
    assert _open(model) == {"F1"}
    core = model.to_core()
    core.set_assignment([1, 1])
    assert core.total_distance_meters() == 2_000
    assert fl.calculate_score(core).soft == -(2 * 1_000_000 + 6 * 2_000)


def test_the_assembly_scores_weights_like_the_full_recompute():
    core = _model(small_weight=2.75, big_weight=0.5, distances=[[1001, 7], [3, 999]]).to_core()
    core.set_assignment([0, 1])
    picks = [FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost()]
    distance = fl.constraint_costs(core, picks)["distance_from_facility_cost"]["costs"]
    assert distance == [2753.0, 500.0]  # llround(1001 x 2.75), llround(999 x 0.5)
    assert fl.calculate_score(core).soft == -(2 * 2_000_000 + 6 * sum(distance))


@pytest.mark.parametrize(
    ("distances", "message"),
    [
        ([[1, 2]], "one per consumer"),
        ([[1, 2], [3]], "one per facility"),
        ([[1, 2], [3, -4]], "greater than or equal|outside"),
    ],
)
def test_a_wrong_matrix_is_refused(distances, message):
    with pytest.raises(ValidationError, match=message):
        _model(distances=distances)
    core = _model().to_core()
    core.distances = distances
    with pytest.raises(ValueError):
        fl.calculate_score(core)


def test_a_negative_weight_is_refused():
    with pytest.raises(ValidationError):
        _model(small_weight=-1.0)
    core = _model().to_core()
    consumers = core.consumers
    consumers[0].distance_weight = -1.0
    core.consumers = consumers
    with pytest.raises(ValueError, match="distance_weight"):
        fl.calculate_score(core)


def test_models_round_trip_and_seed_keeps_the_fields():
    model = _model(small_weight=2.5, distances=[[10, 20], [30, 40]])
    again = FacilityLocationProblemModel.from_core(model.to_core())
    assert again.consumers[0].distance_weight == 2.5
    assert again.distances == [[10, 20], [30, 40]]
    assert FacilityLocationProblemModel.model_validate_json(again.model_dump_json()) == again
    solved = fl.solve(model, time_limit_seconds=0.2, random_seed=3)
    seeded = fl.with_initial_solution(model, solved)
    assert seeded.consumers[0].distance_weight == 2.5
    assert seeded.distances == model.distances
    assert [c.facility for c in seeded.consumers] == [c.facility for c in solved.consumers]


def test_a_wrong_matrix_is_refused_before_any_score():
    core = _model().to_core()
    core.distances = [[1]]
    with pytest.raises(ValueError, match="one per consumer"):
        core.total_distance_meters()


def test_inputs_changed_after_a_score_are_used():
    core = _model().to_core()
    core.set_assignment([1, 1])
    before = fl.calculate_score(core).soft
    core.distances = [[5, 10], [5, 20]]
    assert fl.calculate_score(core).soft == -(2 * 1_000_000 + 6 * 30)
    assert core.total_distance_meters() == 30
    consumers = core.consumers
    consumers[1].distance_weight = 3.0
    core.consumers = consumers
    assert fl.calculate_score(core).soft == -(2 * 1_000_000 + 6 * (10 + 60))
    core.distances = [[1, 2]]  # wrong shape after a score: refused, not read
    with pytest.raises(ValueError):
        fl.calculate_score(core)
    core.distances = []
    consumers[1].distance_weight = 1.0
    core.consumers = consumers
    assert fl.calculate_score(core).soft == before


def test_a_weight_of_zero_ignores_the_distance():
    core = _model(small_weight=0.0, big_weight=0.0).to_core()
    core.set_assignment([1, 1])
    assert fl.calculate_score(core).soft == -(2 * 1_000_000)


def test_magnitudes_that_lose_exactness_are_refused():
    with pytest.raises(ValueError, match="2\\^53"):
        fl.calculate_score(_model(big_weight=1e12).to_core())  # 88,800 m x 1e12 > 2^53
    with pytest.raises(ValueError, match="2\\^53"):
        # Each cell fits, their sum does not.
        fl.calculate_score(_model(distances=[[2**52, 0], [2**52 + 4096, 0]]).to_core())
    with pytest.raises(ValidationError):
        _model(distances=[[2**53 + 1, 0], [0, 0]])
    with pytest.raises(ValidationError):
        _model(distances=[[2**70, 0], [0, 0]])  # a ValueError, not the binding's TypeError


def test_a_weight_written_in_place_after_a_score_is_used():
    core = _model().to_core()
    core.set_assignment([1, 1])
    fl.calculate_score(core)
    core.distances = [[5, 10], [5, 20]]
    core.consumers[1].distance_weight = 3.0
    assert fl.calculate_score(core).soft == -(2 * 1_000_000 + 6 * (10 + 60))
