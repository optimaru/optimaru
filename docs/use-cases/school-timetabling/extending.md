# School timetabling: adding a constraint, step by step

Add a constraint to the timetable in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its seventeen constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one line of C++, one Python class |
| [3](#3-check-it) | Prove it right | a case worked out by hand, the tests that list the constraints |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on in every solve | the weight field, the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `specialRoomLastPeriodCost`: the special rooms (lab, gym, music room) that lessons take in the last period of a day. It keeps those rooms free for the clubs that use them after school. The figures below were measured on 0.20.0. Paths that start with `cpp/` are under `optimaru/school_timetabling/`.

The package also holds a second, smaller domain, the quickstart (`optimaru.school_timetabling.quickstart`). Its constraints are fixed, and this page is not about it. Work in the `canonical_*` files and in `cpp/st/score/constraint/`, outside its `quickstart/` folder.

## How a timetable is scored

- A **unit** is one timeslot; its **members** are the lessons assigned to it. A move scores again only the slots that lessons leave and join.
- A lesson is one weekly period of a course. A parallel group is merged into one lesson, and a fixed slot is a pinned lesson.
- Every solve searches on an **assembly**: one component per constraint (`cpp/st/score/constraint/`). A default solve uses all seventeen, with the soft weights of `config.cost.weights`. A solve with `constraints=[...]` uses your picks.
- `ScoreCalculator` in `cpp/st/score/calculation/canonical_score_calculator.cpp` is the full recompute of the default score, written by hand. `calculate_score` uses it, and `st_canonical_plugin_test` checks that the default assembly gives the same, bit for bit.

Steps 1 to 4 add a constraint at weight 0. Step 5 gives it a weight and adds it to the full recompute.

## 1. Change a constraint that exists

```python
import sys

sys.path.insert(0, "benchmarks/school-timetabling/cpsat")
from school_timetabling_cpsat.gen_canonical import generate

import optimaru.school_timetabling as st
from optimaru.school_timetabling.constraints import ClassGapCost, TeacherMaxPeriodsCost, get_constraints

problem = generate("S")  # a TimetableProblem dict (API_SPEC.md): 6 classes, 204 lessons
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

- [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.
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

**1. The component**, `cpp/st/score/constraint/special_room_last_period_cost.hpp`:

```cpp
#ifndef ST_SCORE_CONSTRAINT_SPECIAL_ROOM_LAST_PERIOD_COST_HPP
#define ST_SCORE_CONSTRAINT_SPECIAL_ROOM_LAST_PERIOD_COST_HPP

#include "st/score/constraint/common.hpp"

namespace st::canon {

// specialRoomLastPeriodCost — soft, off by default (weight 0). Raw cost per
// slot = the special rooms its lessons need (roomTypeDemand summed; a merged
// lesson counts every member's room) when the slot is the last period of its
// day, so 0 = the special rooms stay free in the last period, for the clubs
// that use them after school.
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
    // No later period of the same day exists (days may differ in length).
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

**2. The assembly**, `cpp/st/canonical_constraints.hpp`: include the header, and add one line to `detail::buildDefaultSet()`, after `NonPreferredPeriodCost`:

```cpp
    add(std::make_unique<SpecialRoomLastPeriodCost>());
```

Python sees only constraints listed here. The order is the order of `list_constraints()`; the two structural constraints stay last.

**3. The Python spec**, `optimaru/school_timetabling/_constraints/special_room_last_period_cost.py`:

```python
from ..._constraint import Constraint


class SpecialRoomLastPeriodCost(Constraint):
    """Special rooms taken in the last period of a day. Opt-in: soft, weight 0."""

    name = "special_room_last_period_cost"
    label_en = "Special rooms in the last period"
    label_ko = "마지막 교시 특별실 사용"
    description_en = (
        "Special rooms needed by lessons in the last period of their day (a parallel group counts each "
        "section's room). 0 means every special room is free in the last period, for after-school use."
    )
    description_ko = (
        "그날 마지막 교시에 놓인 수업이 쓰는 특별실 수입니다(분반 묶음은 분반마다 셉니다). "
        "0이면 마지막 교시에 모든 특별실이 비어 방과 후에 쓸 수 있습니다."
    )
```

**4. Its place**, in `optimaru/school_timetabling/constraints.py`: the import `from ._constraints.special_room_last_period_cost import SpecialRoomLastPeriodCost`, `special_room_last_period_cost = SpecialRoomLastPeriodCost()` with the other instances, that instance in `_DEFAULTS` at the same place as in `buildDefaultSet()`, and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=school_timetabling
uv sync                                    # rebuilds optimaru.school_timetabling._core
```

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

On this school (12 classes) the count is 7; a default solve of the same length leaves it at 18.

- Every result's `penalties` has the new key from now on, so the response changes.
- `weights` cannot set the constraint before [step 5](#5-turn-it-on-by-default): a request that tries raises `ValueError: ['special_room_last_period_cost'] cannot be reweighted here`. Until then, give the weight in `constraints=`.

## 3. Check it

**A case worked out by hand**, one positive and one zero, in `verifyRawCostsByHand()` of `tests/school_timetabling/cpp/st_canonical_plugin_test.cpp`:

```cpp
    // Two lab lessons and a gym lesson on Tue 5, the last period -> 3 rooms;
    // the same lessons on Tue 4 -> 0.
    checkRaw(
            "specialRoomLastPeriodCost",
            [](Timetable& t) {
                t.roomCapacityByType = {2, 1};
                for (int c = 0; c < 3; ++c) {
                    const int i = addLesson(t, c, c, {c}, slotOf(1, 5));
                    t.lessons[i].roomTypeDemand = {c < 2 ? 1 : 0, c < 2 ? 0 : 1};
                }
                addLesson(t, 3, 3, {3}, slotOf(1, 5));  // no special room
            },
            3.0,
            [](Timetable& t) {
                t.roomCapacityByType = {2, 1};
                for (int c = 0; c < 3; ++c) {
                    const int i = addLesson(t, c, c, {c}, slotOf(1, 4));
                    t.lessons[i].roomTypeDemand = {c < 2 ? 1 : 0, c < 2 ? 0 : 1};
                }
            });
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=school_timetabling && cmake --build build -j
ctest --test-dir build --output-on-failure      # st_test, st_canonical_test, st_canonical_plugin_test
```

**Incremental against full.** Solve with every score checked. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
st.solve(st.convert_problem(problem).table, time_limit_seconds=5, random_seed=1, constraints=picks, full_assert=True)
```

Pick the constraint at a weight above 0, as here. The checks of `st_canonical_plugin_test` run at the default weight, which is 0, so they do not test it.

**The lists of constraints.** The tests list every constraint, so they fail until you add the eighteenth:

| File | What to add |
| --- | --- |
| `st_canonical_plugin_test.cpp`, `verifyCatalog()` | the name in `expected`; a check of the new row for weight 0 and `!default_enabled` (`rowIs()` expects a constraint that is on); the label "the fifteen other constraints flip both ways" |
| `test_constraint_specs.py` | the name in `NAMES`, the count in `test_returned_list_is_a_fresh_copy`, the row in `test_constraint_info_reports_the_cpp_defaults` |
| `test_constraints.py` | the name at 0 in `DEFAULT_WEIGHTS`, the counts in `test_list_constraints_matches_core_registry` and `test_drop_component` |
| `test_solve.py`, `test_convert.py` | the soft names and the dicts of weights |
| [README.md](README.md#constraints) | the row in the constraint table, equal to `st.constraint_info()` |
| `benchmarks/school-timetabling/cpsat/teacher_scheduling` | the plugin in `solver/registry.py` and the count in `validate.py` |

The Python tests are in `tests/school_timetabling/`. The last row is the CP-SAT model that the benchmark compares with. `tests/test_engine_parity.py` next to it checks that both sides report the same penalties.

```sh
uv run pytest -q tests/school_timetabling tests/test_constraints_contract.py
```

## 4. Make it cheaper per move

Most moves a search tries are rejected. When every constraint can say what a move would cost before it is made (a **preview**), the engine makes only the moves it keeps. One constraint without a preview, such as the example with `cost()` alone, means that every move is made, scored and undone.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per lesson, a fact of the problem | `CanonUnitConstraint` with `delta_cost()` and `sums_member_facts()` | two reads of a table that all such constraints share | [`slot/avoided_period_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/avoided_period_cost.hpp) |
| a function of what a slot takes of a class, a teacher or a room type | `SlotLoadConstraint`: `Occupancy::marginal()` and `batched()` with your cost of one count | one count per class, teacher or room of the lesson | [`slot/room_capacity_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/room_capacity_cost.hpp) |
| a metric of the periods a teacher or a class is busy in | `OccupancyMetricConstraint` and a new `Occupancy::Metric`, added up in `foldTeacherDay()`, `foldTeacherWeek()` or `foldClassDay()` | one pass per day that changes, shared by all such constraints | [`teacher/teacher_gap_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/teacher/teacher_gap_cost.hpp) |
| anything else across slots | `MemberChangeGlobalConstraint` with `change_preview_cost()` and `batch_preview_cost()` | what your update costs | [`global/course_max_periods_per_day_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/global/course_max_periods_per_day_cost.hpp) |

The example is the first row, so it can state what one lesson adds:

```cpp
    // What one lesson adds to its slot: a fact of the problem, whoever else is there.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return lastOfDay(table, unit) ? static_cast<double>(roomsOf(table.lessons[entity])) : 0.0;
    }
```

This takes the solve from 0.37 to 1.30 million steps per second ([step 6](#6-measure)).

Rules:

- `delta_cost()` equals `cost(with the lesson) - cost(without it)` exactly. The checked solve of step 3 tests that.
- With `sums_member_facts()` it reads only facts of the problem, never where a lesson is now. The engine looks up every term once, when the solve starts.
- Keep raw costs whole numbers. Sums then stay exact.
- A hard constraint should name the lessons behind its violations in `violation_source()`, because the search moves those first. Copy `courseMaxPeriodsPerDayCost`, which uses the helper `OwnerViolations`. Without it the constraint is still solved, but the search aims at it less or not at all.
- A constraint at weight 0 costs a move nothing.

## 5. Turn it on by default

Do this when every solve should use the constraint. `st_canonical_plugin_test` fails until the default assembly and the full recompute agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 5.0;`. A soft weight may be fractional.

**2. The weight field**, which `config.cost.weights` and a request's `weights` set. A hard constraint needs none. Add it to `ObjectiveWeights` in `cpp/st/score/calculation/objective_weights.hpp`:

```cpp
    double specialRoomLastPeriodCost = SpecialRoomLastPeriodCost::kDefaultWeight;
```

Then a line in `weightedDefaults()` in `cpp/st/canonical_solver.cpp`:

```cpp
                             .weight("specialRoomLastPeriodCost", weights.specialRoomLastPeriodCost)
```

In `cpp/bindings.cpp`, add the field to `kWeightFields`, to the constructor of `ObjectiveWeights`, and to its `__eq__` and `__repr__`. List it in `_core.pyi` too.

**3. The full recompute**, `canonical_score_calculator.hpp` and `.cpp`. Add a `Breakdown` member named like the constraint, and its term at the end of `Breakdown::softPenalty()`. Count it in the room-demand loop of `computeBreakdown()`, with the component's `lastOfDay()` made public:

```cpp
            if (SpecialRoomLastPeriodCost::lastOfDay(table, s))
                b.specialRoomLastPeriodCost += lesson.roomTypeDemand[type];
```

Keep the terms in the order of the catalog, because the test compares bit for bit. A hard constraint goes into `Breakdown::hardTotal()` instead.

**4. What states the defaults**, and changes with them:

- The row in `verifyCatalog()` and in `test_constraint_info_reports_the_cpp_defaults`.
- The dicts of default weights in `test_constraints.py` and `test_solve.py`. About ten tests fail while they still hold 0 for the constraint.
- "Six soft" and "20/3/30/10/5/1" in `constraints.py`, `__init__.py`, `_core.pyi`, `objective_weights.hpp` and `canonical_constraints.hpp`, and the defaults in [README.md](README.md) and [API_SPEC.md](API_SPEC.md).
- The CP-SAT plugin and `validate.py` of step 3. Without them the benchmark no longer compares one objective.
- The published results in `benchmarks/school-timetabling/RESULTS.md`, and `CHANGELOG.md`.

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

Both lines end on the same objective. Compare two rates only when they do: the solves then made the same moves, and the difference is the scoring.

Measured on the M school (12 classes, 408 lessons, 34 slots), 2 million steps, one thread of an Apple M4 Max, 0.20.0. CPU time, medians of five runs.

| Solve | Million steps per second |
| --- | --- |
| default, seventeen constraints | 1.36 |
| `get_constraints()`, seventeen constraints | 1.34 |
| seventeen + the constraint of step 2 at weight 0 | 1.37 |
| seventeen + the constraint of step 2 at weight 20 | 0.37 |
| the same with the delta of step 4 | 1.30 |
| default, eighteen constraints (step 5) | 1.47 |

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
| `cpp/st/canonical_constraints.hpp` | include, `add` | | | counts in the text |
| `_constraints/special_room_last_period_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/school_timetabling/cpp/st_canonical_plugin_test.cpp` | | case, catalog | | catalog row |
| `tests/school_timetabling/test_*.py` (four files) | | names, counts, weights | | expected weights |
| `docs/use-cases/school-timetabling/README.md` | | table row | | defaults |
| `benchmarks/school-timetabling/cpsat` | | plugin, `validate.py` | | results |
| `cpp/st/score/calculation/objective_weights.hpp`, `cpp/st/canonical_solver.cpp`, `cpp/bindings.cpp`, `_core.pyi` | | | | weight field |
| `cpp/st/score/calculation/canonical_score_calculator.cpp` (+ `.hpp`) | | | | the term |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
