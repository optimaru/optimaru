"""Facility location's one parameter that acts only through a cost: a consumer's `distance_weight`."""

import pytest

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import DistanceFromFacilityCost, FacilityCapacityCost
from optimaru.facility_location.models import FacilityLocationProblemModel, parameter_uses


def _model(**consumer):
    return FacilityLocationProblemModel.model_validate(
        {
            "facilities": [
                {"id": "F0", "location": {"latitude": 51.5, "longitude": -0.1}, "setup_cost": 500, "capacity": 20},
                {"id": "F1", "location": {"latitude": 51.4, "longitude": -0.0}, "setup_cost": 300, "capacity": 20},
            ],
            "consumers": [{"id": "C0", "location": {"latitude": 51.52, "longitude": -0.12}, "demand": 5, **consumer}],
        }
    )


def test_a_default_model_needs_no_cost():
    model = _model()
    assert parameter_uses(model) == []
    fl.solve(model, time_limit_seconds=0, constraints=[FacilityCapacityCost()])


def test_a_distance_weight_needs_the_distance_cost():
    model = _model(distance_weight=3.0)
    (use,) = parameter_uses(model)
    assert (use.where, use.field, use.default, use.costs) == (
        "consumer C0",
        "distance_weight",
        1.0,
        ("distance_from_facility_cost",),
    )
    with pytest.raises(ValueError, match="distance_weight"):
        fl.solve(model, time_limit_seconds=0, constraints=[FacilityCapacityCost()])
    fl.solve(model, time_limit_seconds=0, constraints=[FacilityCapacityCost(), DistanceFromFacilityCost(weight=0)])
    fl.solve(model, time_limit_seconds=0)  # the defaults hold the distance cost
