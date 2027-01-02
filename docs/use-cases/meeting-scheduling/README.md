# Meeting scheduling

Give every meeting a start time and a room, so that no room or required attendee is booked twice, and meetings are early, spread out and in rooms that fit.

Derived from the Timefold Quickstarts `meeting-scheduling` example (Apache-2.0), translated and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import meeting_scheduling as ms

schedule = ms.generate_demo_data()
result = ms.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(result.score.hard, result.score.soft)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one number per meeting, `grain_room`: its start and its room together.

`grain_room = (position in time_grains) x (number of rooms) + (position in rooms)`, or None for a meeting that is not planned.

| Field | Meaning |
|---|---|
| time grain `grain_index` (>= 0) | the position on the time axis. A grain is 15 minutes. A meeting takes consecutive indices |
| time grain `day_of_year`, `starting_minute_of_day` | when the grain is |
| room `capacity` (0) | seats; 0 means no seats, not no limit |
| meeting `duration_in_grains` (1) | how many grains it takes |
| meeting `required_attendees`, `preferred_attendees` | positions in `people` |
| meeting `entire_group_meeting` (false) | information only; list the attendees too |
| `meeting_assignments`: `meeting` | what to plan: one entry per meeting. A meeting without one is not planned; one with two raises `ValueError` |
| assignment `pinned` (false) | the meeting keeps its `grain_room`; it must have one |

- An unplanned meeting costs nothing in the score.
- Two items with one id in the same list raise `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `overtime_cost` | `OvertimeCost` | hard | 1 | per meeting that runs past the calendar: its last grain index (not the overrun) |
| `room_capacity_cost` | `RoomCapacityCost` | hard | 1 | per meeting: `max(0, required + preferred attendees - room capacity)` seats |
| `day_crossing_cost` | `DayCrossingCost` | hard | 1 | per meeting: 1 when it ends on another day than it starts |
| `meeting_end_time_cost` | `MeetingEndTimeCost` | soft | 1 | per meeting: its last grain index |
| `larger_room_capacity_cost` | `LargerRoomCapacityCost` | soft | 1 | per meeting: the difference in seats to every larger room, summed. It fills the large rooms first |
| `room_conflict_cost` | `RoomConflictCost` | hard | 1 | grains two meetings overlap in the same room |
| `required_attendance_conflict_cost` | `RequiredAttendanceConflictCost` | hard | 1 | overlapping grains x attendees required at both meetings |
| `required_and_preferred_attendance_conflict_cost` | `RequiredAndPreferredAttendanceConflictCost` | medium | 1 | overlapping grains x attendees required at one and preferred at the other |
| `preferred_attendance_conflict_cost` | `PreferredAttendanceConflictCost` | medium | 1 | overlapping grains x attendees preferred at both |
| `consecutive_meetings_cost` | `ConsecutiveMeetingsCost` | soft | 100 | pairs of meetings with no grain between them (one starts right after the other ends) |
| `meeting_overlap_cost` | `MeetingOverlapCost` | soft | 10 | grains any two meetings overlap |
| `room_change_cost` | `RoomChangeCost` | soft | 1 | attendees whose next meeting starts within 2 grains in another room |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per (time grain, room) cell: meetings the reference plan started there that now start elsewhere or are unplanned ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard, medium or soft (`level=`).

**Medium** counts between hard and soft: one medium unit is 1,000,000 soft (`MEDIUM_SCALE`), and the soft score holds both. A weight is in units of the constraint's own level.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the cost of each (time grain, room) cell where the raw cost is per meeting or per cell, and the one total for the others. This also charges, on the hard level, every meeting that ends after grain 100:

```python
from optimaru.meeting_scheduling.constraints import MeetingEndTimeCost, get_constraints

ms.solve(schedule, constraints=[*get_constraints(), MeetingEndTimeCost(level="hard", offset=100)])
```

## How it searches

- **Start**: meetings are placed one by one, in list order, each at its best time and room.
- **Moves**: change the start and room of one meeting, swap those of two, ruin and recreate. The use case has no move of its own.
- `selection.day_fit_value_probability` (0.8): how often a change draws a start from which the meeting ends on the same day.
- `strategies.ruin_recreate_weight` (0.0002) and `strategies.ruin_recreate_max_ruin` (12): how often a small ruin and recreate is one of the moves, and how many meetings it takes out.

These were tuned on the benchmark's instances. The comments in `cpp/ms/solver.hpp` list what was tried and rejected; read them before tuning again.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). It takes the pydantic model, so use `models.generate_demo_data`; `ms.generate_demo_data` is the engine object.

```python
from optimaru.meeting_scheduling.models import generate_demo_data

problem = generate_demo_data()
solved = ms.solve(problem, time_limit_seconds=5.0, random_seed=42)
seeded = ms.with_initial_solution(problem, solved.model_dump(mode="json"))
result = ms.solve(seeded, time_limit_seconds=5.0, random_seed=43)
print(result.score_hard, result.score_soft)
```

- Pinned meetings keep the value they have on `problem`, whatever the solution says.
- `grain_room` holds positions. A solution that lists other time grains or rooms, or the same ones in another order, raises `ValueError`.

`recommend_placements` and `explain_placements` say what another start or room does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/meeting_scheduling/cpp/ms/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is `grain_room`), the medium scale |
| `score/constraint/` | one component per constraint; `common.hpp` has the shared bases |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished schedule built from nothing |
| `move/custom/` | the place for a move of your own, one per file ([Adding a move](../../adding-a-move.md)). The build registers it and gives it a switch in `custom_moves` |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `construction.difficulty` in its settings places the hardest meetings first |

Build and test:

```sh
OPTIMARU_USE_CASES=meeting_scheduling uv sync && uv run pytest -q tests/meeting_scheduling
cmake -B build -DOPTIMARU_USE_CASES=meeting_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Benchmark

[`benchmarks/meeting-scheduling`](../../../benchmarks/meeting-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances. In the latest run (2026-12-27, 30 s per solver, 20 instances) CP-SAT found a solution only for the five with 8 meetings: there the engine was better on 2, CP-SAT on 2, with 1 tie. The engine solved all 20 with hard 0.
