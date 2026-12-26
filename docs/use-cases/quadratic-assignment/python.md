# optimaru.quadratic_assignment (Python)

How to call the quadratic assignment solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import quadratic_assignment as qap
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

problem = QuadraticAssignmentProblemModel.model_validate(data)    # data: the problem as JSON
solved = qap.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(solved.score_hard, solved.score_soft, solved.assignment, solved.total_cost)
```

- **hard** = `-(broken pins + forbidden placements used + demand above the capacities)`. 0 means every rule holds.
- **soft** = `-(direct assignment cost + flow-distance cost)`. `total_cost` is that sum without weights.

## Choose and weigh constraints

```python
from optimaru.quadratic_assignment.constraints import FlowDistanceCost, LocationCapacityCost, get_constraints, score

qap.constraint_info()      # every constraint with its default level and weight
picks = [FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec for spec in get_constraints()]
solved = qap.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = qap.constraint_costs(solved)              # {name: {"costs": [...], "weight": ..., "level": ..., ...}}
score(raw)                                      # the score of those costs, without solving
score(raw, [LocationCapacityCost(exponent=2)])  # ... with other picks
```

- `"costs"` lists one cost per location, in location order, for the three side constraints, and one total for the two objectives.
- A side constraint's entry has `"units"`: the locations it evaluates.
- An objective that can be negative on this data has `"signed": True`.

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the other fields.

On a model, `calculate_score` and `constraint_costs` need an assignment that covers every location. They raise `ValueError` with the missing ones.

## Solver settings

`qap.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = qap.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = qap.solve(problem, config=config)
```

The default time limit is 30 seconds, and it still applies next to a step limit. A step-limited solve repeats exactly only when the time limit is generous enough for its steps. `time_limit_seconds=0` returns the start unchanged.

## The engine object

`to_core()` gives the compiled problem, which `solve` solves in place:

```python
core = problem.to_core()
qap.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score, core.assignment(), core.total_cost())    # assignment(): the facility index per location
QuadraticAssignmentProblemModel.from_core(core)            # back to a model
```

- `core.score` is None until a solve or `qap.calculate_score(core)`.
- `core.facilities[i]` is a copy: write an assignment with `core.set_assignment([...])` (-1 = empty). Assign fact lists whole (`core.flows = [...]`).
- The engine object scores a partial assignment; an unassigned facility costs nothing.
- `to_core()` refuses an `assignment` with an unknown id or a facility at two locations with `ValueError`. So does `solve(model)`, even though it does not start from it.

## JSON in, JSON out

```python
from optimaru.quadratic_assignment import solve_request
from optimaru.quadratic_assignment.models import QuadraticAssignmentRequest

request = QuadraticAssignmentRequest.model_validate_json(text)     # or QuadraticAssignmentRequest(model_input=problem, time_limit_seconds=5.0)
solved = solve_request(request)                                    # a solved QuadraticAssignmentProblemModel
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to move as few facilities as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.quadratic_assignment import disruption
from optimaru.quadratic_assignment.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=100)]
again = qap.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by the location a facility left. The earlier plan may leave locations empty (a problem that has grown). For a compiled problem the reference is `models.disruption_reference(problem, solved)`.

## Parameters and their costs

A field that acts only through a cost (`fixed_assignments`, `location_capacities`, ...) is refused with `ValueError` when your `constraints=` leave that cost out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
