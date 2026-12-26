# optimaru.meeting_scheduling (Python)

How to call the meeting solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a schedule

```python
from optimaru import meeting_scheduling as ms

schedule = ms.generate_demo_data()  # the demo instance (24 meetings, 160 grains)
result = ms.solve(schedule, time_limit_seconds=10.0, random_seed=42)
raw = ms.constraint_costs(result)
medium = sum(sum(e["costs"]) * e["weight"] for e in raw.values() if e["level"] == "medium")
print(result.score, medium)

for a, v in zip(result.meeting_assignments, result.assignment()):
    pos, room = result.time_grain_pos_of(v), result.room_index_of(v)
    print(result.meetings[a.meeting].topic, result.time_grains[pos].id, result.rooms[room].name)
```

`solve` takes the engine object, a `MeetingSchedule` (solved in place and returned), or a `models.MeetingScheduleModel` (left as it was; a new, solved model with `score_hard` and `score_soft` is returned).

- **hard** = `-(hard cost)`. 0 means every hard rule holds.
- **soft** = `-(1,000,000 x medium cost + soft cost)`.

Meeting models check that every `grain_room` is in range. The engine object does not: a value out of range in `set_assignment` can crash the process.

## Choose and weigh constraints

```python
from optimaru.meeting_scheduling.constraints import MeetingOverlapCost, RoomConflictCost, get_constraints, score

ms.solve(schedule, time_limit_seconds=1.0, constraints=[RoomConflictCost(), MeetingOverlapCost(weight=100)])
raw = ms.constraint_costs(schedule)       # re-priced in pure Python, no re-solve:
score(raw), score(raw, [RoomConflictCost(), MeetingOverlapCost(weight=100)])
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping (clip=True: only the overlap beyond 8 grains counts, squared).
score(raw, [*get_constraints(), MeetingOverlapCost(weight=1, exponent=2, offset=8)])
```

`ms.constraint_info()` lists every constraint with its default level and weight. `constraint_costs` and `calculate_score` take the engine object: convert a model with `to_core()`. [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

A field that acts only through a cost (`capacity`, the attendee lists) is refused with `ValueError` when your `constraints=` leave all of its costs out: [Parameters and their costs](../README.md#parameters-and-their-costs).

## Solver settings

`ms.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = ms.SolverConfig()
config.stop.step_limit = 1_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
ms.solve(ms.generate_demo_data(), config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `acceptance.late_acceptance_size` 0 is automatic: 128 per meeting, between 3200 and 6400.

## JSON in, JSON out

```python
from optimaru.meeting_scheduling import solve_request
from optimaru.meeting_scheduling.models import MeetingScheduleRequest

request = MeetingScheduleRequest.model_validate_json(text)  # or MeetingScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

`solved` is a new `MeetingScheduleModel`. [One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Demo data

`ms.generate_demo_data()` returns the same instance on every call: 24 meetings of 2 to 4 hours, 20 people, 3 rooms, 4 days of 40 grains. `models.generate_demo_data()` is the same as a pydantic model. `demo_data()` is the older name of both and still works.
