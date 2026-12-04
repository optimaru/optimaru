"""A seat without a required skill, a flight that arrives before it departs, and fields assigned after a score."""

from datetime import datetime, timedelta

import pytest

import optimaru.flight_crew_scheduling as fc
from optimaru.flight_crew_scheduling.constraints import get_constraints
from optimaru.flight_crew_scheduling.models import (
    AirportModel,
    EmployeeModel,
    FlightAssignmentModel,
    FlightCrewScheduleModel,
    FlightModel,
)

DAY0 = datetime(2026, 8, 10)


def schedule(skill: str = "") -> FlightCrewScheduleModel:
    flights = [
        FlightModel(
            flight_number=f"F{day}",
            departure_airport="ICN",
            departure_utc_date_time=DAY0 + timedelta(days=day, hours=8),
            arrival_airport="ICN",
            arrival_utc_date_time=DAY0 + timedelta(days=day, hours=10),
        )
        for day in range(2)
    ]
    return FlightCrewScheduleModel(
        airports=[AirportModel(code="ICN")],
        employees=[
            EmployeeModel(id="P0", home_airport="ICN", skills=["Pilot"]),
            EmployeeModel(id="X", home_airport="ICN"),
        ],
        flights=flights,
        flight_assignments=[
            FlightAssignmentModel(id=f.flight_number, flight=f.flight_number, required_skill=skill) for f in flights
        ],
    )


def test_a_seat_without_a_required_skill_costs_nothing_on_every_path():
    core = schedule().to_core()
    core.set_assignment([0, 1])  # a pilot and a crew member without any skill
    assert (fc.calculate_score(core).hard, fc.calculate_score(core).soft) == (0, 0.0)
    assert fc.constraint_costs(core)["required_skill_cost"]["costs"] == [0.0, 0.0]
    # The monolithic incremental path and the constraint components, each checked against a full recompute.
    for constraints in (None, get_constraints()):
        solved = fc.solve(schedule(), time_limit_seconds=0.2, random_seed=1, full_assert=True, constraints=constraints)
        assert (solved.score_hard, solved.score_soft) == (0, 0.0)


def test_a_required_skill_still_counts():
    core = schedule("Pilot").to_core()
    core.set_assignment([0, 1])
    assert fc.calculate_score(core).hard == -100
    assert fc.constraint_costs(core)["required_skill_cost"]["costs"] == [0.0, 1.0]


def test_a_flight_arriving_before_it_departs_is_refused():
    with pytest.raises(ValueError, match="flight 'F0': arrival_utc_date_time is before departure_utc_date_time"):
        FlightModel(
            flight_number="F0",
            departure_airport="ICN",
            departure_utc_date_time=DAY0 + timedelta(hours=10),
            arrival_airport="ICN",
            arrival_utc_date_time=DAY0 + timedelta(hours=8),
        )
    # The engine object is checked too: its overlap and unavailability tests would pass silently.
    core = fc.FlightCrewSchedule(
        [fc.Airport("ICN")],
        [fc.Employee("P0", home_airport=0)],
        [fc.Flight("F0", 0, 600, 0, 480)],
        [fc.FlightAssignment("A", 0, employee=0)],
    )
    with pytest.raises(ValueError, match="flight F0: arrival is before departure"):
        fc.calculate_score(core)
    with pytest.raises(ValueError, match="flight F0: arrival is before departure"):
        fc.solve(core, time_limit_seconds=0.05)


def test_a_field_assigned_after_a_score_is_prepared_again():
    core = schedule().to_core()
    core.set_assignment([1, 1])
    assert fc.calculate_score(core).hard == 0
    core.flight_assignments = [fc.FlightAssignment(f"A{i}", i, required_skill="Pilot", employee=1) for i in range(2)]
    assert fc.calculate_score(core).hard == -200
    core.employees = [
        fc.Employee("P0", home_airport=0, skills=["Pilot"]),
        fc.Employee("X", home_airport=0, skills=["Pilot"]),
    ]
    assert fc.calculate_score(core).hard == 0
