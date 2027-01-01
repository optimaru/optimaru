"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

from datetime import timedelta

import pytest

import optimaru.flight_crew_scheduling as fc
from optimaru.flight_crew_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.flight_crew_scheduling.models import FlightAssignmentModel, FlightModel

from .._settings import step_limited
from .test_solve import DAY0, _mini_problem


def _grown():
    """The mini problem with a flight on a third day: two new seats, which never count."""
    problem = _mini_problem()
    out = DAY0 + timedelta(days=2, hours=8)
    problem.flights.append(
        FlightModel(
            flight_number="OUT2",
            departure_airport="ICN",
            departure_utc_date_time=out,
            arrival_airport="NRT",
            arrival_utc_date_time=out + timedelta(hours=2),
        )
    )
    problem.flight_assignments += [
        FlightAssignmentModel(id="N1", flight="OUT2", index_in_flight=1, required_skill="Pilot"),
        FlightAssignmentModel(id="N2", flight="OUT2", index_in_flight=2, required_skill="Flight attendant"),
    ]
    return problem


def _moved(plan, earlier):
    crew = {a.id: a.employee for a in earlier.flight_assignments}
    return sorted(a.id for a in plan.flight_assignments if a.id in crew and a.employee != crew[a.id])


def test_the_report_counts_the_seats_that_changed_crew():
    reference = fc.solve(_mini_problem(), config=step_limited(fc, 10_000), random_seed=1)
    assert fc.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first = changed.flight_assignments[0]
    left = first.employee
    first.employee = "P2" if left == "P1" else "P1"
    changed.flight_assignments[1].employee = None
    report = fc.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit[left] >= 1
    assert sum(report.by_unit.values()) == 2


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_crew_of_a_grown_problem(as_dict):
    reference = fc.solve(_mini_problem(), config=step_limited(fc, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = fc.solve(_grown(), config=step_limited(fc, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert fc.disruption(kept, reference).changed == 0
