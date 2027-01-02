# Conference scheduling: adding a constraint, step by step

Add a constraint to the conference in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `roomOverflowCost`: for every talk, the people who marked it as a favorite beyond the seats of its room, times the minutes of its timeslot. It keeps a popular talk out of a room that is too small. (`popularTalksRoomSizeCost` only compares talks with each other.) The figures below were measured on 0.22.0.

## How a schedule is scored

- A **unit** is one (timeslot, room) cell; its **members** are the talks in it. Most constraints compare talks in different cells, so the default ones are all **global**: one total each for the whole schedule.
- Every solve searches on an **assembly**: one component per constraint (`cpp/cs/score/constraint/`). It is the default one, or the ones you pass as `constraints=`. The search is the same for both.
- The default components do not compute anything. They read the **tallies**, `ConferenceTallies` in [`cpp/cs/score/calculation/tallies.cpp`](../../../optimaru/conference_scheduling/cpp/cs/score/calculation/tallies.cpp): their raw totals (one `Breakdown`), kept current from counters per timeslot for the talk that joins or leaves a cell.
- Each component names its member of `Breakdown`, and the engine reads and weighs the members directly (`raw_source()`).
- A component of your own needs no tallies: it can compute its cost from the talks of a cell, as the example does.
- The full recompute, `ScoreCalculator::score()` in `cpp/cs/score/calculation/score_calculator.cpp`, scores a finished schedule with the same components, built from nothing. It gives `calculate_score` and the final score of a default solve.
- `tests/conference_scheduling/cpp/cs_reference.hpp` counts the default score a second way, pair by pair. The tests compare the assembly and the tallies with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`. There is no medium level, and the `*_diversity_cost` rewards stay soft.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

The example reads one talk and its cell, so it is a **unit constraint** (`CsUnitConstraint`): one function that returns the cost of one cell from the talks in it. One that compares talks in different cells is in [step 4](#4-make-it-cheaper-per-move).

**1. The component**, `optimaru/conference_scheduling/cpp/cs/score/constraint/room_overflow_cost.hpp`:

```cpp
#ifndef CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP
#define CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP

#include <algorithm>
#include <vector>

#include "cs/score/constraint/common.hpp"

namespace cs {

// Off by default (weight 0). Talks that more people marked as a favorite than their room seats. Raw
// cost = the missing seats x the timeslot's duration, per talk.
struct RoomOverflowCost final : CsUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RoomOverflowCost(double weight = kDefaultWeight)
        : CsUnitConstraint("roomOverflowCost", weight, kDefaultLevel) {}
    // `unit` is one (timeslot, room) cell, `members` the talks placed there.
    double cost(const ConferenceSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        const int seats = schedule.rooms[schedule.roomIndexOf(unit)].capacity;
        double missing = 0.0;
        for (int talk : members)
            missing += std::max(0, schedule.talks[talk].favoriteCount - seats);
        return missing * static_cast<double>(schedule.slotDur[schedule.timeslotIndexOf(unit)]);
    }
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_ROOM_OVERFLOW_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `room_overflow_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: a hard contribution is rounded per cell.
- A reward (a quantity to maximize) returns a negative cost and sets `reward = true; level_flippable = false;` in its constructor ([`language_diversity_cost.hpp`](../../../optimaru/conference_scheduling/cpp/cs/score/constraint/language_diversity_cost.hpp)).

**2. The Python spec**, `optimaru/conference_scheduling/_constraints/room_overflow_cost.py`:

```python
from ..._constraint import Constraint


class RoomOverflowCost(Constraint):
    """Talks with more favorites than their room seats, by missing seats * minutes. Default: soft, weight 0 (off)."""

