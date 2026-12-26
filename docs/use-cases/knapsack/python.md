# optimaru.knapsack (Python)

How to call the knapsack solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import knapsack
from optimaru.knapsack.models import KnapsackProblemModel

problem = KnapsackProblemModel.model_validate(data)      # data: the problem as JSON
solved = knapsack.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(solved.score_hard, solved.score_soft, solved.total_weight, solved.total_value)
print([item.id for item in solved.items if item.selected])
```

- **hard** = `-(weight over the capacity + resource overflow + mandatory entries missing + forbidden entries selected + group bounds missed + unmet dependencies)`. 0 means every rule holds.
- **soft** = `+(selected value)`.

## Choose and weigh constraints

```python
from optimaru.knapsack.constraints import MandatoryItemsCost, SelectedValueCost, get_constraints, score

knapsack.constraint_info()      # every constraint with its default level and weight
picks = [SelectedValueCost(weight=2) if spec.name == "selected_value_cost" else spec for spec in get_constraints()]
solved = knapsack.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = knapsack.constraint_costs(solved)     # {name: {"costs": [total], "weight": ..., "level": ..., ...}}
score(raw)                                  # the score of those totals, without solving
score(raw, [MandatoryItemsCost(), MandatoryItemsCost(exponent=2, offset=1)])   # ... with other picks
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`knapsack.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = knapsack.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = knapsack.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `time_limit_seconds=0` returns the greedy selection, or the solution you started from, unchanged.

## The engine object

`to_core()` gives the compiled problem, which `solve` solves in place:

```python
core = problem.to_core()
knapsack.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score, core.assignment(), core.total_value())
KnapsackProblemModel.from_core(core)     # back to a model
```

`core.items[i]` is a copy: write a selection with `core.set_assignment([...])`. `from_core()` sorts the keys of each item's `resource_usage`.

## JSON in, JSON out

```python
from optimaru.knapsack import solve_request
from optimaru.knapsack.models import KnapsackRequest

request = KnapsackRequest.model_validate_json(text)     # or KnapsackRequest(model_input=problem, time_limit_seconds=5.0)
solved = solve_request(request)                         # a solved KnapsackProblemModel
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.knapsack import disruption
from optimaru.knapsack.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=100)]
again = knapsack.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by the choice in the earlier plan: `True` selected, `False` not. For a compiled problem the reference is `models.disruption_reference(problem, solved)`.

## Parameters and their costs

A field that acts only through a cost (`mandatory_items`, `resource_capacities`, ...) is refused with `ValueError` when your `constraints=` leave that cost out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
