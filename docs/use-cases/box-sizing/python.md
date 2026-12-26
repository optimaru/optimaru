# optimaru.box_sizing (Python)

How to call the box sizing solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import box_sizing as bs

problem = bs.generate_demo_data()                 # a BoxSizingProblemModel: 24 boxes, 120 parcel sizes
solved = bs.solve(problem, time_limit_seconds=2.0, random_seed=42)   # a new model
print(solved.score_hard, solved.score_soft)       # 0 -2767496500.0
print(solved.box_types_used, solved.void_volume, round(solved.fill_ratio, 3))   # 6 2767496500 0.511
print([(box.id, box.parcels) for box in solved.boxes if box.parcels])
```

- **hard** = `-(length the parcels exceed their box by + parcel weight above max_weight + sizes in use above max_box_types)`. 0 means every rule holds.
- **soft** = `-(air shipped + cost of the boxes)`.

An unknown field, a repeated id and a `box` that is not a candidate are refused. When parcels fit no box, the message describes the first, names up to five more and counts the rest.

## Choose and weigh constraints

```python
from optimaru.box_sizing.constraints import BoxCost, BoxTypeCost, VoidVolumeCost, get_constraints, score

bs.constraint_info()      # every constraint with its default level and weight
picks = [BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec for spec in get_constraints()]
solved = bs.solve(problem, time_limit_seconds=1.0, constraints=picks)   # every size must save 2 litres of air

raw = bs.constraint_costs(solved.to_core())             # raw costs per box, and the two counts
score(raw), score(raw, [VoidVolumeCost(), BoxCost(weight=1000)])        # other picks, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`bs.SolverConfig` holds every setting of the engine; [`_core.pyi`](../../../optimaru/box_sizing/_core.pyi) lists them, and [Search](README.md#search) says what this use case's own do. Pass it as `config=`:

```python
config = bs.SolverConfig()
config.stop.step_limit = 200_000        # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = bs.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `time_limit_seconds=0` returns the greedy start, or the solution you started from.

## The engine object

`to_core()` gives the compiled problem, which `solve` solves in place. You can also build it directly. There a parcel's box is an index, -1 = none:

```python
problem = bs.BoxSizingProblem(
    [bs.Box("S", 200, 150, 100), bs.Box("L", 400, 300, 200, max_weight=20_000, cost=0.0, required=False)],
    [bs.Parcel("P1", 180, 140, 60, weight=400, quantity=320), bs.Parcel("P2", 380, 250, 180, weight=4_500)],
    max_box_types=2,
)
bs.solve(problem, time_limit_seconds=1.0, random_seed=42)
print(problem.score)                  # 0hard/-483060000soft
print(problem.assignment())           # box index per parcel: [0, 1]
print(problem.box_types_used(), problem.void_volume(), problem.fill_ratio(), problem.parcels_per_box())
# 2 483060000 0.509... [320, 1]
```

- `problem.parcels[i]` is a copy: write boxes with `problem.set_assignment([...])`. Set `problem.warm_start = True` to start the next solve from them.
- `bs.calculate_score(problem)` scores it. A compiled problem may hold a parcel that fits no box and can be scored; only a solve refuses it.
- Shipping prices: `bs.Box(..., dim_divisor=5000)`, `bs.Parcel(..., zone="remote")` and `problem.rate_tables = [bs.RateTable([bs.RateBreak(2000, 4.0)], zone="remote")]`. `board_area()`, `billed_weight_per_box()` and `shipping_cost_per_box()` report them.

## JSON in, JSON out

```python
from optimaru.box_sizing import solve_request
from optimaru.box_sizing.models import BoxSizingRequest

request = BoxSizingRequest.model_validate_json(text)  # or BoxSizingRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request. On the optimaru API the use case is `box-sizing`; the request body is the model as `problem` and the keywords of `solve`.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.box_sizing import disruption
from optimaru.box_sizing.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=5_000_000)]   # a moved parcel size = 5 litres
again = bs.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

## Parameters and their costs

A field that acts only through a cost is refused with `ValueError` when your `constraints=` leave that cost out ([Parameters and their costs](../README.md#parameters-and-their-costs)):

| Field | Its cost |
| --- | --- |
| box `max_weight` | `box_weight_cost` |
| box `cost` | `box_cost` |
| box `required` | `box_type_limit_cost` or `box_type_cost` |
| `max_box_types` | `box_type_limit_cost` |
| box `dim_divisor`, parcel `zone`, `rate_tables` | `shipping_cost` |

A cost picked at weight 0 counts as present. `models.parameter_uses(model)` lists what a model sets.
