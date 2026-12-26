# Conference scheduling: adding a constraint, step by step

Add a constraint to the conference in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its 37 constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one term in the full recompute and in the tallies, one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests that work a case out by hand or list the constraints |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight and the weighted total |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `roomOverflowCost`: for every talk, the people who marked it as a favorite beyond the seats of its room, times the minutes of its timeslot. It keeps a popular talk out of a room that is too small. (`popularTalksRoomSizeCost` only compares talks with each other.) The figures below were measured on 0.20.0.

## How a schedule is scored

- A **unit** is one (timeslot, room) cell; its **members** are the talks in it. Most constraints compare talks in different cells, so all 37 are **global**: one total each for the whole schedule.
- Every solve searches on an **assembly**: one component per constraint (`cpp/cs/score/constraint/`). It is the default one, or the ones you pass as `constraints=`. The search is the same for both.
- The components do not compute anything. They read the **tallies**, `ConferenceTallies` in [`cpp/cs/score/calculation/tallies.cpp`](../../../optimaru/conference_scheduling/cpp/cs/score/calculation/tallies.cpp): the raw total of every constraint (one `Breakdown`), kept current from counters per timeslot for the talk that joins or leaves a cell.
- Each component names its member of `Breakdown`, and the engine reads and weighs the members directly (`raw_source()`).
- `ScoreCalculator::breakdownOfPrepared()` computes the same totals from nothing. `cs_plugin_test` and `cs_test` check the assembly against it.

## 1. Change a constraint that exists

```python
import optimaru.conference_scheduling as cs
from optimaru.conference_scheduling.constraints import ContentConflictCost, SpeakerMakespanCost, get_constraints

schedule = cs.generate_demo_data()
changed = {"content_conflict_cost", "speaker_makespan_cost", "language_diversity_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    ContentConflictCost(weight=500),                                    # heavier (default 100)
    SpeakerMakespanCost(level="hard"),                                  # soft by default
]                                                                       # language_diversity_cost: dropped
cs.solve(schedule, time_limit_seconds=10, constraints=picks)            # solves in place
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.conference_scheduling.constraints import score

raw = cs.constraint_costs(schedule, picks)  # raw cost of every constraint, one total each
print(score(raw, picks))                    # the score those picks give this schedule
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`. There is no medium level, and the three `*_diversity_cost` rewards stay soft.

## 2. A new constraint from one function

The term of a constraint is written twice: in full in `ScoreCalculator::breakdownOfPrepared()`, the reference of the tests, and for the talk that moves in `ConferenceTallies`. The component only says which member of `Breakdown` is its own. The term is a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the place of the term by what it reads:

| The term reads | In `breakdownOfPrepared()` | In `ConferenceTallies` | Constraints to copy |
| --- | --- | --- | --- |
| one talk, its timeslot and its room | the first loop, over the talks | `addUnaryUnits()` | `roomUnavailabilityCost`, the sixteen tag constraints |
| a count per timeslot, or a span per speaker | a counter filled in the first loop, summed after it | a counter and its running total (`applyCrowdDelta()`, `applySpeakerDays()`) | `crowdControlRiskCost`, `speakerMakespanCost` |
| two talks | the pair loop, which has `overlap`, `combined`, `sameDay` and the shared tag counts of the pair | `addPairUnits()`, from the counters per timeslot `applyAggregates()` keeps; only the speaker and prerequisite constraints walk short lists of talks | `contentConflictCost`, `themeTrackRoomChangeCost` |

In the tallies, a talk that joins must add exactly what the full recompute counts for it against the talks already placed, and take the same away when it leaves. `addUnaryUnits()` and `addPairUnits()` get the sign.

The example reads one talk and its room, so it is the first row.

**1. The term.** A member of `Breakdown` in `cpp/cs/score/calculation/score_calculator.hpp`, after `speakerMakespanCost`:

```cpp
    std::int64_t roomOverflowCost = 0;     // favorites beyond the capacity x duration
```

Its sum in `score_calculator.cpp`, in the first loop of `breakdownOfPrepared()`, which has `talk`, its room `r` and the timeslot's minutes `dur`:

