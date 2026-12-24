# optimaru.quadratic_assignment (Python)

The pybind11 package of the quadratic-assignment use case (`optimaru/quadratic_assignment/cpp`). Places one
facility on every location — `Facility.location` is the only decision variable,
and the solver keeps the facilities a permutation of the locations (swap moves
only).

Score, at the default weights:

- hard = -(fixed locations not holding their facility + facilities at a forbidden
  location + demand above location capacities) — `pinned_assignments_cost`,
  `forbidden_assignments_cost`, `location_capacity_cost`, hard x1 each, one raw cost
  per location
- soft = -(direct assignment cost + flow-distance cost) — `assignment_cost`,
  `flow_distance_cost`, soft x1 each, one raw total each

The problem carries no weights. Pick, re-weight or flip constraints with
`optimaru.quadratic_assignment.constraints`, and read the defaults with
`quadratic_assignment.constraint_info()`:

```python
from optimaru import quadratic_assignment as qap
from optimaru.quadratic_assignment.constraints import FlowDistanceCost, LocationCapacityCost, get_constraints, score

qap.constraint_info()
# [ConstraintInfo(name='pinned_assignments_cost', default_level='hard', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True), ...,
#  ConstraintInfo(name='flow_distance_cost', default_level='soft', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True)]
picks = [FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec for spec in get_constraints()]
problem = qap.solve(problem, time_limit_seconds=1.0, constraints=picks)
raw = qap.constraint_costs(problem)   # {name: {"costs": [...], "weight": ..., ...}}
score(raw), score(raw, [LocationCapacityCost(exponent=2.0)])
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping (clip=True: only the flow cost beyond 1000 counts for the second pick).
score(raw, [FlowDistanceCost(), FlowDistanceCost(weight=10, offset=1000)])
```

The side constraints report one raw cost per location (location order) and the
exponent (with `offset` / `clip`) shapes each location they evaluate (their
`"units"`: the fixed, the forbidden-row and the capacitated locations), per location,
not over the sum; the two objectives report one total each and the exponent shapes that
total. `clip=False` with an offset is refused on hard, where hard 0 must mean no
violation: `ValueError: constraint 'location_capacity_cost': clip=False with a non-zero
offset cannot be hard, because hard 0 must mean no violation; use clip=True (a threshold)
or another level`. On soft it is allowed.
`constraint_costs(problem, picks)` scores a pick list, the second pick of a name keyed
`<name>#2`. `level` is None (the default level), "hard" or "soft" (or `Level.HARD` /
`Level.SOFT`); the domain has no medium level, so "medium" raises `ValueError`, and a
repeat carries its own level. An objective whose data holds a negative entry (a negative
assignment cost, or a negative flow or distance) cannot be hard, because its total can be
negative and would cancel a broken pin: `ValueError: constraint 'assignment_cost' can have
a negative raw cost on this problem (a bonus) and cannot be hard`; its `constraint_costs()`
entry carries `"signed": True`. Hard contributions are rounded per location, which matters
only when a hard constraint's weighted, shaped per-location value is fractional: a
fractional hard weight, or an exponent != 1 on `location_capacity_cost` (costs `[2, 2]` at
exponent 0.5 give `-2`). An assignment that puts one facility on two locations or names an
unknown id is refused in `to_core()`, so also on a plain solve without `warm_start`. A facility
or location id used twice raises `ValueError`, in the model and on every score and solve of a
compiled problem. The
`SolverConfig` is the engine's (`stop.time_limit_seconds`, `stop.step_limit`, ...); see the
[use-case README](README.md#python-api).

## Install and test

```bash
OPTIMARU_USE_CASES=quadratic_assignment uv sync   # builds only this use case's C++ extension
uv run pytest -q tests/quadratic_assignment
```

## Usage

```python
from optimaru import quadratic_assignment as qap
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

problem = QuadraticAssignmentProblemModel.model_validate(data)    # the canonical JSON
problem = qap.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model: assignment, total_cost, score
print(problem.score_hard, problem.score_soft, problem.assignment, problem.total_cost)

core = problem.to_core()                                            # the engine object
qap.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score, core.assignment(), core.total_cost())
```

`core.score` is None until the core is scored (`qap.calculate_score(core)` or a solve);
`QuadraticAssignmentProblemModel.from_core(core)` then fills `score_hard` / `score_soft`.

For finer control build `qap.SolverConfig()` (time budget, `stop.step_limit`,
multi-start, the acceptor and its sizes, the `on_new_best(step, score)` callback,
`stop.target_score` early stop, `run.full_assert`) and call `qap.Solver(cfg).solve(core)`
or `qap.solve(problem, config=cfg)`. A zero budget (`stop.time_limit_seconds = 0`)
returns the start unchanged: the identity, or a warm-start seed.

Note: `core.facilities[i]` returns a copy — write the assignment in bulk with
`core.set_assignment([...])` (per location: the facility index, -1 = empty), and
assign whole fact lists (`core.flows = [...]`), which re-validates on the next score.

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.QuadraticAssignmentRequest`: the problem model as
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, and `solver_parameters` for further `SolverConfig` settings by group, such as
`{"perturbation": {"min_ruin_fraction": 0.05}}`). It
returns the solved `QuadraticAssignmentProblemModel`, as `solve(model, ...)` does, and leaves the request
unchanged. `constraints=` is the selection `solve` takes.

```python
from optimaru.quadratic_assignment import solve_request
from optimaru.quadratic_assignment.models import QuadraticAssignmentRequest

request = QuadraticAssignmentRequest.model_validate_json(text)  # or QuadraticAssignmentRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

## Replanning

To solve a changed problem again without moving more than needed, pick `DisruptionCost` with
the earlier plan as its reference (in no default set; see the constraint table and
[Replanning with minimal disruption](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.quadratic_assignment import disruption, solve
from optimaru.quadratic_assignment.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

With a compiled problem, give the reference as `models.disruption_reference(problem, first)`.

## Parameters and their costs

Some fields affect the score only through specific constraints. If you set one of these
fields and omit all corresponding constraints, `solve_request` and `solve(model)` raise
`ValueError`. The message names the field and lists the constraints you can add. A
constraint with weight 0 still counts as present. Compiled problems skip this check.

Use `models.parameter_uses(model)` to list the fields set in a request. See
[Parameters and their costs](../README.md#parameters-and-their-costs) for the mapping.
