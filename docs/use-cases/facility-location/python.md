# optimaru.facility_location (Python)

How to call the facility location solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import facility_location as fl
from optimaru.facility_location.models import FacilityLocationProblemModel

problem = FacilityLocationProblemModel.model_validate(data)      # data: the problem as JSON
solved = fl.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(solved.score_hard, solved.score_soft)
for consumer in solved.consumers:
    print(consumer.id, solved.facilities[consumer.facility].id)
```

At the default weights:

- **hard** = `-(demand over the capacity)`. 0 means every facility can serve its consumers.
- **soft** = `-(2 x setup cost of the facilities in use + 6 x distance in meters x distance_weight)`.

## Choose and weigh constraints

```python
from optimaru.facility_location.constraints import (
    DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost, score,
)

fl.constraint_info()      # every constraint with its default level and weight
picks = [FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=5)]
solved = fl.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = fl.constraint_costs(solved.to_core())     # {name: {"costs": [one per facility], "weight": ..., ...}}
score(raw)                                      # the score of those costs, without solving
score(raw, [DistanceFromFacilityCost(), DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500)])
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`fl.SolverConfig` holds every setting of the engine; [`_core.pyi`](../../../optimaru/facility_location/_core.pyi) lists them. Pass it as `config=`:

```python
config = fl.SolverConfig()
config.stop.step_limit = 2_000_000           # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
config.custom_moves.open_facility = True     # see "How it searches" in the guide
solved = fl.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit.

## The engine object

`to_core()` gives the compiled problem, which `solve` solves in place. You can also build it directly, as in the [guide](README.md#usage):

```python
core = problem.to_core()        # or fl.FacilityLocationProblem(facilities, consumers, distances=[...])
fl.solve(core, time_limit_seconds=1.0, random_seed=42)
print(core.score, core.assignment(), core.used_facility_count())
print(core.total_cost(), core.total_distance_meters())
FacilityLocationProblemModel.from_core(core)     # back to a model
```

`core.consumers[i]` is a copy: write a plan with `core.set_assignment([...])`.

## JSON in, JSON out

```python
from optimaru.facility_location import solve_request
from optimaru.facility_location.models import FacilityLocationRequest

request = FacilityLocationRequest.model_validate_json(text)     # or FacilityLocationRequest(model_input=problem, time_limit_seconds=5.0)
solved = solve_request(request)                                 # a solved FacilityLocationProblemModel
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.facility_location import disruption
from optimaru.facility_location.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=10_000)]
again = fl.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by the id of the facility a consumer left. The earlier plan must have the same facilities in the same order. For a compiled problem the reference is `models.disruption_reference(problem, solved)`.

## Parameters and their costs

A consumer's `distance_weight` other than 1 is refused with `ValueError` when your `constraints=` leave `distance_from_facility_cost` out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
