"""optimaru.modeling: the small value types and the shape accessors of the models."""

import pytest

from optimaru import modeling
from optimaru.modeling import AssignmentModel, Constraint, ListModel, Score


def test_a_score_prints_its_three_levels():
    assert str(Score(-2, -1.5, 3.0)) == "-2hard/-1.5medium/3soft"
    assert str(Score(0, 0.0, -0.25)) == "0hard/0medium/-0.25soft"


@pytest.mark.parametrize(
    ("risk", "expected"),
    [
        (modeling.expected(), 2.5),
        (modeling.worst_case(), 4.0),
        (modeling.quantile(0.5), 2.0),
        (modeling.cvar(0.5), 3.5),
    ],
)
def test_a_risk_measure_called_on_totals_is_its_risk_value(risk, expected):
    totals = [1.0, 2.0, 3.0, 4.0]
    assert risk(totals) == pytest.approx(expected)
    assert risk(totals) == modeling.risk_value(risk, totals)


def test_a_risk_measure_needs_scenarios():
    with pytest.raises(ValueError, match="needs scenarios"):
        modeling.expected()([])


def test_a_constraint_is_per_scenario_exactly_when_it_has_a_risk():
    assert not Constraint("plain", lambda *_: 0).per_scenario
    assert Constraint("risky", lambda *_: 0, risk=modeling.worst_case()).per_scenario


def test_an_assignment_model_names_its_entities_and_values():
    model = AssignmentModel(5, 3)
    assert (model.entities, model.values) == (5, 3)


def test_a_list_model_names_its_lists_and_elements():
    model = ListModel(2, 7)
    assert (model.list_count, model.elements) == (2, 7)
