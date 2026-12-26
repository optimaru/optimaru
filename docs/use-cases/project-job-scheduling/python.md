# optimaru.project_job_scheduling (Python)

How to call the project job scheduling solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import project_job_scheduling as pj
from optimaru.project_job_scheduling.models import ProjectJobScheduleModel

problem = ProjectJobScheduleModel.model_validate(data)      # data: the problem as JSON
result = pj.solve(problem, time_limit_seconds=10.0, random_seed=42)   # a new model
print(result.score_hard, result.score_medium, result.score_soft)
for allocation in result.allocations:
    print(allocation.job_id, allocation.execution_mode_id, allocation.delay, allocation.start_date, allocation.end_date)
```

`optimaru.project_job_scheduling.demo.generate_demo_data()` makes a problem to try.

## Choose and weigh constraints

```python
from optimaru.project_job_scheduling.constraints import ProjectDelayCost, get_constraints, score

pj.constraint_info()        # every constraint with its default level and weight
picks = [ProjectDelayCost(level="soft") if spec.name == "project_delay_cost" else spec for spec in get_constraints()]
result = pj.solve(problem, time_limit_seconds=5.0, constraints=picks)      # a day of delay = a day of makespan

raw = pj.constraint_costs(result.to_core(), picks)     # one raw total per constraint; takes the engine object
score(raw, picks)                                      # the score of those costs, without solving
```

`score()` returns the engine's two numbers, `(hard, medium * 10**9 + soft)`. [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## The engine object

`to_core()` gives the compiled `ProjectJobSchedule`, which `solve` solves in place. References there are indexes into its lists:

```python
core = problem.to_core()
pj.solve(core, time_limit_seconds=5.0, random_seed=42)
print(core.score)
ProjectJobScheduleModel.from_core(core)     # back to a model
```

Mode and delay are one number there, `mode_delay = delay * max_mode_count + mode_slot`, and -1 is unassigned. A job with fewer modes reads the slot modulo its own number of modes, so several numbers can mean the same choice.

## Solver settings

`pj.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = pj.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = pj.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. A pinned allocation without a mode gets the job's first mode and delay 0.

## JSON in, JSON out

```python
from optimaru.project_job_scheduling import solve_request
from optimaru.project_job_scheduling.models import ProjectJobScheduleRequest

request = ProjectJobScheduleRequest.model_validate_json(text)  # or ProjectJobScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.project_job_scheduling import disruption, solve
from optimaru.project_job_scheduling.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

## Parameters and their costs

A project's `release_date` and `critical_path_duration`, and a resource's `renewable=False`, act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs).
