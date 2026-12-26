# optimaru.conference_scheduling (Python)

How to call the conference solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a schedule

```python
from optimaru import conference_scheduling as cs

schedule = cs.generate_demo_data()  # the demo instance (15 talks / 6 slots / 5 rooms)
cs.solve(schedule, time_limit_seconds=10.0, random_seed=42)
print(schedule.score)  # e.g. 0hard/-57990soft
print(cs.constraint_costs(schedule)["content_conflict_cost"]["costs"])  # raw, before the weight
```

`solve` takes the engine object, a `ConferenceSchedule` (solved in place and returned), or a `models.ConferenceScheduleModel` (left as it was; a new, solved model is returned).

- **hard** = `-(weight x minutes of every hard constraint)`. 0 means every rule holds.
- **soft** = `rewards - penalties`, in weighted minutes.

| Function | What it gives |
|---|---|
| `calculate_score(schedule, constraints=None)` | the score of a `ConferenceSchedule`, without solving |
| `constraint_costs(schedule, constraints=None)` | the raw total of every constraint, before weight and level; a reward's is 0 or less |
| `constraint_info()`, `list_constraints()` | the constraints with their default levels and weights; their names |
| `disruption(solved, reference)` | how far a solved model moved from an earlier one, by the `(timeslot id, room id)` the talks left |

## Choose and weigh constraints

```python
from optimaru.conference_scheduling.constraints import ContentConflictCost, get_constraints, score

cs.constraint_info()
# [ConstraintInfo(name='talk_type_incompatibility_cost', default_level='hard',
#                 default_weight=100000.0, level_flippable=True, reward=False,
#                 default_enabled=True), ...]
picks = [ContentConflictCost(weight=500) if c.name == "content_conflict_cost" else c for c in get_constraints()]
cs.solve(schedule, time_limit_seconds=5.0, constraints=picks)
raw = cs.constraint_costs(schedule)       # re-priced in pure Python, no re-solve:
score(raw), score(raw, picks)
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping of the total (clip=True: only the minutes beyond 60 count, squared).
score(raw, [ContentConflictCost(), ContentConflictCost(weight=1, exponent=2, offset=60)])
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`. On a reward, an offset rewards only the part beyond it; with `clip=False` it adds the offset to the reward.

A field that acts only through a cost (tags, `unavailable_timeslots`, `favorite_count`, ...) is refused with `ValueError` when your `constraints=` leave all of its costs out: [Parameters and their costs](../README.md#parameters-and-their-costs).

## Solver settings

`cs.SolverConfig` holds every setting of the engine; `models.SolveConfig` is the same as a pydantic model. Pass either as `config=`:

```python
config = cs.SolverConfig()
config.stop.step_limit = 100_000        # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
cs.solve(cs.generate_demo_data(), config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. The [guide](README.md#how-it-searches) lists the settings of this use case.

## JSON in, JSON out

`models` holds the pydantic models of the problem. `ConferenceScheduleModel.from_core(schedule)` and `to_core()` convert between them and the engine objects.

```python
from optimaru.conference_scheduling import solve_request
from optimaru.conference_scheduling.models import ConferenceScheduleRequest

request = ConferenceScheduleRequest.model_validate_json(text)  # or ConferenceScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

`solved` is a new `ConferenceScheduleModel`. [One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Demo data

`generate_demo_data()` returns the same conference on every call: 2 lab and 13 breakout talks, 6 timeslots in one day, 5 rooms, 12 speakers.
