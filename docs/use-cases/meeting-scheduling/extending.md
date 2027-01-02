# Meeting scheduling: adding a constraint, step by step

Add a constraint to the meetings in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `lateStartCost`: for every meeting, the time grains between the first grain of its day and its start. It fills the mornings and keeps the afternoons free. The figures below were measured on 0.20.0.

## How a schedule is scored

- A **unit** is one (time grain, room) cell; its **members** are the meetings that start there. A move changes one or two meetings, so only the cells they leave and join are scored again.
- Some constraints judge a meeting by its own cell and keep one cost per cell. The others compare meetings in different cells, so they are **global**: one total each.
- Every solve searches on an **assembly**: one component per constraint (`cpp/ms/score/constraint/`), kept current move by move. It is the default one, or the ones you pass as `constraints=`. The search is the same for both.
- The full recompute, `ScoreCalculator::score()` in `cpp/ms/score/calculation/score_calculator.cpp`, scores a finished schedule with the same components, built from nothing. It gives `calculate_score` and the final score of a default solve. The tests compare the incremental score with a fresh one.
- `tests/meeting_scheduling/cpp/ms_reference.hpp` counts the default score a second way, without the components. `ms_plugin_test` compares the default assembly with it on random plans.

## 1. Change a constraint that exists

```python
import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.constraints import MeetingOverlapCost, RoomChangeCost, get_constraints

schedule = ms.generate_demo_data()
changed = {"meeting_overlap_cost", "room_change_cost", "larger_room_capacity_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    MeetingOverlapCost(weight=40),                                      # heavier (default 10)
    RoomChangeCost(level="medium"),                                     # soft by default
]                                                                       # larger_room_capacity_cost: dropped
ms.solve(schedule, time_limit_seconds=10, constraints=picks)            # solves in place
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.meeting_scheduling.constraints import score

raw = ms.constraint_costs(schedule, picks)  # raw cost of every constraint: per cell, or one total
print(score(raw, picks))                    # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

[`score/constraint/common.hpp`](../../../optimaru/meeting_scheduling/cpp/ms/score/constraint/common.hpp) has the bases. Pick one by what the constraint compares:

| The constraint compares | Base | You write |
| --- | --- | --- |
| a meeting with its own cell (its time, its room) | `PerAssignmentConstraint`, one cost per cell | `assignmentCost(schedule, unit, assignmentIndex)` |
| two meetings, wherever they are | `AssignmentPairConstraint`, global | `marginal(schedule, assignmentIndex, unit)`: what this meeting adds against every other placed meeting (`placedUnit()` says where each one is) |
| two meetings that share an attendee | `AttendanceArcConstraint`, global | the same `marginal`, over `arcsOf(meeting)` |

The example reads the start only, so it is the first.

**1. The component**, `optimaru/meeting_scheduling/cpp/ms/score/constraint/late_start_cost.hpp`:

```cpp
#ifndef MS_SCORE_CONSTRAINT_LATE_START_COST_HPP
#define MS_SCORE_CONSTRAINT_LATE_START_COST_HPP

#include <algorithm>

#include "ms/score/constraint/common.hpp"