```cpp
        // roomOverflowCost: the favorites that do not fit the room.
        const std::int64_t overflow = talk.favoriteCount - schedule.rooms[r].capacity;
        if (overflow > 0) b.roomOverflowCost += overflow * dur;
```

**2. The tallies**, `cpp/cs/score/calculation/tallies.cpp`, at the end of `addUnaryUnits()` (`units` is the timeslot's minutes with the sign of the change):

```cpp
    // roomOverflowCost: the favorites that do not fit the room.
    const std::int64_t overflow = s.talks[talk].favoriteCount - s.rooms[room].capacity;
    if (overflow > 0) b.roomOverflowCost += overflow * units;
```

**3. The component**, `optimaru/conference_scheduling/cpp/cs/score/constraint/room_overflow_cost.hpp`:

```cpp
#ifndef CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP
#define CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Soft, off by default (weight 0): roomOverflowCost — a talk that more people
// marked as a favorite than its room seats, weighed by the missing seats times
// the timeslot's duration.
// Raw cost (one global total) = the sum of (favorites beyond the room's
// capacity) x the timeslot's duration, per talk; 0 = no violation (every room
// seats all the favorites of its talks).
struct RoomOverflowCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RoomOverflowCost(double weight = kDefaultWeight)
        : BreakdownConstraint("roomOverflowCost", weight, kDefaultLevel,
                              &Breakdown::roomOverflowCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `room_overflow_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- Every `Breakdown` member is a whole number (`int64`), counted positive.
- A reward (a quantity to maximize) passes `-1` after its member and sets `reward = true; level_flippable = false;` in its constructor ([`language_diversity_cost.hpp`](../../../optimaru/conference_scheduling/cpp/cs/score/constraint/language_diversity_cost.hpp)).

**4. The assembly**, `cpp/cs/constraints.hpp`: include the header, and add one line to `defaultConstraints()` after `SpeakerMakespanCost` (hard constraints first, then soft penalties, rewards last):

```cpp
    assembly.emplace<RoomOverflowCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**5. The Python spec**, `optimaru/conference_scheduling/_constraints/room_overflow_cost.py`:

```python
from ..._constraint import Constraint


class RoomOverflowCost(Constraint):
    """A talk with more favorites than its room seats. Valued by missing seats × duration. Opt-in: soft, weight 0."""

    name = "room_overflow_cost"
    label_en = "Room overflow"
    label_ko = "방 수용 인원 초과"
    description_en = (
        "For each talk: the favorites beyond the capacity of its room, times the timeslot's duration in minutes. 0 "
        "means every room seats all the favorites of its talks."
    )
    description_ko = (
        "발표마다 즐겨찾기 수가 배정된 방의 수용 인원을 넘는 만큼에 시간대 길이(분)를 곱해 더합니다. 0이면 즐겨찾기 수가 "
        "방의 수용 인원을 넘는 발표가 없습니다."
    )
```

**6. Its default instance**, in `optimaru/conference_scheduling/constraints.py`: the import `from ._constraints.room_overflow_cost import RoomOverflowCost`, `room_overflow_cost = RoomOverflowCost()` with the other instances, that instance in `_DEFAULTS` after `speaker_makespan_cost` (the order of `defaultConstraints()`), and both names in `__all__`.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=conference_scheduling
uv sync                                    # rebuilds optimaru.conference_scheduling._core
```

```python
from optimaru.conference_scheduling.constraints import RoomOverflowCost

others = [spec for spec in get_constraints() if spec.name != "room_overflow_cost"]
picks = [*others, RoomOverflowCost(weight=1)]
config = cs.SolverConfig()
config.stop.step_limit = 200_000
config.run.random_seed = 1
schedule = cs.generate_demo_data()
cs.solve(schedule, config=config, constraints=picks)
print(cs.constraint_costs(schedule, picks)["room_overflow_cost"]["costs"][0])
```

On the demo this prints 183,960 seat-minutes. A default solve of the same length leaves 185,310. The gap is small because six of the 15 talks have more favorites than any room they may use has seats.

## 3. Check it

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/conference_scheduling/cpp/cs_plugin_test.cpp`. Its base has rooms of 100, 200 and 300 seats and timeslots of 60 minutes:

```cpp
    // roomOverflowCost: 250 favorites in r0 (100 seats) for the 60 minutes
    // of s0: 150 missing seats x 60. r2 (300 seats) holds them all.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0).favoriteCount = 250;
        checkRaw(c, {{"roomOverflowCost", 9000.0}}, "roomOverflowCost: 150 seats x 60");
        // Off by default, so the default assembly never scores it: once
        // with a weight.
        DecomposedCalculator weighted;
        weighted.emplace<RoomOverflowCost>(2.0);
        const Score score = scoreWith(weighted, c);
        check(score.hard == 0 && score.soft == -18000.0, "roomOverflowCost at weight 2: -18000");
        c.talks[0].slotRoom = c.slotRoomOf(0, 2);
        checkRaw(c, {}, "roomOverflowCost: 0 in a room that seats them");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=conference_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the 38th:

| File | What to add |
| --- | --- |
| `cs_plugin_test.cpp` | the row below in `verifyPartialAssemblies()`, after `SpeakerMakespanCost`; the check of "on by default" there becomes `rows[index].default_enabled == (item.weight > 0.0)`; the counts of 37 in `verifyConstraintTotals()` and `checkRaw()`, and 34 (the constraints that are not rewards) in `verifyGuards()` |
| `tests/conference_scheduling/test_constraint_specs.py` | `EXPECTED_NAMES`; `EXPECTED_INFO`, the row `("room_overflow_cost", "soft", 0.0, True, False, False)`; the count of 37 |
| [README.md](README.md) | the row in the constraint table, equal to `cs.constraint_info()` |
| `_core.pyi` | the counts in the docstrings of `list_constraints()` and `constraint_info()` |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.conference_scheduling` | a plugin for it, also while it is off: its test compares its list with `cs.list_constraints()` |

```cpp
            {"RoomOverflowCost", b.roomOverflowCost, 0.0, false, false,
             [](DecomposedCalculator& calc) { calc.emplace<RoomOverflowCost>(); }},
```

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
cs.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a stale total scores the same and nothing fails.

## 4. Make it cheaper per move

A move costs one update of the tallies, whatever was picked. A constraint adds its term to that update, and the example's term is one comparison. Next to the defaults, nothing is cheaper.

A component that keeps its own total does not need the tallies. That pays only in a pick list where **no** constraint reads them. The base is `optimaru::MemberChangeGlobalConstraint<ConferenceSchedule>`. Name it in the struct line and in the constructor, drop the `Breakdown` member from the constructor's arguments, include `<cstddef>`, `<cstdint>` and `<vector>`, and add:

```cpp
    // Once per solve: the total of the schedule the solve starts from. A unit
    // is one (timeslot, room) cell, its members the talks placed there.
    void reset(const ConferenceSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        total_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int talk : members_per_unit[unit])
                total_ += term(schedule, static_cast<int>(unit), talk);
        }
    }
    // Once per talk that joins or leaves a cell.
    void on_member_changed(const ConferenceSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int talk, bool joined) override {
        total_ += (joined ? 1 : -1) * term(schedule, unit, talk);
    }
    double cost() const override { return static_cast<double>(total_); }
    // At weight 0 (the default until step 5): send it no change, see below.
    bool idle_at_weight_zero() const override { return true; }

