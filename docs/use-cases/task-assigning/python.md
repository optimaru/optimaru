# optimaru.task_assigning (Python)

How to call the task assigning solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import task_assigning as ta
from optimaru.task_assigning.models import TaskAssigningSolutionModel

problem = TaskAssigningSolutionModel.model_validate(data)      # data: the problem as JSON
result = ta.solve(problem, time_limit_seconds=10.0, random_seed=42)   # a new model
print(result.score_hard, result.score_soft0, result.score_soft1, result.score_soft2)
for employee in result.employees:
    print(employee.full_name, employee.tasks)  # ordered list of task ids
```

`optimaru.task_assigning.demo.generate_demo_data()` makes a problem to try.

## Choose and weigh constraints

```python
from optimaru.task_assigning.constraints import CriticalPriorityTaskEndTimeCost, get_constraints, score

ta.constraint_info()        # every constraint with its default level and weight
picks = [CriticalPriorityTaskEndTimeCost(weight=8) if spec.name == "critical_priority_task_end_time_cost" else spec
         for spec in get_constraints()]
result = ta.solve(problem, time_limit_seconds=5.0, constraints=picks)

raw = ta.constraint_costs(result.to_core(), picks)     # raw costs per employee; takes the engine object
score(raw, picks)                                      # the score of those costs, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## The four levels in one score

The engine keeps two numbers, and `constraints.score()` returns them:

```
hard[0] -> hard, soft[0] -> medium, soft[1] and soft[2] -> soft
engine.hard = hard  * 10^9 + soft0      # the medium level folds below hard (belowHard(10^9))
engine.soft = soft1 * 10^7 + soft2      # squared_makespan_cost's default weight is 10^7
```

- `constraint_costs()` reports the first line as `medium_fold`.
- With `constraints=`, `soft1` is the whole 10^7 units of your soft `squared_makespan_cost` picks, and `soft2` the rest of the soft level.
- The levels stay apart while there are fewer than 10^9 unassigned tasks, the weighted end times (`soft2`) stay below 10^7 and the squared ones (`soft1`) below 9 x 10^8.
- `SquaredMakespanCost(exponent=2)` leaves the exact range of a double from an end time of about 173 minutes. A soft level beyond int64 raises `OverflowError`.
- Hard penalties above about 9.2 x 10^9 units saturate. Keep `RequiredSkillCost` at weight 1, and give a soft constraint you make hard a small weight: `SquaredMakespanCost(level="hard", weight=1)`.

## The engine object

`to_core()` gives the compiled `TaskAssigningSolution`, which `solve` solves in place. References there are indexes into its lists:

```python
core = problem.to_core()
ta.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score)
TaskAssigningSolutionModel.from_core(core)     # back to a model
```

## Solver settings

`ta.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = ta.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = ta.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit.

## JSON in, JSON out

```python
from optimaru.task_assigning import solve_request
from optimaru.task_assigning.models import TaskAssigningRequest

request = TaskAssigningRequest.model_validate_json(text)  # or TaskAssigningRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)). `predecessor_weight` also keeps the order of the tasks:

```python
from optimaru.task_assigning.constraints import DisruptionCost

keep = DisruptionCost(reference=result, weight=100, predecessor_weight=0.5)
again = ta.solve(problem, constraints=[*get_constraints(), keep])
ta.disruption(again, result)        # DisruptionReport(changed=..., by_unit={employee id: ...}, reordered=...)
```

## Parameters and their costs

A task type's `required_skills` and a task's `priority` of `"MAJOR"` or `"CRITICAL"` act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs).