namespace ms {

// Off by default (weight 0). How late in its day each meeting starts. Raw cost per meeting = the
// grains between the first grain of that day and its starting grain.
struct LateStartCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LateStartCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("lateStartCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int /*assignmentIndex*/) const override {
        const TimeGrain& start = schedule.timeGrains[schedule.timeGrainPosOf(unit)];
        int firstMinute = start.startingMinuteOfDay;
        for (const TimeGrain& grain : schedule.timeGrains) {
            if (grain.dayOfYear == start.dayOfYear)
                firstMinute = std::min(firstMinute, grain.startingMinuteOfDay);
        }
        return static_cast<double>((start.startingMinuteOfDay - firstMinute) /
                                   kGrainLengthInMinutes);
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_LATE_START_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `late_start_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`.
- The weight is in units of that level. The engine applies the 10^6 of the medium level (`kMediumFold` in `domain.hpp`), so no weight carries it.
- A hard constraint returns whole numbers: a hard contribution is rounded per cell.

**2. The Python spec**, `optimaru/meeting_scheduling/_constraints/late_start_cost.py`:

```python
from ..._constraint import Constraint


class LateStartCost(Constraint):
    """How late in its day each meeting starts, in time grains. Default: soft, weight 0 (off)."""

    name = "late_start_cost"
    label_en = "Late start in the day"
    label_ko = "늦은 시작 시각"
    description_en = (
        "For each meeting, the time grains between the first grain of the day it starts on and its starting "
        "grain, summed. One unit of cost is one grain; 0 means every meeting starts with the first grain of "
        "its day."
    )
    description_ko = (
        "회의마다 그날의 첫 그레인부터 시작 그레인까지의 그레인 수를 더합니다. "
        "그레인 하나가 비용 1이며, 0이면 모든 회의가 그날의 첫 그레인에 시작합니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=meeting_scheduling
uv sync                                    # rebuilds optimaru.meeting_scheduling._core
```

The build also rewrites `optimaru/meeting_scheduling/_catalog.py`, which imports the class and makes its instance `late_start_cost`. Commit that file with yours.

```python
from optimaru.meeting_scheduling.constraints import LateStartCost

others = [spec for spec in get_constraints() if spec.name != "late_start_cost"]
picks = [*others, LateStartCost(weight=5)]
config = ms.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
schedule = ms.generate_demo_data()
ms.solve(schedule, config=config, constraints=picks)
print(sum(ms.constraint_costs(schedule, picks)["late_start_cost"]["costs"]))
```

On the demo this prints 214 grains. A default solve of the same length leaves 295.

The constraint is already incremental: when a meeting moves, the base asks `assignmentCost` once for the cell it leaves and once for the cell it joins.

## 3. Check it

**A test file of its own**, `tests/meeting_scheduling/test_late_start_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""late_start_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.constraints import LateStartCost, get_constraints, score


def schedule(starts):
    """Two meetings of 2 grains, on two days of 8 grains, each in a room of its own."""
    grains = [ms.TimeGrain(f"G{i}", i, 100 + i // 8, 8 * 60 + 15 * (i % 8)) for i in range(16)]
    rooms = [ms.Room("R0", capacity=5), ms.Room("R1", capacity=5)]
    meetings = [ms.Meeting(f"M{i}", duration_in_grains=2) for i in range(2)]
    assignments = [
        ms.MeetingAssignment(f"M{i}", i, grain_room=-1 if start is None else start * len(rooms) + i)
        for i, start in enumerate(starts)
    ]
    return ms.MeetingSchedule([], grains, rooms, meetings, assignments)


@pytest.mark.parametrize(
    ("starts", "cost"),
    [
        ((2, 8), 2),  # 2 grains into day 1, and the first grain of day 2
        ((0, 11), 3),
        ((0, 8), 0),
    ],
)
def test_the_cost_by_hand(starts, cost):
    assert sum(ms.constraint_costs(schedule(starts))["late_start_cost"]["costs"]) == cost


def test_it_counts_once_it_has_a_weight():
    raw = ms.constraint_costs(schedule((2, 8)))
    others = [spec for spec in get_constraints() if spec.name != "late_start_cost"]
    assert score(raw, [*others, LateStartCost(weight=5)]).soft == score(raw, others).soft - 10


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "late_start_cost"]
    config = ms.SolverConfig()
    config.stop.step_limit = 5_000
    picks = [*others, LateStartCost(weight=5)]
    solved = ms.solve(schedule((None, None)), config=config, constraints=picks, full_assert=True)
    # One meeting opens day 1, the other day 2.
    assert sum(ms.constraint_costs(solved)["late_start_cost"]["costs"]) == 0
```

```sh
uv run pytest -q tests/meeting_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=meeting_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

The other tests find the new constraint by themselves. `ms_plugin_test` walks at random and solves with every constraint at a weight, and compares each score, and the previewed one, with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `ms.constraint_info()`, and a line to `CHANGELOG.md`.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ms.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

The assembly prices a change of one meeting's cell without making it. A swap of two meetings is made, and undone when it is rejected.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per meeting | `PerAssignmentConstraint` | one `assignmentCost` call per cell | step 2 |
| a sum over pairs of meetings | `AssignmentPairConstraint` | one pass over the other placed meetings | the sketch below |
| a sum over pairs of meetings that share grains (of one room, or of the calendar) | a `GrainOccupancyConstraint` that names a total the shared `GrainOccupancy` keeps | one pass over the moved meeting's own grains | [`meeting_overlap_cost.hpp`](../../../optimaru/meeting_scheduling/cpp/ms/score/constraint/meeting_overlap_cost.hpp) |
| a sum over pairs that share an attendee | `AttendanceArcConstraint` | one pass over the arcs of the moved meeting | `AttendanceArcs::marginal()` in [`common.hpp`](../../../optimaru/meeting_scheduling/cpp/ms/score/constraint/common.hpp), which prices the built-in constraints in one pass |

A pair constraint writes one loop. `placedUnit()` says where every other meeting is, never the one being priced. This `marginal` counts the grains two meetings overlap:

```cpp
    std::int64_t marginal(const MeetingSchedule& schedule, int assignmentIndex,
                          int unit) const override {
        int start = 0;
        int end = 0;
        detail::spanOf(schedule, unit, assignmentIndex, start, end);
        std::int64_t grains = 0;
        const int count = static_cast<int>(schedule.meetingAssignments.size());
        for (int other = 0; other < count; ++other) {
            const int otherUnit = placedUnit(other);
            if (other == assignmentIndex || otherUnit < 0) continue;
            int otherStart = 0;
            int otherEnd = 0;
            detail::spanOf(schedule, otherUnit, other, otherStart, otherEnd);
            grains += ScoreCalculator::overlapGrains(start, end, otherStart, otherEnd);
        }
        return grains;
    }
```

- **`marginal()` gives the same number** when a meeting leaves a cell as when it joined. `full_assert` (step 3) checks it.
- **A new total in `GrainOccupancy`** (`common.hpp`) is added there twice: kept in `join()` and `leave()`, and worked out for a change in `previewed()`. A `GrainOccupancyConstraint` reports both.
- **Answer previews.** One constraint with a weight that cannot price a change before it is made sends every move back to being made and undone. The bases answer. A global of your own returns true from `supports_change_preview()` and writes `change_preview_cost(schedule, assignmentIndex, from_unit, to_unit)`: its total after the change. The meeting is still in the cell it leaves when this is asked, so leave it out of what you count.
- **Weight 0.** A constraint with a cost per cell costs a move nothing at weight 0. One that reads `GrainOccupancy` or `AttendanceArcs` still costs that shared pass.
- **Keep raw costs whole numbers**, so that sums stay exact: `static_cast<double>` of an integer.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

**Compute once per solve.** The term of step 2 walks all 160 time grains on every call. Build a table in `on_reset()` instead, which runs when the solve starts. Call the base's `on_reset()` first: it refuses a schedule that `ScoreCalculator::prepare()` has not seen. In the header, with `<map>` and `<vector>` included:

```cpp
    void on_reset(const MeetingSchedule& schedule) override {
        PerAssignmentConstraint::on_reset(schedule);
        grainsIntoDay_ = grainsIntoDay(schedule);
    }
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int /*assignmentIndex*/) const override {
        return static_cast<double>(grainsIntoDay_[schedule.timeGrainPosOf(unit)]);
    }

