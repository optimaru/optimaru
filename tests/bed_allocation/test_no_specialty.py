"""A stay without a specialty (the default "") is never charged for its department."""

from datetime import date

import optimaru.bed_allocation as ba
from optimaru.bed_allocation.constraints import get_constraints
from optimaru.bed_allocation.models import BedModel, BedPlanModel, DepartmentModel, RoomModel, StayModel

from .._settings import step_limited


def plan(**stay) -> BedPlanModel:
    return BedPlanModel(
        departments=[DepartmentModel(id="d", specialty_to_priority={"cardio": 2})],
        rooms=[RoomModel(id="r", department_id="d", capacity=2)],
        beds=[BedModel(id="b", room_id="r")],
        stays=[
            StayModel(
                id="s",
                patient_name="Patient",
                patient_age=40,
                patient_gender="MALE",
                arrival_date=date(2026, 1, 5),
                departure_date=date(2026, 1, 8),
                bed_id="b",
                **stay,
            )
        ],
    )


def specialty_costs(model: BedPlanModel) -> tuple[float, float]:
    costs = ba.constraint_costs(model.to_core())
    return (
        sum(costs["department_specialty_cost"]["costs"]),
        sum(costs["department_specialty_priority_cost"]["costs"]),
    )


def test_a_stay_without_a_specialty_is_not_charged():
    assert specialty_costs(plan()) == (0.0, 0.0)
    assert ba.calculate_score(plan().to_core()).soft == 0
    for constraints in (None, get_constraints()):  # the incremental paths, each against a full recompute
        solved = ba.solve(
            plan(), config=step_limited(ba, 10_000), random_seed=1, full_assert=True, constraints=constraints
        )
        assert (solved.score_hard, solved.score_soft) == (0, 0)


def test_a_specialty_is_charged_as_before():
    assert specialty_costs(plan(specialty="neuro")) == (4.0, 0.0)  # not offered: 4 nights
    assert specialty_costs(plan(specialty="cardio")) == (0.0, 4.0)  # priority 2: (2 - 1) x 4 nights
    assert ba.calculate_score(plan(specialty="neuro").to_core()).soft == -40
