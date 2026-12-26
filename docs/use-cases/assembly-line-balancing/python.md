# optimaru.assembly_line_balancing (Python)

How to call the assembly-line balancing solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import assembly_line_balancing as alb
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingProblemModel

problem = AssemblyLineBalancingProblemModel.model_validate(data)      # data: the problem as JSON
result = alb.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(result.score_hard, result.score_soft, result.stations_used, result.station_loads)
```

`score_hard` is 0 when no hard constraint is broken. At the default weights `score_soft` is minus the number of used stations.

## Choose and weigh constraints

```python
from optimaru.assembly_line_balancing.constraints import WorkloadImbalanceCost, get_constraints, score

alb.constraint_info()        # every constraint with its default level and weight
picks = [WorkloadImbalanceCost(weight=0.1) if spec.name == "workload_imbalance_cost" else spec
         for spec in get_constraints()]
result = alb.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = alb.constraint_costs(result, picks)      # raw costs, one per station or one total
score(raw, picks)                              # the score of those costs, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## The engine object

`to_core()` gives the compiled `AssemblyLineBalancingProblem`, which `solve` solves in place:

```python
core = problem.to_core()
alb.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score, core.assignment(), core.station_loads())
AssemblyLineBalancingProblemModel.from_core(core)     # back to a model
```

`core.tasks[i]` is a copy. Write stations with `core.set_assignment([...])`.

## Solver settings

`alb.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = alb.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = alb.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. A time limit of 0 returns the start, or a complete initial solution unchanged.

## JSON in, JSON out

```python
from optimaru.assembly_line_balancing import solve_request
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingRequest

request = AssemblyLineBalancingRequest.model_validate_json(text)  # or AssemblyLineBalancingRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.assembly_line_balancing import disruption, solve
from optimaru.assembly_line_balancing.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

## Parameters and their costs

`max_stations`, `precedences`, the groups and pairs, and a task's station fields act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs).
