# optimaru.tournament_scheduling (Python)

How to call the tournament solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a schedule

```python
from optimaru import tournament_scheduling as ts
from optimaru.tournament_scheduling.models import generate_demo_data

schedule = generate_demo_data()  # the demo instance: 7 teams, 18 days x 4 slots, 12 unavailable days
result = ts.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_soft)  # 0, -1.54919 (feasible, 6 teams x 12 assignments)
```

`solve` takes a `models.TournamentScheduleModel` (left as it was; a new, solved model is returned) or the engine object, a `TournamentSchedule` (solved in place).

- **score_hard** = `-(team conflicts + unavailable days used)`. 0 means every rule holds.
- **score_soft** = `-(1,000,000 x medium cost + soft cost)`. `-1195232.56` is a medium cost of 1.19523 and a soft cost of 2.56.

## Choose and weigh constraints

```python
from optimaru.tournament_scheduling.constraints import AssignmentCountImbalanceCost, get_constraints, score

ts.constraint_info()      # every constraint with its default level and weight
picks = [
    AssignmentCountImbalanceCost(level="soft") if spec.name == "assignment_count_imbalance_cost" else spec
    for spec in get_constraints()
]
result = ts.solve(schedule, time_limit_seconds=1.0, constraints=picks)

raw = ts.constraint_costs(result.to_core())     # raw costs: one per team, or one total
score(raw, picks)                               # the score of those costs, without solving
```

`constraint_costs` and `calculate_score` take the engine object: convert a model with `to_core()`. [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

Unavailability entries are refused with `ValueError` when your `constraints=` leave `team_unavailability_cost` out: [Parameters and their costs](../README.md#parameters-and-their-costs).

## Solver settings

`ts.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = ts.SolverConfig()
config.stop.step_limit = 1_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
result = ts.solve(schedule, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `acceptance.late_acceptance_size` 0 is automatic: 8 per slot, between 400 and 3200.

## JSON in, JSON out

```python
from optimaru.tournament_scheduling import solve_request
from optimaru.tournament_scheduling.models import TournamentScheduleRequest

request = TournamentScheduleRequest.model_validate_json(text)  # or TournamentScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

`solved` is a new `TournamentScheduleModel`. [One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Demo data

`models.generate_demo_data()` returns the same instance on every call: 7 teams, 18 days of 4 slots, 12 unavailable days. `models.demo_data()` is its older name and still works.
