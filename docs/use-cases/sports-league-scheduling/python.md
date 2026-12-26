# optimaru.sports_league_scheduling (Python)

How to call the sports league solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a schedule

```python
from optimaru import sports_league_scheduling as sl

schedule = sl.generate_demo_data()  # the demo instance (14 teams/32 rounds/182 matches)
sl.solve(schedule, time_limit_seconds=10.0, random_seed=42, stop_at_first_feasible=True)
print(schedule.score)  # e.g. 0hard/-258302soft (value at the first feasible stop)
print(sum(sl.constraint_costs(schedule)["away_to_away_hop_cost"]["costs"]))  # raw km
```

- **hard** = `-(team conflicts + home runs + away runs + return matches in the next round)`. 0 means every rule holds.
- **soft** = `-(km travelled + 1000 x derbies on a workday)`.

`solve` takes a `LeagueSchedule` (solved in place and returned) or a `models.LeagueScheduleModel` (left as it was; a new, solved model is returned). A `LeagueSchedule` you solve again starts from the rounds it holds.

| Function | What it gives |
|---|---|
| `calculate_score(schedule, constraints=None)` | the score of a `LeagueSchedule`, without solving |
| `constraint_costs(schedule, constraints=None)` | the raw cost of every constraint, before weight and level: one per round for the first three, one total for the others |
| `constraint_info()`, `list_constraints()` | the constraints with their default levels and weights; their names |
| `disruption(solved, reference)` | how far a solved model moved from an earlier one |

## Choose and weigh constraints

```python
from optimaru.sports_league_scheduling.constraints import AwayToAwayHopCost, WorkdayClassicMatchesCost, get_constraints, score

sl.constraint_info()
# [ConstraintInfo(name='start_to_away_hop_cost', default_level='soft', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True), ...]
sl.solve(schedule, time_limit_seconds=1.0, constraints=[
    WorkdayClassicMatchesCost(weight=10_000) if spec.name == "workday_classic_matches_cost" else spec
    for spec in get_constraints()
])
raw = sl.constraint_costs(schedule)       # raw costs, re-priced in pure Python:
score(raw), score(raw, [WorkdayClassicMatchesCost(level="hard")])
# offset / clip shift the shaping (clip=True: only the km beyond 1000 count).
score(raw, [AwayToAwayHopCost(), AwayToAwayHopCost(weight=0.01, exponent=2, offset=1000)])
```

`clip=False` with an offset applies to every round, an empty one included, and is refused on a hard constraint. [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs.

A field that acts only through a cost (`classic_match`, `weekend_or_holiday`, `distance_to_team`) is refused with `ValueError` when your `constraints=` leave that cost out: [Parameters and their costs](../README.md#parameters-and-their-costs).

## Solver settings

`sl.SolverConfig` holds every setting of the engine; `models.SolveConfig` is the same as a pydantic model. Pass either as `config=`:

```python
config = sl.SolverConfig()
config.stop.step_limit = 1_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
sl.solve(sl.generate_demo_data(), config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `acceptance.late_acceptance_size` 0 is automatic: 32 per match, between 400 and 3200.

## JSON in, JSON out

`models` holds the pydantic models of the problem. `LeagueScheduleModel.from_core(schedule)` and `to_core()` convert between them and the engine objects.

```python
from optimaru.sports_league_scheduling import solve_request
from optimaru.sports_league_scheduling.models import LeagueScheduleRequest

request = LeagueScheduleRequest.model_validate_json(text)  # or LeagueScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

`solved` is a new `LeagueScheduleModel`. [One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Demo data

`generate_demo_data()` returns the same league on every call: 14 South American teams with measured distances, 32 rounds of which 9 are on weekends, and all 182 matches, 18 of them derbies. The C++ demo `sls_demo` draws other derbies, so its scores differ.
