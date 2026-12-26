# optimaru.maintenance_scheduling (Python)

How to call the maintenance scheduling solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from datetime import date

from optimaru import maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.models import CrewModel, JobModel, MaintenanceScheduleModel

problem = MaintenanceScheduleModel(
    from_date=date(2026, 1, 5), to_date=date(2026, 2, 2),
    crews=[CrewModel(id="C1", name="North crew"), CrewModel(id="C2", name="South crew")],
    jobs=[
        JobModel(id="J1", name="Bridge", duration_in_days=5, ideal_end_date=date(2026, 1, 17), tags=["Downtown"]),
        JobModel(id="J2", name="Tunnel", duration_in_days=3, max_end_date=date(2026, 1, 24), tags=["Downtown"]),
    ],
)
solved = mnt.solve(problem, time_limit_seconds=1.0, random_seed=42)      # a new model
print(solved.score_hard, solved.score_soft)
for job in solved.jobs:
    print(job.name, job.crew_id, job.start_date, job.end_date)           # end_date is exclusive
```

At the default weights:

- **hard** = `-(min_start_date_cost + max_end_date_cost + crew_conflict_cost)`. 0 means every rule holds.
- **soft** = `-(before_ideal_end_date_cost + 1,000,000 x after_ideal_end_date_cost + 1,000 x tag_conflict_cost)`.

## Choose and weigh constraints

```python
from optimaru.maintenance_scheduling.constraints import TagConflictCost, get_constraints, score

mnt.constraint_info()      # every constraint with its default level and weight
picks = [TagConflictCost(weight=10_000) if spec.name == "tag_conflict_cost" else spec for spec in get_constraints()]
solved = mnt.solve(problem, time_limit_seconds=1.0, constraints=picks)

raw = mnt.constraint_costs(solved.to_core())    # {name: {"costs": [...], "weight": ..., "level": ..., ...}}
score(raw)                                      # the score of those costs, without solving
score(raw, [TagConflictCost(), TagConflictCost(weight=100, exponent=2, offset=10)])   # ... with other picks
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`mnt.SolverConfig` holds every setting of the engine; [`_core.pyi`](../../../optimaru/maintenance_scheduling/_core.pyi) lists them. Pass it as `config=`:

```python
config = mnt.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = mnt.solve(problem, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit.

## The engine object

`to_core()` gives the compiled schedule, which `solve` solves in place. Its dates are days since 1970-01-01:

```python
schedule = problem.to_core()                     # or mnt.generate_demo_data("SMALL") / ("LARGE")
mnt.solve(schedule, time_limit_seconds=1.0, random_seed=42)
print(schedule.score, schedule.assignment())     # crew_date per job
for i, job in enumerate(schedule.jobs):
    print(job.name, schedule.crew_index_of(job.crew_date), schedule.job_start_date(i), schedule.job_end_date(i))
MaintenanceScheduleModel.from_core(schedule)     # back to a model
```

`schedule.jobs` returns copies: write a plan with `schedule.set_assignment([...])`. `mnt.plus_business_days(start, days)` gives an end date.

## JSON in, JSON out

```python
from optimaru.maintenance_scheduling import solve_request
from optimaru.maintenance_scheduling.models import MaintenanceScheduleRequest

request = MaintenanceScheduleRequest.model_validate_json(text)   # or MaintenanceScheduleRequest(model_input=problem, time_limit_seconds=5.0)
solved = solve_request(request)                                  # a solved MaintenanceScheduleModel
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.maintenance_scheduling import disruption
from optimaru.maintenance_scheduling.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=100)]
again = mnt.solve(changed_problem, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

`by_unit` is keyed by the `(start_date, crew_id)` a job left. For a compiled schedule the reference is `models.disruption_reference(problem, solved)`.

## Parameters and their costs

A job field that acts only through a cost (`min_start_date`, `max_end_date`, `ideal_end_date`, `tags`) is refused with `ValueError` when your `constraints=` leave that cost out. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
