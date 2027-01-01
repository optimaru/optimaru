"""Minimal-disruption replanning, the same in every use case.

The engine's constraint (core/optimaru/score/constraint/disruption_cost.hpp) is built from a
``DisruptionCost`` pick by the shared binding (optimaru/python/constraint_binding.hpp), and
its spec base and reference handling are shared too (optimaru/_constraint.py, _solve.py).
What every use case must give is checked here: the catalog row, the spec, the refusals, and
that a solve weighing the reference keeps it. A use case's own tests check its
``disruption()`` report and the matching of its reference by id.
"""

import functools
import importlib
import types

import pytest

import optimaru

from ._build import use_case_module
from ._problems import small_problem
from ._settings import step_limited

# Its solve() takes the canonical table; constraint_costs() is its compiled canon module's.
CANON = {"school_timetabling"}

# Where a small problem has many equal plans, the way back to the reference takes more steps than elsewhere.
STEPS_BACK_TO_THE_REFERENCE = {
    "assembly_line_balancing": 200_000,
    "bed_allocation": 200_000,
    "bin_packing": 200_000,
    "employee_scheduling": 200_000,
}


def _constraints(use_case):
    use_case_module(use_case)  # skips a use case this build leaves out
    return importlib.import_module(f"optimaru.{use_case}.constraints")


def _costs(use_case, core, picks):
    module = use_case_module(use_case)
    if use_case in CANON:
        return module._core.canon.constraint_costs(core, picks)
    return module.constraint_costs(core, picks)


def _core(use_case):
    use_case_module(use_case)
    problem = small_problem(use_case)
    return problem.to_core() if hasattr(problem, "to_core") else problem


@functools.cache
def _reference(use_case):
    """A solved compiled problem: the reference plan. Shared by the run, so never written to."""
    core = _core(use_case)
    module = use_case_module(use_case)
    module.solve(core, config=step_limited(module, 500), random_seed=1)
    return core


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_catalog_lists_the_disruption_cost_last_and_off(use_case):
    module = use_case_module(use_case)
    rows = module.constraint_info()
    assert [row.name for row in rows].index("disruption_cost") == len(rows) - 1
    row = next(row for row in rows if row.name == "disruption_cost")
    assert tuple(row) == ("disruption_cost", "soft", 1.0, True, False, False)
    assert "disruption_cost" not in module.list_constraints()
    assert "disruption_cost" not in [spec.name for spec in _constraints(use_case).get_constraints()]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_use_case_has_the_spec(use_case):
    constraints = _constraints(use_case)
    spec = constraints.DisruptionCost
    assert spec.name == "disruption_cost"
    assert constraints.disruption_cost == spec()
    assert {"DisruptionCost", "disruption_cost"} <= set(constraints.__all__)
    for attribute in ("label_en", "label_ko", "description_en", "description_ko"):
        assert getattr(spec, attribute).strip(), attribute
    # The reference stays out of the repr and the hash: it may be a whole plan.
    picked = spec(weight=2, reference={"big": [1, 2, 3]})
    assert "big" not in repr(picked)
    assert hash(picked) == hash(spec(weight=2, reference={"other": 1}))


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_disruption_pick_needs_a_reference(use_case):
    spec = _constraints(use_case).DisruptionCost
    solved = _reference(use_case)  # some use cases score only a complete plan
    with pytest.raises(ValueError, match="needs a reference plan"):
        _costs(use_case, solved, [spec()])
    with pytest.raises(TypeError, match="reference must be"):
        _costs(use_case, solved, [spec(reference=object())])


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_an_own_pick_object_needs_a_reference_that_can_be_read_again(use_case):
    """DisruptionCost reads an iterator into a tuple. Another object with its fields is read as it
    is, by every start of a solve: only the first one would find the reference."""
    solved = _reference(use_case)

    def costs(reference):
        own = types.SimpleNamespace(name="disruption_cost", weight=None, level=None, exponent=1.0, reference=reference)
        own.params = lambda: {"reference": reference}  # where employee scheduling reads it
        return _costs(use_case, solved, [own])["disruption_cost"]["costs"]

    for reference in (iter(()), [iter(())], (iter(()),)):
        with pytest.raises(TypeError, match="reference must be"):
            costs(reference)
    assert sum(costs(solved)) == 0


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_reference_costs_nothing_against_itself(use_case):
    reference = _reference(use_case)
    spec = _constraints(use_case).DisruptionCost
    costs = _costs(use_case, reference, [spec(reference=reference)])
    assert set(costs) == {"disruption_cost"}
    assert sum(costs["disruption_cost"]["costs"]) == 0
    assert costs["disruption_cost"]["level"] == "soft"


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_solve_that_weighs_the_reference_heavily_keeps_it(use_case):
    module = use_case_module(use_case)
    constraints = _constraints(use_case)
    reference = _reference(use_case)
    core = _core(use_case)
    # Hard: in some use cases other soft costs (or a medium level) outweigh any soft weight here.
    picks = [
        *constraints.get_constraints(),
        constraints.DisruptionCost(reference=reference, weight=1000, level="hard"),
    ]
    config = step_limited(module, STEPS_BACK_TO_THE_REFERENCE.get(use_case, 2_000))
    module.solve(core, config=config, random_seed=2, constraints=picks)
    costs = _costs(use_case, core, [constraints.DisruptionCost(reference=reference)])
    assert sum(costs["disruption_cost"]["costs"]) == 0


@pytest.mark.parametrize("use_case", ["bin_packing", "vehicle_routing"])  # one for each shared base class
def test_a_plain_reference_can_be_read_more_than_once(use_case):
    """Every start of a solve reads the reference for itself, so a generator becomes a tuple."""
    spec = _constraints(use_case).DisruptionCost
    assert spec(reference=(value for value in (3, 1, 2))).reference == (3, 1, 2)
    assert spec(reference=map(iter, ((1, 2), (), (3,)))).reference == ((1, 2), (), (3,))
    assert spec(reference=[iter((1, 2)), (3,)]).reference == ((1, 2), (3,))
    plan = ((1, 2), (3,))
    assert spec(reference=plan).reference is plan


@pytest.mark.parametrize(
    ("use_case", "values", "starts"),
    [
        ("conference_scheduling", lambda plan: [talk.slot_room for talk in plan.talks], 3),
        ("food_packaging", lambda plan: [list(line.jobs) for line in plan.lines], 3),
        ("school_timetabling", lambda plan: [lesson.slot for lesson in plan.lessons], 1),
    ],
)
def test_every_start_scores_a_reference_given_as_a_generator(use_case, values, starts):
    """A start that read an empty reference would leave the plan for a better score and win."""
    module = use_case_module(use_case)
    constraints = _constraints(use_case)
    plan = values(_reference(use_case))
    core = _core(use_case)
    pick = constraints.DisruptionCost(reference=(value for value in plan), weight=1000, level="hard")
    module.solve(
        core,
        config=step_limited(module, 1_500),
        parallel_solver_count=starts,
        constraints=[*constraints.get_constraints(), pick],
    )
    assert values(core) == plan
