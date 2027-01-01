"""A soft constraint without a field in `st.ObjectiveWeights`, as a new one is before it joins the default set
(docs/extending.md, step 5). With ``constraints=`` it has its own weight, without them its default weight, which
``weights`` cannot change.

The tests hide the field of `non_preferred_period_cost` from the Python side.
"""

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling import _selection
from optimaru.school_timetabling.constraints import NonPreferredPeriodCost, default_weights, get_constraints
from optimaru.school_timetabling.models import ObjectiveWeightsModel, SolveConfig

from .conftest import DEMO_STEPS, solve_dict

HIDDEN = "non_preferred_period_cost"


@pytest.fixture
def without_field(monkeypatch):
    fields = _selection._WEIGHT_FIELDS - {HIDDEN}
    monkeypatch.setattr(_selection, "_WEIGHT_FIELDS", fields)


def _weighted(result, weights):
    return sum(weights[name] * count for name, count in result["penalties"].items())


def test_a_constraint_with_a_field_reads_it():
    assert _selection._WEIGHT_FIELDS <= set(default_weights())
    assert {"teacher_gap_cost", HIDDEN} <= _selection._WEIGHT_FIELDS
    custom = st.ObjectiveWeights(teacher_gap_cost=7, non_preferred_period_cost=4)
    weights = _selection.soft_weights(custom)
    assert (weights["teacher_gap_cost"], weights[HIDDEN]) == (7, 4)


def test_a_constraint_without_a_field_takes_its_default(without_field):
    custom = st.ObjectiveWeights(teacher_gap_cost=7, non_preferred_period_cost=4)
    weights = _selection.soft_weights(custom)
    assert weights[HIDDEN] == default_weights()[HIDDEN]  # not the field's 4: there is no such field
    assert weights["teacher_gap_cost"] == 7  # a constraint with a field keeps it
    assert list(weights) == list(default_weights())


def test_a_selection_maps_names_and_refuses_unknown_ones():
    weights = _selection.soft_weights({"teacher_gap_cost": 2, HIDDEN: 9})
    assert weights == dict.fromkeys(default_weights(), 0.0) | {"teacher_gap_cost": 2.0, HIDDEN: 9.0}
    with pytest.raises(ValueError, match="unknown soft weight"):
        _selection.soft_weights({"teacher_gap": 1})  # a misspelt name is not taken for a missing field


def test_a_solve_with_and_without_constraints_goes_without_the_field(problem, without_field):
    # With constraints=, the pick's weight counts.
    picks = [*[spec for spec in get_constraints() if spec.name != HIDDEN], NonPreferredPeriodCost(weight=4)]
    result = solve_dict(problem, solver_parameters=DEMO_STEPS, random_seed=3, constraints=picks)
    assert result["status"] == "FEASIBLE"
    assert result["objective_value"] == _weighted(result, dict(default_weights(), **{HIDDEN: 4}))
    # Without them, the default weight.
    result = solve_dict(problem, solver_parameters=DEMO_STEPS, random_seed=3)
    assert result["status"] == "FEASIBLE"
    assert result["objective_value"] == _weighted(result, default_weights())


def test_a_weight_that_cannot_be_applied_raises(problem, without_field):
    # A full default dict is accepted.
    result = solve_dict(problem, solver_parameters=DEMO_STEPS, random_seed=3, weights=default_weights())
    assert result["lessons"]
    with pytest.raises(ValueError, match="cannot be reweighted here"):
        solve_dict(problem, time_limit_seconds=0.1, weights={HIDDEN: 3})


def test_the_pydantic_config_follows_the_same_rule(without_field):
    """`cost.weights` of SolveConfig: dropped at the default, refused at any other value."""
    assert SolveConfig().to_core().cost.weights == st.ObjectiveWeights()
    assert (
        SolveConfig(cost={"weights": ObjectiveWeightsModel(teacher_gap_cost=2.5)})
        .to_core()
        .cost.weights.teacher_gap_cost
        == 2.5
    )
    with pytest.raises(ValueError, match="cannot be reweighted here"):
        SolveConfig(cost={"weights": ObjectiveWeightsModel(**{HIDDEN: 8})}).to_core()


@pytest.mark.parametrize(
    ("bad", "error", "match"),
    [
        (True, TypeError, "weight must be a number"),
        (float("nan"), ValueError, "weight must be finite and >= 0"),
        (-1, ValueError, "weight must be finite and >= 0"),
    ],
)
def test_a_weight_without_a_field_is_checked_like_any_weight(without_field, bad, error, match):
    """The usual error, and not "cannot be reweighted here"."""
    with pytest.raises(error, match=match):
        _selection.default_solve_weights({HIDDEN: bad})
