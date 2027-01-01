"""Replanning close to a reference plan: `DisruptionCost` and `disruption()`."""

import functools

import pytest

from optimaru.employee_scheduling import disruption, solve_request
from optimaru.employee_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.employee_scheduling.demo import generate_demo_data
from optimaru.employee_scheduling.models import (
    SolverSettings,
    disruption_reference,
    explain_request,
    recommend_request,
    with_initial_solution,
)


def _request():
    return generate_demo_data(workers=6, days=4).model_copy(
        update={"settings": SolverSettings(stop={"step_limit": 10_000})}
    )


@functools.cache
def _reference():
    return solve_request(_request())


def _owner(solution) -> dict[str, str]:
    return {item.shift_id: worker for worker, items in solution.schedule.items() for item in items}


def test_the_report_counts_the_shifts_that_left_their_worker():
    request, reference = _request(), _reference()
    assert disruption(request, reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    giver = next(worker for worker, items in changed.schedule.items() if items)
    taker = next(worker for worker in changed.schedule if worker != giver)
    changed.schedule[taker].append(changed.schedule[giver].pop())
    assert disruption(request, changed, reference) == (1, {giver: 1}, None)


def test_what_the_request_no_longer_has_or_pins_anew_drops_out_of_the_reference():
    request, reference = _request(), _reference()
    owner = _owner(reference)
    gone = next(worker for worker, items in reference.schedule.items() if items)
    pinned = next(shift for shift, worker in owner.items() if worker != gone)
    other = next(worker.id for worker in request.model_input.workers if worker.id not in (gone, owner[pinned]))
    data = request.model_dump()
    data["model_input"]["workers"] = [w for w in data["model_input"]["workers"] if w["id"] != gone]
    for shift in data["model_input"]["shifts"]:
        if shift["id"] == pinned:
            shift.update(worker=other, pinned=True)
    replanned = type(request).model_validate(data)
    disruption_reference(replanned, reference)  # no ValueError: the worker left, the pin is new
    picks = [*get_constraints(), DisruptionCost(reference=reference, weight=1000, level="hard")]
    again = solve_request(replanned, constraints=picks)
    assert disruption(replanned, again, reference).changed == 0
    kept = _owner(again)
    assert kept[pinned] == other
    assert all(kept.get(shift) == worker for shift, worker in owner.items() if worker != gone and shift != pinned)


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference(as_dict):
    request, reference = _request(), _reference()
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = solve_request(request.model_copy(update={"random_seed": 5}), constraints=picks)
    assert disruption(request, kept, reference).changed == 0
    assert _owner(kept) == _owner(reference)


def test_recommend_and_explain_count_against_a_reference():
    reference = _reference()
    request = with_initial_solution(_request(), reference)
    picks = [*get_constraints(), DisruptionCost(reference=reference, weight=1_000_000, level="hard")]
    shift, worker = next(iter(_owner(reference).items()))
    assert recommend_request(request, shift, constraints=picks)[0]["value"] == worker
    placed = explain_request(request, constraints=picks)["placed"]
    assert all(row["score_change"][0] <= -900_000 for row in placed)  # every move leaves the reference
