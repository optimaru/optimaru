# optimaru.food_packaging (Python)

How to call the food packaging solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import food_packaging as fp
from optimaru.food_packaging.models import PackagingScheduleModel

problem = PackagingScheduleModel.model_validate(data)      # data: the problem as JSON
solved = fp.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new model
print(solved.score_hard, solved.score_medium, solved.score_soft)
for line in solved.lines:
    print(line.name, line.operator_id, line.job_ids)
```

- **hard** = `-(minutes past max_end_time + overlapping cleaning minutes of one operator)`.
- **medium** = `-(minutes past ideal_end_time + production minutes of unassigned jobs)`.
- **soft** = `-(sum over the lines of their busy minutes squared)`.

## The engine object

`generate_demo_data(line_count=5, job_count=100)` returns the compiled `PackagingSchedule`, as `problem.to_core()` does. `solve` solves it in place:

```python
from optimaru import food_packaging as fp

schedule = fp.generate_demo_data()  # the demo plant (5 lines, 100 jobs)
fp.solve(schedule, time_limit_seconds=10.0, random_seed=42)
print(schedule.score)  # e.g. 0hard/0medium/-96677943soft

for line in schedule.lines:
    print(line.name, [schedule.jobs[j].name for j in line.jobs])

# Per-constraint raw costs (per line, or one total for a global constraint)
raw = fp.constraint_costs(schedule)
print({name: sum(entry["costs"]) for name, entry in raw.items()})
# {'max_end_time_cost': 0.0, 'after_ideal_end_time_cost': ..., 'squared_makespan_cost': ...,
#  'operator_cleaning_conflict_cost': 0.0, 'unassigned_jobs_cost': 0.0}
```

- Times there are whole minutes from an origin of your choice; the models use 1970-01-01.
- `schedule.jobs` and `schedule.lines` hold references as indexes. `cleanup_minutes` is -1 for a pair of products without a cleaning time.
- After you change `jobs`, `lines`, `products`, `cleanup_minutes` or pins, the next call checks and prepares the schedule again.
- Neighbours without a cleaning time raise `ValueError` in `calculate_score`, `constraint_costs` and the placement functions too.

To and from the model:

```python
from optimaru.food_packaging.models import PackagingScheduleModel

model = PackagingScheduleModel.from_core(schedule)  # engine -> pydantic
json_text = model.model_dump_json()
schedule2 = PackagingScheduleModel.model_validate_json(json_text).to_core()
```

## Choose and weigh constraints

```python
from optimaru.food_packaging.constraints import MaxEndTimeCost, UnassignedJobsCost, get_constraints, score

fp.constraint_info()        # every constraint with its default level and weight
others = [spec for spec in get_constraints() if spec.name != "unassigned_jobs_cost"]
fp.solve(schedule, time_limit_seconds=1.0, constraints=[*others, UnassignedJobsCost(level="soft")])

raw = fp.constraint_costs(schedule)                                    # raw costs per line, or one total
score(raw), score(raw, [*others, UnassignedJobsCost(weight=2)])        # the score, without solving
score(raw, [MaxEndTimeCost(), MaxEndTimeCost(exponent=2, offset=30)])  # late minutes + (beyond 30)^2
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

`constraints.score()` returns the engine's two numbers, `(hard, medium * 10**10 + soft)`. The 10^10 is not part of any weight; `constraint_costs()` reports it as `medium_fold`.

## Solver settings

`fp.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = fp.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.operator_rounds = 3          # three searches, the operators improved after each
fp.solve(schedule, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `stop.target_score` is the engine's pair here, with medium folded into soft as above.

## JSON in, JSON out

```python
from optimaru.food_packaging import solve_request
from optimaru.food_packaging.models import PackagingScheduleRequest

request = PackagingScheduleRequest.model_validate_json(text)  # or PackagingScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.food_packaging import disruption, solve
from optimaru.food_packaging.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by line id. For a compiled problem the reference is `models.disruption_reference(problem, first)`.

## Parameters and their costs

Every field a cost reads is required here, so no combination of fields and `constraints=` is refused: `models.parameter_uses(model)` is always empty.