private:
    // Reads the facts only, so it does not need ScoreCalculator::prepare().
    static std::int64_t term(const ConferenceSchedule& schedule, int unit, int talk) {
        const std::int64_t missing = schedule.talks[talk].favoriteCount -
                                     schedule.rooms[schedule.roomIndexOf(unit)].capacity;
        if (missing <= 0) return 0;
        return missing * schedule.timeslots[schedule.timeslotIndexOf(unit)].durationInMinutes();
    }

    std::int64_t total_ = 0;
```

- **A leave subtracts exactly what the join added.** `on_member_changed()` also runs when a move is rolled back. `full_assert` (step 3) checks it.
- **`reset()` runs when a solve starts** and once more for the final score, so what it prepares is paid once.
- **`idle_at_weight_zero()`**: a global at weight 0 is still sent every change, unless it declares this. It may when only its own `cost()` reads what it keeps and `reset()` rebuilds all of it.
- `Breakdown::roomOverflowCost` stays: the tests compare the component with it, and step 5 weighs it.

Measured on the conference of step 6, in thousand steps per second (same score for both forms):

| Picked | Step 2: reads the tallies | Step 4: keeps its own total |
| --- | --- | --- |
| the 37 defaults and the constraint at weight 1 | 736 | 717 |
| the constraint alone, at weight 1 | 841 | 9,779 |

## 5. Put it on the default path

Do this when every solve should use the constraint. `cs_plugin_test` and `cs_test` fail from the moment the weight is not 0 until the full recompute weighs the constraint too. Keep the component in the form of step 2.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the weighted totals add in `int64`: `kSoftWeight<>` and `kHardWeight<>` in `common.hpp` do not compile otherwise, nor for a constraint on another level.

**2. The weighted total**, `cpp/cs/score/calculation/score_calculator.cpp`, at the end of `Breakdown::softPenaltyTotal()` (`hardTotal()` for a hard constraint, `softRewardTotal()` for a reward):

```cpp
           kSoftWeight<SpeakerMakespanCost> * speakerMakespanCost +
           kSoftWeight<RoomOverflowCost> * roomOverflowCost;