    name = "room_overflow_cost"
    label_en = "Room overflow"
    label_ko = "방 수용 인원 초과"
    description_en = (
        "For each talk: the favorites beyond the capacity of its room, times the timeslot's duration in minutes. 0 "
        "means every room seats all the favorites of its talks."
    )
    description_ko = (
        "발표마다 즐겨찾기 수에서 배정된 방의 수용 인원을 뺀 값에 시간대 길이(분)를 곱해 더합니다. 0이면 즐겨찾기 "
        "수가 방의 수용 인원을 넘는 발표가 없습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=conference_scheduling
uv sync                                    # rebuilds optimaru.conference_scheduling._core
```

The build also rewrites `optimaru/conference_scheduling/_catalog.py`, which imports the class and makes its instance `room_overflow_cost`. Commit that file with yours.

```python
from optimaru.conference_scheduling.constraints import RoomOverflowCost

others = [spec for spec in get_constraints() if spec.name != "room_overflow_cost"]
picks = [*others, RoomOverflowCost(weight=1)]
config = cs.SolverConfig()
config.stop.step_limit = 200_000
config.run.random_seed = 1
schedule = cs.generate_demo_data()
cs.solve(schedule, config=config, constraints=picks)
print(sum(cs.constraint_costs(schedule, picks)["room_overflow_cost"]["costs"]))
```

On the demo this prints 184,410 seat-minutes. A default solve of the same length leaves 185,310. The gap is small because six of the 15 talks have more favorites than any room they may use has seats.

## 3. Check it

**A test file of its own**, `tests/conference_scheduling/test_room_overflow_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""room_overflow_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.conference_scheduling as cs
from optimaru.conference_scheduling.constraints import RoomOverflowCost, get_constraints, score


def schedule(*cells):
    """A talk with 250 favorites and one with 90, in rooms of 100 and 300 seats and two hours of 60 minutes."""
    conference = cs.ConferenceSchedule(
        "test",
        ["Talk"],
        [cs.Timeslot("T1", 540, 600, [0]), cs.Timeslot("T2", 660, 720, [0])],
        [cs.Room("small", "Small", 100, [0]), cs.Room("large", "Large", 300, [0])],
        [cs.Speaker("ann", "Ann"), cs.Speaker("bo", "Bo")],
        [
            cs.Talk(code="A", talk_type=0, speakers=[0], favorite_count=250),
            cs.Talk(code="B", talk_type=0, speakers=[1], favorite_count=90),
        ],
    )
    conference.set_assignment([-1 if cell is None else conference.slot_room_of(*cell) for cell in cells])
    return conference


@pytest.mark.parametrize(
    ("cells", "cost"),
    [
        (((0, 0), (1, 0)), 150 * 60),  # A misses 150 seats in the small room
        (((0, 1), (1, 0)), 0),
        ((None, (1, 0)), 0),
    ],
)
def test_the_cost_by_hand(cells, cost):
    assert sum(cs.constraint_costs(schedule(*cells))["room_overflow_cost"]["costs"]) == cost


def test_it_counts_once_it_has_a_weight():
    raw = cs.constraint_costs(schedule((0, 0), (1, 0)))
    others = [spec for spec in get_constraints() if spec.name != "room_overflow_cost"]
    assert score(raw, [*others, RoomOverflowCost(weight=2)]).soft == score(raw, others).soft - 18_000


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "room_overflow_cost"]
    config = cs.SolverConfig()
    config.stop.step_limit = 5_000
    solved = schedule(None, None)
    cs.solve(solved, config=config, constraints=[*others, RoomOverflowCost(weight=2)], full_assert=True)
    assert sum(cs.constraint_costs(solved)["room_overflow_cost"]["costs"]) == 0
```

```sh
uv run pytest -q tests/conference_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=conference_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

The other tests find the new constraint by themselves. `cs_plugin_test` walks at random and solves with every constraint at a weight, and compares each score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `cs.constraint_info()`, and a line to `CHANGELOG.md`.

**On a conference of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
cs.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

The engine calls `cost()` for the cells a talk leaves and joins. That is already incremental, and a cell rarely holds more than one talk.

**One term per talk.** When the cost is a sum over the talks, each term read off the talk and its cell alone, say so. The engine then keeps all such terms in one table and adds them without calling the constraint. Replace `cost()` in the example with:

```cpp
    double cost(const ConferenceSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int talk : members) total += delta_cost(schedule, unit, members, talk);
        return total;
    }
    // One term per talk, which depends on the talk and the cell alone.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const ConferenceSchedule& schedule, int unit,
                      const std::vector<int>& /*members*/, int talk) const override {
        const int seats = schedule.rooms[schedule.roomIndexOf(unit)].capacity;
        const int missing = std::max(0, schedule.talks[talk].favoriteCount - seats);
        return static_cast<double>(missing) *
               static_cast<double>(schedule.slotDur[schedule.timeslotIndexOf(unit)]);
    }
```

Measured on the conference of step 6, with the constraint at weight 1 next to the defaults: 686 thousand steps per second with the form of step 2, 706 with this one, the same score for both.

**Talks in different cells.** Such a constraint needs counts of where the other talks are, and the tallies have them. Let it join them:

1. A member of `Breakdown` in `cpp/cs/score/calculation/tallies.hpp`, named like the constraint.
2. Its term in `tallies.cpp`. A talk that joins must add exactly what the constraint counts for it against the talks already placed, and take the same away when it leaves. `addUnaryUnits()` and `addPairUnits()` get the sign.
3. The component derives from `BreakdownConstraint` and names the member, like [`content_conflict_cost.hpp`](../../../optimaru/conference_scheduling/cpp/cs/score/constraint/content_conflict_cost.hpp).
4. The same term, counted pair by pair, in `count()` of `tests/conference_scheduling/cpp/cs_reference.hpp`. `cs_test` compares every member with it.

| The term reads | In `ConferenceTallies` | In `count()` | Constraints to copy |
| --- | --- | --- | --- |
| a count per timeslot, or a span per speaker | a counter and its running total (`applyCrowdDelta()`, `applySpeakerDays()`) | a counter filled in the first loop, summed after it | `crowdControlRiskCost`, `speakerMakespanCost` |
| two talks | `addPairUnits()`, from the counters per timeslot `applyAggregates()` keeps; only the speaker and prerequisite constraints walk short lists of talks | the pair loop, which has `overlap`, `combined`, `sameDay` and the shared tag counts of the pair | `contentConflictCost`, `themeTrackRoomChangeCost` |

A global with counters of its own also works: derive from `optimaru::MemberChangeGlobalConstraint<ConferenceSchedule>` ([Adding a cost](../../adding-a-cost.md#2-the-component)).

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- `score()` in `tests/conference_scheduling/cpp/cs_reference.hpp`, which counts the default score without the components. Add the constraint there, pair by pair or talk by talk. `cs_plugin_test` fails until it has the same term.
- Hand-computed scores, if the test data violates the constraint (the example's does not).
- The table in [README.md](README.md), and "off" in the component's comment and the Python docstring.
- The published results of [`benchmarks/conference-scheduling`](../../../benchmarks/conference-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Measured on that conference (70 talks, 18 timeslots, 8 rooms), one million steps, one thread of an Apple M4 Max, 0.22.0. Medians of three runs.

| Solve | Thousand steps per second |
| --- | --- |
| default | 712 |
| `get_constraints()`, the same constraints | 734 |
| and the constraint at weight 1, step 2 | 686 |
| and the constraint at weight 1, step 4 | 706 |
| default with the constraint (step 5) | 704 |

Another objective visits other schedules, and some cost more per step than others. To compare two forms of one constraint, use the same picks.

**What it buys**: compare the scores at the same budget over several seeds, before and after. `cs_quality_bench` runs the default solve, so it measures a constraint after step 5:

```sh
uv run --project benchmarks/conference-scheduling/cpsat \
    conference-scheduling-dump-instances /tmp/cs   # the comparison instances
cmake --build build --target cs_quality_bench
./build/conference_scheduling/cs_quality_bench /tmp/cs/days3.cstxt 1 10     # instance, seed, seconds
```

- It prints the final hard and soft score, every raw cost that is not 0 and an estimate of the moves per second.
- `conference-scheduling-dump-instances` writes the instances of the CP-SAT comparison: the demo and `days2` to `days5`.
- Build the tree before and after the change into two build directories, and run the two binaries in turn on the same instances and seeds.

Against CP-SAT: `uv run conference-scheduling-compare --seconds 10 --workers 8` in `benchmarks/conference-scheduling/cpsat` ([README](../../../benchmarks/conference-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/cs/score/constraint/<subject>_cost.hpp` | new | | `delta_cost()` | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/conference_scheduling/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/conference-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `cpp/cs/score/calculation/tallies.hpp`, `tallies.cpp` | | | a member and its term, if it joins | |
| `tests/conference_scheduling/cpp/cs_reference.hpp` | | | the same | the term at its weight |
| `benchmarks/conference-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
