# optimaru.max_cut (Python)

How to call the max-cut solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import max_cut
from optimaru.max_cut.models import MaxCutProblemModel

problem = MaxCutProblemModel.model_validate(data)            # data: the problem as JSON
result = max_cut.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(result.score_hard, result.score_soft, result.cut_weight, result.partition)
```

`score_hard` is 0 when no hard constraint is broken. At the default weights `score_soft` is the cut weight.

## Choose and weigh constraints

```python
from optimaru.max_cut.constraints import PartitionImbalanceCost, get_constraints, score

max_cut.constraint_info()        # every constraint with its default level and weight
picks = [PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
         for spec in get_constraints()]
result = max_cut.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = max_cut.constraint_costs(result, picks)      # raw costs, [side 0, side 1] or one total
score(raw, picks)                                  # the score of those costs, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## The engine object

`to_core()` gives the compiled `MaxCutProblem`, which `solve` solves in place:

```python
core = problem.to_core()
max_cut.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score, core.assignment(), core.cut_weight())
MaxCutProblemModel.from_core(core)     # back to a model
```

Its list attributes are copies. Write the sides with `core.set_assignment([...])`, one entry per vertex, -1 = unassigned.

## Solver settings

`max_cut.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = max_cut.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = max_cut.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. A time limit of 0 returns the start, or an initial solution unchanged.

## JSON in, JSON out

```python
from optimaru.max_cut import solve_request
from optimaru.max_cut.models import MaxCutRequest

request = MaxCutRequest.model_validate_json(text)  # or MaxCutRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.max_cut import disruption, solve
from optimaru.max_cut.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

## Parameters and their costs

The pairs and the size bounds act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs). `fixed_partition` always holds, because its vertices are pinned.