```

**3. What states a score at the defaults**, and changes with it

- The row of step 3 in `verifyPartialAssemblies()` and `EXPECTED_INFO`, and the list in `test_weight_none_means_the_component_default`.
- Hand-computed scores, if the test data violates the constraint (the example's does not).
- `verifyConstraints()` in `tests/conference_scheduling/cpp/cs_test.cpp`: add the constraint's own case.
- The tables and the counts ("37", "17 hard + 20 soft") in [README.md](README.md), `constraints.py`, `__init__.py`, `_core.pyi`, `score_calculator.hpp`, `constraints.hpp` and `common.hpp`.
- `printBreakdown()` in `benchmarks/conference-scheduling/cpp/cs_quality_bench.cpp`: add the row, or step 6 does not show the constraint.
- The published results of [`benchmarks/conference-scheduling`](../../../benchmarks/conference-scheduling) and `CHANGELOG.md`.

## 6. Measure

**Steps per second**: the same number of steps and one seed. The demo has too few talks, so the script builds a conference of three days in the demo's shape:

```python
import random
import time

import optimaru.conference_scheduling as cs
from optimaru.conference_scheduling.constraints import get_constraints

DAY = ((615, 735, 0), (615, 660, 1), (690, 735, 1), (780, 900, 0), (930, 975, 1), (990, 1035, 1))


def conference(days=3, seed=1):
    """A seeded conference in the demo's shape. Three days: 70 talks, 18 timeslots, 8 rooms."""
    rng = random.Random(seed)
    timeslots = [
        cs.Timeslot(f"T{day * 6 + i + 1}", day * 1440 + start, day * 1440 + end, [kind])
        for day in range(days)
        for i, (start, end, kind) in enumerate(DAY)
    ]
    rooms = [cs.Room(f"R{i + 1}", f"Room {i + 1}", seats, [1]) for i, seats in enumerate((60, 240, 630, 70, 120, 300))]
    rooms += [cs.Room(f"R{i + 7}", f"Lab {i + 1}", 490, [0]) for i in range(2)]
    labs = days * 4
    count = labs + round(0.8 * days * 24)
    speakers = [cs.Speaker(str(k + 1), f"Speaker {k + 1}") for k in range(round(0.8 * count))]
    talks = [
        cs.Talk(
            code=f"S{i + 1:03d}",
            talk_type=0 if i < labs else 1,
            speakers=rng.sample(range(len(speakers)), 2 if rng.random() < 0.4 else 1),
            theme_track_tags=[rng.choice(("Cloud", "AI", "Optimization"))],
            sector_tags=[rng.choice(("Orange", "Blue", "Green"))],
            audience_types=[rng.choice(("Analysts", "Managers", "Programmers"))],
            audience_level=rng.randint(1, 3),
            content_tags=[rng.choice(("Constraints", "Metaheuristics", "Kubernetes", "Optimization"))],
            favorite_count=rng.randint(0, 1000),
            crowd_control_risk=int(rng.random() < 0.08),
        )
        for i in range(count)
    ]
    return cs.ConferenceSchedule("Conference", ["Lab", "Breakout"], timeslots, rooms, speakers, talks)


