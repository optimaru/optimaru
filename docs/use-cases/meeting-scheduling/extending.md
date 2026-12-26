# Meeting scheduling: adding a constraint, step by step

Add a constraint to the meetings in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its twelve constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests that work a case out by hand or list the constraints |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `lateStartCost`: for every meeting, the time grains between the first grain of its day and its start. It fills the mornings and keeps the afternoons free. The figures below were measured on 0.20.0.

## How a schedule is scored

- A **unit** is one (time grain, room) cell; its **members** are the meetings that start there. A move changes one or two meetings, so only the cells they leave and join are scored again.
- Five of the twelve constraints judge a meeting by its own cell and keep one cost per cell. The other seven compare meetings in different cells, so they are **global**: one total each.
- Every solve searches on an **assembly**: one component per constraint (`cpp/ms/score/constraint/`), kept current move by move. It is the default one, or the ones you pass as `constraints=`. The search is the same for both.
- `ScoreCalculator` (`cpp/ms/score/calculation/score_calculator.cpp`) computes the default score from nothing. It gives `calculate_score` and the final score of a default solve. `ms_plugin_test` checks the default assembly against it.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): lateStartCost — how late in its day each
// meeting starts, which keeps the afternoons free. Raw cost per meeting = the
// grains between the first grain of the day it starts on and its starting
// grain; 0 = the meeting starts with the first grain of its day.
struct LateStartCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LateStartCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("lateStartCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int /*assignmentIndex*/) const override {
        const TimeGrain& start = schedule.timeGrains[schedule.timeGrainPosOf(unit)];
        int firstMinute = start.startingMinuteOfDay;  // of the first grain of that day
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

**2. The assembly**, `cpp/ms/constraints.hpp`: include the header, and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<LateStartCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score. The catalog lists the constraints with a cost per cell first, so this one is the sixth row, not the last.

**3. The Python spec**, `optimaru/meeting_scheduling/_constraints/late_start_cost.py`:

```python
from ..._constraint import Constraint


class LateStartCost(Constraint):
    """How late in its day each meeting starts. Opt-in: soft, weight 0.

    Keeps the afternoons free: a meeting that opens its day costs nothing."""

    name = "late_start_cost"
    label_en = "Late start in the day"
    label_ko = "늦은 시작 시각"
    description_en = (
        "For each meeting, the time grains between the first grain of the day it starts on and its starting "
        "grain, summed. One unit of cost is one grain; 0 means every meeting starts with the first grain of "
        "its day."
    )
    description_ko = (
        "회의마다 시작하는 날의 첫 그레인부터 회의의 시작 그레인까지의 그레인 수를 더합니다. "
        "그레인 1개가 비용 1이며, 0이면 모든 회의가 그날의 첫 그레인에 시작합니다."
    )
```

**4. Its default instance**, in `optimaru/meeting_scheduling/constraints.py`: the import `from ._constraints.late_start_cost import LateStartCost`, `late_start_cost = LateStartCost()` with the other instances, that instance in `_DEFAULTS` after `larger_room_capacity_cost`, and both names in `__all__`.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=meeting_scheduling
uv sync                                    # rebuilds optimaru.meeting_scheduling._core
```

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

**A case worked out by hand**, in `verifyPartialAssemblies()` of `tests/meeting_scheduling/cpp/ms_plugin_test.cpp`:

```cpp
    {  // lateStartCost alone: two days of 8 grains. One meeting starts on the
        // third grain of day 1 (2 grains in), the other opens day 2 (0).
        MeetingSchedule s = makeBase(2, 8, {5, 5});
        addMeeting(s, 2, {}, {}, 2, 0);
        addMeeting(s, 2, {}, {}, 8, 1);
        DecomposedCalculator calculator;
        calculator.emplace<LateStartCost>(1.0);
        checkScore("lateStartCost alone", scoreWith(calculator, s), 0, -2.0);
    }
```

Add a positive and a zero case in `verifyRawCostsByHand()`: `checkRaw(..., "lateStartCost", 2.0)` and `0.0` on the same two meetings.

```sh
cmake -B build -DOPTIMARU_USE_CASES=meeting_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the thirteenth:

| File | What to add |
| --- | --- |
| `ms_plugin_test.cpp` | the two counts of 12 (`constraint_totals().size()`, and `rows.size()` in `verifyCatalog()`); the row is `rows[5]`, with the global ones one down. `rowIs()` expects a constraint that is on by default, so check the fields of the new row directly (`!rows[5].default_enabled`) |
| `tests/meeting_scheduling/test_constraint_specs.py` | the name, the instance, the row `("soft", 0.0, True, False, False)`, the name in `UNIT_CONSTRAINTS`, the weight in `test_weight_none_means_the_component_default`; in `test_the_attendance_clash_raw_costs` the raw cost, 2 in cell 5 |
| [README.md](README.md) | the row in the constraint table, equal to `ms.constraint_info()` |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.meeting_scheduling` | a plugin for it, also while it is off: its test compares its list with `ms.list_constraints()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ms.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a stale cost scores the same and nothing fails.

## 4. Make it cheaper per move

Most moves change the cell of one meeting, and most are rejected. The assembly prices such a change without making it. A swap of two meetings is made, and undone when it is rejected.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per meeting | `PerAssignmentConstraint` | one `assignmentCost` call per cell | step 2 |
| a sum over pairs of meetings | `AssignmentPairConstraint` | one pass over the other placed meetings | the sketch below |
| a sum over pairs of meetings that share grains (of one room, or of the calendar) | a `GrainOccupancyConstraint` that names a total the shared `GrainOccupancy` keeps | one pass over the moved meeting's own grains | [`meeting_overlap_cost.hpp`](../../../optimaru/meeting_scheduling/cpp/ms/score/constraint/meeting_overlap_cost.hpp) |
| a sum over pairs that share an attendee | `AttendanceArcConstraint` | one pass over the arcs of the moved meeting | `AttendanceArcs::marginal()` in [`common.hpp`](../../../optimaru/meeting_scheduling/cpp/ms/score/constraint/common.hpp), which prices the four built-in constraints in one pass |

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

**Compute once per solve.** The facts never change during a solve, and the term of step 2 walks all 160 time grains on every call. `on_reset()` runs when the solve starts, so the walk can become a table there. Call the base's `on_reset()` first: it refuses a schedule that `ScoreCalculator::prepare()` has not seen. In the header, with `<map>` and `<vector>` included:

```cpp
    // One table per solve: assignmentCost() below is then an array read.
    void on_reset(const MeetingSchedule& schedule) override {
        PerAssignmentConstraint::on_reset(schedule);
        grainsIntoDay_ = grainsIntoDay(schedule);
    }
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int /*assignmentIndex*/) const override {
        return static_cast<double>(grainsIntoDay_[schedule.timeGrainPosOf(unit)]);
    }

    // Per time grain position: the grains between the first grain of its day
    // and it.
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

Do this when every solve should use the constraint. `ms_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. The full recompute reads it as `kSoftWeight<LateStartCost>` (`kMediumWeight<>` and `kHardWeight<>` for the other levels, all in `common.hpp`). That fails to compile if the weight is not a whole number or the level is another one.

**2. The term**, in `cpp/ms/score/calculation/`. A member of `Breakdown` in `score_calculator.hpp`:

```cpp
    std::int64_t lateStartCost = 0;            // grains into the day at the start
```

In `score_calculator.cpp`, its weight in `Breakdown::softTotal()` (or `hardTotal()`, `mediumTotal()`):

```cpp
           kSoftWeight<RoomChangeCost> * roomChangeCost +
           kSoftWeight<LateStartCost> * lateStartCost;
```

The table at the start of `computeBreakdown()`, and the term in its first loop, which has the cell's grain position `pos`:

```cpp
    const std::vector<int> grainsIntoDay = LateStartCost::grainsIntoDay(schedule);
```

```cpp
        // 13. lateStartCost.
        b.lateStartCost += grainsIntoDay[pos];
```

**3. What states a score at the defaults**, and changes with it

- The row and the weights of step 3.
- `verifyMediumLevel()` in `ms_plugin_test.cpp`: its hand instance has 30 soft worked out for the twelve constraints.
- `ms_test.cpp`: add the constraint's own case, as `Breakdown` members are worked out by hand there.
- The tables and the counts ("twelve", "5 hard + 2 medium + 5 soft") in [README.md](README.md), [python.md](python.md), `constraints.py`, `__init__.py`, `_core.pyi`, `score_calculator.hpp`, `constraints.hpp` and `common.hpp`.
- `printBreakdown()` in `benchmarks/meeting-scheduling/cpp/ms_quality_bench.cpp`: add the row, or step 6 does not show the constraint.
- The published results of [`benchmarks/meeting-scheduling`](../../../benchmarks/meeting-scheduling) and `CHANGELOG.md`.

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
    python benchmarks/meeting-scheduling/dump_instances.py /tmp/ms    # the comparison instances
cmake --build build --target ms_quality_bench
./build/meeting_scheduling/ms_quality_bench /tmp/ms/large.mstxt 1 10     # instance, seed, seconds
```

- It prints the hard, medium and soft totals, every non-zero `Breakdown` member and an estimate of the moves per second.
- `dump_instances.py` writes the instances of the CP-SAT comparison (`small`, `medium`, `demo`, `large`, `xlarge`).
- Build the tree before and after the change into two build directories, and run the two binaries in turn on the same instances and seeds.

Against CP-SAT: `uv run meeting-scheduling-compare --seconds 10 --workers 8` in `benchmarks/meeting-scheduling/cpsat` ([README](../../../benchmarks/meeting-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ms/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `cpp/ms/constraints.hpp` | include, `emplace` | | | |
| `_constraints/late_start_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/meeting_scheduling/cpp/ms_plugin_test.cpp` | | cases, catalog, count | | the row, the medium hand instance |
| `tests/meeting_scheduling/test_constraint_specs.py` | | lists | | the row, the weights |
| `docs/use-cases/meeting-scheduling/README.md`, `python.md` | | table row | | defaults, counts |
| `cpp/ms/score/calculation/score_calculator.hpp`, `cpp/ms/score/calculation/score_calculator.cpp` | | | | member, weight, term |
| `tests/meeting_scheduling/cpp/ms_test.cpp` | | | | a case by hand |
| `benchmarks/meeting-scheduling/cpp/ms_quality_bench.cpp` | | | | breakdown row |
| external-solver, `benchmarks/meeting-scheduling` | | the plugin | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