    // Per time grain position: the grains since the first grain of its day.
    static std::vector<int> grainsIntoDay(const MeetingSchedule& schedule) {
        std::map<int, int> firstMinute;  // day of year -> its earliest starting minute
        for (const TimeGrain& grain : schedule.timeGrains) {
            const auto [day, isNew] =
                    firstMinute.emplace(grain.dayOfYear, grain.startingMinuteOfDay);
            if (!isNew) day->second = std::min(day->second, grain.startingMinuteOfDay);
        }
        std::vector<int> grains;
        grains.reserve(schedule.timeGrains.size());
        for (const TimeGrain& grain : schedule.timeGrains) {
            grains.push_back((grain.startingMinuteOfDay - firstMinute[grain.dayOfYear]) /
                             kGrainLengthInMinutes);
        }
        return grains;
    }

private:
    std::vector<int> grainsIntoDay_;
```

At weight 5 this takes a solve from 1.63 to 2.95 million steps per second, with the same score.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- `score()` in `tests/meeting_scheduling/cpp/ms_reference.hpp`. Add the cost there, without calling the component. `ms_plugin_test` fails until both agree.
- `ms_plugin_test.cpp`: the soft score 30 of the hand instance in `verifyMediumLevel()`, and a line for the new constraint in `verifyCatalog()`. Add a positive and a zero case to `verifyRawCostsByHand()`.
- `test_constraint_specs.py`: the raw costs of `test_the_attendance_clash_raw_costs` (2 in cell 5).
- The tables in [README.md](README.md), [python.md](python.md) and `_core.pyi`.
- The published results of [`benchmarks/meeting-scheduling`](../../../benchmarks/meeting-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.constraints import get_constraints

steps = 5_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    schedule = ms.generate_demo_data()
    config = ms.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    ms.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  {schedule.score}")
```

Both lines end on the same score.

Measured on the demo (24 meetings, 480 cells), 5 million steps, one thread of an Apple M4 Max, median of five runs, 0.20.0:

| Solve | Million steps per second |
| --- | --- |
| default, twelve constraints | 3.11 |
| picks, twelve constraints | 3.15 |
| picks, twelve constraints and the example at weight 0 | 3.15 |
| picks, twelve constraints and the example at weight 5 | 1.63 |
| picks, twelve constraints and the example with the table of step 4 at weight 5 | 2.95 |
| default, thirteen constraints (step 5) | 2.98 |

**What it buys**: compare the scores at the same budget over several seeds, before and after. `ms_quality_bench` runs the default solve, so it measures a constraint after step 5:

```sh
uv run --project benchmarks/meeting-scheduling/cpsat \
    meeting-scheduling-dump-instances /tmp/ms   # the comparison instances
cmake --build build --target ms_quality_bench
./build/meeting_scheduling/ms_quality_bench /tmp/ms/large.mstxt 1 10     # instance, seed, seconds
```

- It prints the hard, medium and soft totals, every raw cost that is not 0 and an estimate of the moves per second.
- `meeting-scheduling-dump-instances` writes the instances of the CP-SAT comparison (`small`, `medium`, `demo`, `large`, `xlarge`).
- Build the tree before and after the change into two build directories, and run the two binaries in turn on the same instances and seeds.

Against CP-SAT: `uv run meeting-scheduling-compare --seconds 10 --workers 8` in `benchmarks/meeting-scheduling/cpsat` ([README](../../../benchmarks/meeting-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ms/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/meeting_scheduling/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/meeting-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/meeting_scheduling/cpp/ms_plugin_test.cpp`, `test_constraint_specs.py` | | | | expected scores, cases |
| `tests/meeting_scheduling/cpp/ms_reference.hpp` | | | | the same cost |
| `benchmarks/meeting-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
