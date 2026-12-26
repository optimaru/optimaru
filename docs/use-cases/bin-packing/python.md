# optimaru.bin_packing (Python)

How to call the bin packing solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import bin_packing as bp
from optimaru.bin_packing.models import BinPackingProblemModel

problem = BinPackingProblemModel.model_validate(data)      # data: the problem as JSON
solved = bp.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(solved.score_hard, solved.bins_used, solved.bin_loads)
print({item.id: item.bin for item in solved.items})
```

- **hard** = `-(load above the capacity + items beyond the first of their colour + conflict pairs in one bin)`. 0 means every rule holds.
- **soft** = `-(bins in use)`.

## Choose and weigh constraints

```python
from optimaru.bin_packing.constraints import UsedBinsCost, get_constraints, score

bp.constraint_info()      # every constraint with its default level and weight
picks = [UsedBinsCost(weight=2) if spec.name == "used_bins_cost" else spec for spec in get_constraints()]
solved = bp.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = bp.constraint_costs(solved.to_core())     # {name: {"costs": [one per bin], ...}}; used_bins_cost: [count]
score(raw)                                      # the score of those costs, without solving
score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])   # ... with other picks
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`bp.SolverConfig` holds every setting of the engine; [`_core.pyi`](../../../optimaru/bin_packing/_core.pyi) lists them. Pass it as `config=`:

```python
config = bp.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = bp.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `time_limit_seconds=0` returns the best-fit packing, or the solution you started from.

## The engine object

`to_core()` gives the compiled problem, which `solve` solves in place. You can also build it directly, as in the [guide](README.md#usage):

```python
core = problem.to_core()
bp.solve(core, time_limit_seconds=1.0, random_seed=42)
print(core.score, core.assignment(), core.bins_used(), core.bin_loads())
BinPackingProblemModel.from_core(core)     # back to a model
```

`core.items[i]` is a copy: write a packing with `core.set_assignment([...])`. `bp.calculate_score(core)` scores it.

## JSON in, JSON out

```python
from optimaru.bin_packing import solve_request
from optimaru.bin_packing.models import BinPackingRequest

request = BinPackingRequest.model_validate_json(text)     # or BinPackingRequest(model_input=problem, time_limit_seconds=5.0)
solved = solve_request(request)                           # a solved BinPackingProblemModel
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.bin_packing import disruption
from optimaru.bin_packing.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=100)]
again = bp.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by the bin an item left. Add new items at the end of `items` ([why](README.md#starting-from-an-existing-solution)). For a compiled problem the reference is `models.disruption_reference(problem, solved)`.

## Parameters and their costs

An item's `color` and the problem's `conflicts` act only through a cost, so they are refused with `ValueError` when your `constraints=` leave that cost out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