def solve(steps, picked):
    schedule = conference()
    config = cs.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    cs.solve(schedule, config=config, constraints=picked)
    return time.perf_counter() - start, schedule.score


for label, picked, steps in (("default path", None, 2_000_000), ("assembly", get_constraints(), 2_000_000)):
    start_up, _ = solve(1, picked)  # the tables and the construction heuristic
    seconds, score = solve(steps, picked)
    print(f"{label:14s} {steps / (seconds - start_up) / 1e3:7.1f} thousand steps/s  {score}")
print(solve(60_000, None)[1], solve(60_000, get_constraints())[1])
```

The last line prints the same score twice. If the two differ after a change, the default and `get_constraints()` no longer score alike.

Measured on that conference (70 talks, 18 timeslots, 8 rooms), 2 million steps, one thread of an Apple M4 Max, 0.20.0. Medians of five runs (three for the two forms of the constraint), taken in three rounds.

| Solve | Thousand steps per second |
| --- | --- |
| default, 37 constraints | 745 |
| `get_constraints()`, 37 constraints | 761 |
| 37 + the constraint at weight 1, step 2 | 736 |
| 37 + the constraint at weight 1, step 4 | 717 |
| default, 38 constraints (step 5) | 732 |

Another objective visits other schedules, and some cost more per step than others. To compare two forms of one constraint, use the same picks.

**What it buys**: compare the scores at the same budget over several seeds, before and after. `cs_quality_bench` runs the default solve, so it measures a constraint after step 5:

```sh
uv run --project benchmarks/conference-scheduling/cpsat \
    python benchmarks/conference-scheduling/dump_instances.py /tmp/cs    # the comparison instances
cmake --build build --target cs_quality_bench
./build/conference_scheduling/cs_quality_bench /tmp/cs/days3.cstxt 1 10     # instance, seed, seconds
```

- It prints the final hard and soft score, every non-zero `Breakdown` member and an estimate of the moves per second.
- `dump_instances.py` writes the instances of the CP-SAT comparison: the demo and `days2` to `days5`.
- Build the tree before and after the change into two build directories, and run the two binaries in turn on the same instances and seeds.

Against CP-SAT: `uv run conference-scheduling-compare --seconds 10 --workers 8` in `benchmarks/conference-scheduling/cpsat` ([README](../../../benchmarks/conference-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/cs/score/calculation/score_calculator.hpp`, `cpp/cs/score/calculation/score_calculator.cpp` | member, term | | | the weighted total |
| `cpp/cs/score/calculation/tallies.cpp` | term | | | |
| `cpp/cs/score/constraint/<subject>_cost.hpp` | new | | own total | weight |
| `cpp/cs/constraints.hpp` | include, `emplace` | | | |
| `_constraints/room_overflow_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/conference_scheduling/cpp/cs_plugin_test.cpp` | | case, row, counts | | the row's weight |
| `tests/conference_scheduling/test_constraint_specs.py` | | lists | | the row, the explicit defaults |
| `docs/use-cases/conference-scheduling/README.md` | | table row | | defaults, counts |
| `tests/conference_scheduling/cpp/cs_test.cpp` | | | | a case by hand |
| `benchmarks/conference-scheduling/cpp/cs_quality_bench.cpp` | | | | breakdown row |
| external-solver, `benchmarks/conference-scheduling` | | the plugin | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
