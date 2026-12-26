# optimaru.semiconductor_scheduling (Python)

How to call the fab scheduling solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleModel

problem = SemiconductorScheduleModel.model_validate(data)      # data: the problem as JSON
result = fab.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(result.score_hard, result.score_soft)
print(result.makespan, result.total_weighted_tardiness, result.assignments[0])
```

## Choose and weigh constraints

```python
from optimaru.semiconductor_scheduling.constraints import (
    MaxQueueTimeCost, WeightedTardinessCost, get_constraints, score,
)

fab.constraint_info()        # every constraint with its default level and weight
changed = {
    "max_queue_time_cost": MaxQueueTimeCost(level="soft"),
    "weighted_tardiness_cost": WeightedTardinessCost(weight=50),
}
picks = [changed.get(spec.name, spec) for spec in get_constraints()]
result = fab.solve(problem, time_limit_seconds=5, constraints=picks)

raw = fab.constraint_costs(result, picks)      # one raw total per constraint
score(raw, picks)                              # the score of those costs, without solving
fab.constraint_items(result)                   # the list behind each total
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

`constraint_costs` and `calculate_score` score the assignments as they are, without the decoder. `calculate_score` also writes the scores into the model you give it.

## The engine object

`to_core()` gives the compiled `SemiconductorSchedule`, which `solve` solves in place. References there are indexes into its lists:

```python
core = problem.to_core()
fab.solve(core, time_limit_seconds=5.0, random_seed=42)
hard, soft = core.score
SemiconductorScheduleModel.from_core(core)     # back to a model
```

## Solver settings

`fab.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = fab.SolverConfig()
config.stop.step_limit = 500_000
config.stop.time_limit_seconds = 600    # generous, so that the solve repeats with a seed
config.run.random_seed = 42
result = fab.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. A time limit of 0 returns the start, or a complete initial solution unchanged. The [guide](README.md#how-it-searches) lists the settings particular to this use case. With `acceptance.rule = LATE_ACCEPTANCE`, `acceptance.late_acceptance_size` 0 is automatic: 16 x the number of operations, between 400 and 3,200.

## JSON in, JSON out

```python
from optimaru.semiconductor_scheduling import solve_request
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleRequest

request = SemiconductorScheduleRequest.model_validate_json(text)  # or SemiconductorScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.semiconductor_scheduling import disruption, solve
from optimaru.semiconductor_scheduling.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

It compares machines and the order of the start times, not the times themselves. `models.search_values(problem, solution)` gives the numbers it compares.

## Parameters and their costs

`minimum_batch_size`, `max_cycle_time` and `max_queue_time` act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs).
