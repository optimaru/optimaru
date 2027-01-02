# School timetabling: adding a constraint, step by step

Add a constraint to the timetable in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on in every solve | the weight, the independent count |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `specialRoomLastPeriodCost`: the special rooms (lab, gym, music room) that lessons take in the last period of a day. It keeps those rooms free for the clubs that use them after school. The speeds in step 4 and [step 6](#6-measure) were measured on 0.20.0. Paths that start with `cpp/` are under `optimaru/school_timetabling/`.

The package also holds a second, smaller domain, the quickstart (`optimaru.school_timetabling.quickstart`). Its constraints are fixed, and this page is not about it. Work in the `canonical_*` files and in `cpp/st/score/constraint/`, outside its `quickstart/` folder.

## How a timetable is scored

- A **unit** is one timeslot; its **members** are the lessons assigned to it. A move scores again only the slots that lessons leave and join.
- A lesson is one weekly period of a course. A parallel group is merged into one lesson, and a fixed slot is a pinned lesson.
- Every solve searches on an **assembly**: one component per constraint (`cpp/st/score/constraint/`). A default solve uses all of them, with the soft weights of `config.cost.weights`. A solve with `constraints=[...]` uses your picks.
- `ScoreCalculator` in `cpp/st/score/calculation/canonical_score_calculator.cpp` is the full recompute of the default score: the same components, built from nothing. `calculate_score` uses it.
- `tests/school_timetabling/cpp/st_reference.hpp` counts the default score a second way, without the components. `st_canonical_plugin_test` checks that both give the same, bit for bit.

Steps 1 to 4 add a constraint at weight 0. Step 5 gives it a weight and adds it to the independent count.

## 1. Change a constraint that exists

```python
import sys

sys.path.insert(0, "benchmarks/school-timetabling/cpsat")
from school_timetabling_cpsat.gen_canonical import generate

import optimaru.school_timetabling as st
from optimaru.school_timetabling.constraints import ClassGapCost, TeacherMaxPeriodsCost, get_constraints

problem = generate("S")  # a TimetableProblem dict (json.md): 6 classes, 204 lessons
changed = {"class_gap_cost", "teacher_max_periods_cost", "teacher_workday_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    ClassGapCost(weight=40),                                           # heavier (default 10)
    TeacherMaxPeriodsCost(level="soft", weight=50),                    # hard by default
]                                                                      # teacher_workday_cost: dropped
converted = st.convert_problem(problem)  # converted.table: the st.Timetable that solve() changes
st.solve(converted.table, time_limit_seconds=10, random_seed=1, constraints=picks)
result = st.convert_solution(converted, constraints=picks)  # the Timetable JSON, weighed by the picks
print(result["status"], result["objective_value"], result["penalties"])
```

`penalties` holds the raw counts of all soft constraints, also of one you dropped. `objective_value` weighs them with your picks. `solve_request(request, constraints=picks)` does the same for a `models.TimetableRequest`.

To try weights without solving again, score the finished timetable with other picks:

```python
from optimaru.school_timetabling.constraints import score

raw = st.constraint_costs(converted.table, picks)          # raw cost of every constraint, per slot or total
print(score(raw, picks))                                   # the score those picks give this timetable
```

- [Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.
- To allow lessons without a slot, see [Partial timetabling](README.md#partial-timetabling).
- To change only soft weights you need no list: set `config.cost.weights.teacher_gap_cost = 40`, or `weights={"teacher_gap_cost": 40}` in a request.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level. Pick the base by what the constraint reads:

| The constraint reads | Base | Examples |
| --- | --- | --- |
| one lesson on one slot | `CanonUnitConstraint` with `sums_member_facts()` | avoided and non-preferred periods |
| what a slot takes of a class, a teacher or a room type | `SlotLoadConstraint`, on the shared context `Occupancy` | class and teacher conflicts, room capacity, disallowed slots |
| the shape of a day or a week | `OccupancyMetricConstraint`: one total of `Occupancy` | the five constraints in `teacher/`, `classGapCost` |
| anything else across slots | `MemberChangeGlobalConstraint`: its own totals, kept in `on_member_changed()` | per course, per block group, unassigned lessons, fixed slots, parallel groups |

The example is the first row. `cost()` is all it needs at first.

**1. The component**, `optimaru/school_timetabling/cpp/st/score/constraint/special_room_last_period_cost.hpp`:

```cpp
#ifndef ST_SCORE_CONSTRAINT_SPECIAL_ROOM_LAST_PERIOD_COST_HPP
#define ST_SCORE_CONSTRAINT_SPECIAL_ROOM_LAST_PERIOD_COST_HPP

#include "st/score/constraint/common.hpp"

namespace st::canon {

// Off by default (weight 0). Special rooms taken in the last period of a day. Per slot: the special
// rooms its lessons need if it is the last period of its day, else 0. A merged lesson counts every
// member's room.
struct SpecialRoomLastPeriodCost final : CanonUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SpecialRoomLastPeriodCost(double weight = kDefaultWeight)
        : CanonUnitConstraint("specialRoomLastPeriodCost", weight, kDefaultLevel) {}
    void on_reset(const Timetable& table) override { detail::requirePrepared(table); }
    double cost(const Timetable& table, int unit, const std::vector<int>& members) const override {
        if (!lastOfDay(table, unit)) return 0.0;
        std::int64_t rooms = 0;
        for (int i : members) rooms += roomsOf(table.lessons[i]);
        return static_cast<double>(rooms);
    }

private:
    // Days may differ in length.
    static bool lastOfDay(const Timetable& table, int slot) {
        const int day = table.dayOfSlot[slot];
        for (int period = table.periodOfSlot[slot] + 1; period <= table.maxPeriod; ++period) {
            if (table.slotAt(day, period) >= 0) return false;
        }
        return true;
    }
    static std::int64_t roomsOf(const Lesson& lesson) {
        std::int64_t rooms = 0;
        for (int demand : lesson.roomTypeDemand) rooms += demand;
        return rooms;
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SPECIAL_ROOM_LAST_PERIOD_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `special_room_last_period_cost` from it, and every layer uses that name: `constraint_costs()`, `penalties`, `weights`.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; there is no medium level.
- The weight of a hard constraint is a whole number.
- `on_reset()` calls `requirePrepared`, which makes sure `ScoreCalculator::prepare(table)` has run.

**2. The Python spec**, `optimaru/school_timetabling/_constraints/special_room_last_period_cost.py`:

```python
from ..._constraint import Constraint


class SpecialRoomLastPeriodCost(Constraint):
    """Special rooms taken in the last period of a day. Default: soft, weight 0 (off)."""

    name = "special_room_last_period_cost"
    label_en = "Special rooms in the last period"
    label_ko = "마지막 교시 특별실 사용"
    description_en = (
        "Special rooms needed by lessons in the last period of their day (a parallel group counts each "
        "section's room). 0 means every special room is free in the last period, for after-school use."
    )
    description_ko = (
        "요일마다 마지막 교시 수업이 사용하는 특별실의 수를 더합니다(분반 묶음은 분반마다 따로 계산). "
        "0이면 마지막 교시에 특별실이 모두 비어 있어 방과 후 활동에 쓸 수 있습니다."
    )
```

The file name is the class name in snake_case, for the header too. The header may also go into `slot/`, `teacher/` or `global/`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=school_timetabling
uv sync                                    # rebuilds optimaru.school_timetabling._core
```

The build also rewrites `optimaru/school_timetabling/_catalog.py`, which imports the class and makes its instance `special_room_last_period_cost`. Commit that file with yours.

```python
from optimaru.school_timetabling.constraints import SpecialRoomLastPeriodCost

problem = generate("M")
others = [spec for spec in get_constraints() if spec.name != "special_room_last_period_cost"]
picks = [*others, SpecialRoomLastPeriodCost(weight=20)]
config = st.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
converted = st.convert_problem(problem)
st.solve(converted.table, config=config, constraints=picks)
result = st.convert_solution(converted, constraints=picks)
print(result["penalties"]["special_room_last_period_cost"])
```

On this school (12 classes) the count is 9; a default solve of the same length leaves it at 20.

- Every result's `penalties` has the new key from now on, so the response changes.
- `weights` cannot set the constraint before it has a weight field ([step 5](#5-turn-it-on-by-default)): a request that tries raises `ValueError: ['special_room_last_period_cost'] cannot be reweighted here`. Until then, give the weight in `constraints=`.

## 3. Check it

**A test file of its own**, `tests/school_timetabling/test_special_room_last_period_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""special_room_last_period_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling.constraints import SpecialRoomLastPeriodCost, get_constraints, score

from .conftest import demo_problem


def timetable(*slots):
    """Two days of 2 and 3 periods (slots 0-1 and 2-4). A lesson with a lab, one with a lab and a gym, one without."""
    demands = ([1, 0], [1, 1], [0, 0])
    lessons = [st.Lesson(f"L{k}", k, k, [k], room_type_demand=demand) for k, demand in enumerate(demands)]
    table = st.Timetable([0, 0, 1, 1, 1], [1, 2, 1, 2, 3], lessons)
    table.room_capacity_by_type = [2, 1]
    table.set_assignment(slots)
    return table


@pytest.mark.parametrize(
    ("slots", "cost"),
    [
        ([1, 4, 4], 1 + 2),  # the last period of each day
        ([1, 3, 4], 1),
        ([0, 3, 4], 0),
        ([-1, -1, -1], 0),
    ],
)
def test_the_cost_by_hand(slots, cost):
    assert sum(st.constraint_costs(timetable(*slots))["special_room_last_period_cost"]["costs"]) == cost


def test_it_counts_once_it_has_a_weight():
    raw = st.constraint_costs(timetable(1, 4, 4))
    others = [spec for spec in get_constraints() if spec.name != "special_room_last_period_cost"]
    assert score(raw, [*others, SpecialRoomLastPeriodCost(weight=2)]).soft == score(raw, others).soft - 6


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "special_room_last_period_cost"]
    config = st.SolverConfig()
    config.stop.step_limit = 5_000
    table = st.convert_problem(demo_problem()).table
    st.solve(table, config=config, constraints=[*others, SpecialRoomLastPeriodCost(weight=20)], full_assert=True)
    assert table.score.hard == 0
```

```sh
uv run pytest -q tests/school_timetabling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=school_timetabling && cmake --build build -j
ctest --test-dir build --output-on-failure      # st_test, st_canonical_test, st_canonical_plugin_test
```

The other tests find the new constraint by themselves. `st_canonical_plugin_test` walks at random and solves with every constraint at a weight, and compares each score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md#constraints), equal to `st.constraint_info()`, and a line to `CHANGELOG.md`.

**On a school of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
st.solve(st.convert_problem(problem).table, time_limit_seconds=5, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

When every constraint can say what a move would cost before it is made (a **preview**), the engine makes only the moves it keeps. One constraint without a preview, such as the example with `cost()` alone, means that every move is made, scored and undone.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per lesson, a fact of the problem | `CanonUnitConstraint` with `delta_cost()` and `sums_member_facts()` | two reads of a table that all such constraints share | [`slot/avoided_period_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/avoided_period_cost.hpp) |
| a function of what a slot takes of a class, a teacher or a room type | `SlotLoadConstraint`: `Occupancy::marginal()` and `batched()` with your cost of one count | one count per class, teacher or room of the lesson | [`slot/room_capacity_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/room_capacity_cost.hpp) |
| a metric of the periods a teacher or a class is busy in | `OccupancyMetricConstraint` and a new `Occupancy::Metric`, added up in `foldTeacherDay()`, `foldTeacherWeek()` or `foldClassDay()` | one pass per day that changes, shared by all such constraints | [`teacher/teacher_gap_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/teacher/teacher_gap_cost.hpp) |
| anything else across slots | `MemberChangeGlobalConstraint` with `change_preview_cost()` and `batch_preview_cost()` | what your update costs | [`global/course_max_periods_per_day_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/global/course_max_periods_per_day_cost.hpp) |

The example is the first row, so it can state what one lesson adds:

```cpp
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return lastOfDay(table, unit) ? static_cast<double>(roomsOf(table.lessons[entity])) : 0.0;
    }
```

This takes the solve from 0.37 to 1.30 million steps per second ([step 6](#6-measure)).

Rules ([Adding a cost](../../adding-a-cost.md#2-the-component) has the full contract):

- `delta_cost()` equals `cost(with the lesson) - cost(without it)` exactly. The checked solve of step 3 tests that.
- With `sums_member_facts()` it reads only facts of the problem, never where a lesson is now. The engine looks up every term once, when the solve starts.
- Keep raw costs whole numbers. Sums then stay exact.
- A hard constraint should name the lessons behind its violations in `violation_source()`, because the search moves those first. Copy `courseMaxPeriodsPerDayCost`, which uses the helper `OwnerViolations`. Without it the constraint is still solved, but the search aims at it less or not at all.
- A constraint at weight 0 costs a move nothing.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 5.0;`. A soft weight may be fractional. What states a score at the defaults changes with it:

- `tests/school_timetabling/cpp/st_reference.hpp`, which counts the default score without the components. Give `Breakdown` a member named like the constraint, count it in `count()`, and add its term to `softPenalty()`, or to `hardTotal()` for a hard constraint. `st_canonical_plugin_test` and `st_canonical_test` fail until it is there.
- Hand-computed scores, if the test data violates the constraint (the example's does not).
- The table in [README.md](README.md), the weights in [json.md](json.md), and "off" in the component's comment and the Python docstring.
- The CP-SAT model of the benchmark: the plugin in `benchmarks/school-timetabling/cpsat/school_timetabling_cpsat/model/solver/registry.py`, the weight in `config.py` next to it, and the count in `model/validate.py`. `tests/test_engine_parity.py` there compares both sides.
- The published results in `benchmarks/school-timetabling/README.md`, and `CHANGELOG.md`.

**A weight that callers set.** `config.cost.weights` and a request's `weights` change the soft weights that have a field in `ObjectiveWeights`. Without one the constraint keeps its default weight there, and callers change it with `constraints=`. The field takes three places:

1. At the end of `ObjectiveWeights` in `cpp/st/score/calculation/objective_weights.hpp`, with an include of the header:

   ```cpp
       double specialRoomLastPeriodCost = SpecialRoomLastPeriodCost::kDefaultWeight;
   ```

2. In `defaultConstraints(weights)` in `cpp/st/canonical_constraints.hpp`:

   ```cpp
                                .weight("specialRoomLastPeriodCost", weights.specialRoomLastPeriodCost)
   ```

3. In `cpp/bindings.cpp`: `kWeightFields`, the constructor of `ObjectiveWeights`, its `__eq__` and its `__repr__`. List it in `_core.pyi` too.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

problem = generate("M")
steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    config = st.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    converted = st.convert_problem(problem)
    start = time.process_time()
    st.solve(converted.table, config=config, constraints=picked)
    seconds = time.process_time() - start
    result = st.convert_solution(converted, constraints=picked)
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  objective {result['objective_value']}")
```

Both lines end on the same objective. Compare two rates only when they do: the solves then made the same moves.

Measured on the M school (12 classes, 408 lessons, 34 slots), 2 million steps, one thread of an Apple M4 Max, 0.20.0. CPU time, medians of five runs.

| Solve | Million steps per second |
| --- | --- |
| default | 1.36 |
| `get_constraints()`, the same constraints | 1.34 |
| and the constraint of step 2 at weight 0 | 1.37 |
| and the constraint of step 2 at weight 20 | 0.37 |
| the same with the delta of step 4 | 1.30 |
| default with the constraint (step 5) | 1.47 |

The first three rows made the same moves, and so did the next two. The last row is faster only because its search visits other timetables.

**What it buys**: compare the scores at the same budget over several seeds, before and after. This command solves the S, M and L schools with the engine and with the CP-SAT model:

```sh
cd benchmarks/school-timetabling/cpsat
export OPTIMARU_USE_CASES=school_timetabling   # keep it set: uv rebuilds when it changes
uv sync
uv run school-timetabling-compare --instance canonical_6 --instance canonical_12 \
  --instance canonical_24 --seconds 10 --seed 1   # --seed 2, 3, ... for more seeds
```

The other benchmark tracks say nothing about a constraint of the default domain: `school-timetabling-quickstart-compare` and `st_quality_bench.cpp` run the quickstart. See the [benchmark README](../../../benchmarks/school-timetabling/README.md).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/st/score/constraint/<subject>_cost.hpp` | new | | `delta_cost()`, `sums_member_facts()` | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/school_timetabling/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/school-timetabling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/school_timetabling/cpp/st_reference.hpp` | | | | the count and its term |
| `objective_weights.hpp`, `canonical_constraints.hpp`, `bindings.cpp`, `_core.pyi` | | | | a weight field, if callers set it |
| `benchmarks/school-timetabling` | | | | the CP-SAT model, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
