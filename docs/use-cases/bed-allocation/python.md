# optimaru.bed_allocation (Python)

How to call the bed allocation solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import bed_allocation as ba
from optimaru.bed_allocation.models import BedPlanModel

plan = BedPlanModel.model_validate(data)      # data: the problem as JSON
result = ba.solve(plan, time_limit_seconds=10.0, random_seed=42)   # a new model
print(result.score_hard, result.score_medium, result.score_soft)
print([(stay.id, stay.bed_id) for stay in result.stays][:5])       # bed_id None = no bed
```

- **hard** 0 means every hard constraint holds.
- **medium** = `-(nights of the stays without a bed)`. 0 means every stay has one.
- **soft** = the wishes that were not met.

`optimaru.bed_allocation.demo.generate_demo_data(seed=0)` makes a plan to try.

## Choose and weigh constraints

```python
from optimaru.bed_allocation.constraints import DepartmentSpecialtyCost, get_constraints, score

ba.constraint_info()        # every constraint with its default level and weight
picks = [DepartmentSpecialtyCost(weight=40) if spec.name == "department_specialty_cost" else spec
         for spec in get_constraints()]
result = ba.solve(plan, time_limit_seconds=5.0, constraints=picks)

raw = ba.constraint_costs(result.to_core(), picks)     # raw costs per bed; takes the engine object
score(raw, picks)                                      # the score of those costs, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## The three levels in one score

`BedPlan.score` has `hard`, `medium` and `soft`. The engine itself keeps two levels, and so does `constraints.score()`:

```
engine.hard = hard
engine.soft = medium * 10^9 + soft      # every constraint is a penalty (<= 0) and an integer
```

So `score(raw)` equals `(score.hard, score.medium * 10**9 + score.soft)`. The 10^9 is not part of any weight; `constraint_costs()` reports it as `medium_fold`.

## The engine object

`to_core()` gives the compiled `BedPlan`, which `solve` solves in place:

```python
core = plan.to_core()
ba.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score)
BedPlanModel.from_core(core)     # back to a model
```

Dates are day numbers there (`date.toordinal()`), references are indexes, and a stay's `bed` is:

| Value | Meaning |
|---|---|
| `-1` | not decided yet; it scores nothing |
| `0..bed_count()-1` | a bed |
| `bed_count()`, also `no_bed_value()` | no bed |

## Solver settings

`ba.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = ba.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = ba.solve(plan, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit.

## JSON in, JSON out

```python
from optimaru.bed_allocation import solve_request
from optimaru.bed_allocation.models import BedPlanRequest

request = BedPlanRequest.model_validate_json(text)  # or BedPlanRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.bed_allocation.constraints import DisruptionCost

again = ba.solve(plan, constraints=[*get_constraints(), DisruptionCost(reference=result, weight=100)])
ba.disruption(again, result)        # DisruptionReport(changed=..., by_unit={bed id: ...}, reordered=...)
```

## Parameters and their costs

A field that acts only through a cost (ages, equipment, specialties, `gender_limitation`, ...) is refused with `ValueError` when your `constraints=` leave that cost out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
