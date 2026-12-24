# School timetabling: adding a constraint, step by step

Six steps, from a change that needs no build to a constraint that is on in every solve.
Each step is complete by itself, so stop at the first one that does what you need.
The engine contracts behind the steps are in [Extending a use case](../../extending.md);
the model and its seventeen constraints are in [python.md](python.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one line of C++, one Python class |
| [3](#3-check-it) | Prove it right | one C++ test case, the catalog checks in five test files |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on in every solve | the weight field, the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The steps build one example: `specialRoomLastPeriodCost`, the special rooms (lab, gym, music room,
...) that lessons take in the last period of a day. It keeps those rooms free at the end of the
day for the clubs that use them after school. Every snippet below was compiled and run, and every
figure measured, on 0.20.0, the first with one scoring path; a later change to the solver moves
the figures, not the steps.

**Two domains, one package.** `optimaru.school_timetabling` holds two independent C++
domains. The quickstart domain (`st::`, `domain.hpp`, `solver.hpp`, `constraints.hpp`)
is the small model of the original quickstart: lessons on a combined slot-and-room value,
seven fixed constraints on one shared context, no constraint registry, in
`optimaru.school_timetabling.quickstart` (a request reaches it with `mode="quickstart"`) and
benchmarked by track 1. This guide is not about it. Everything below is the canonical
domain (`st::canon`, the `canonical_*` files), whose classes are the package's top level
(`st.Timetable`, `st.Solver`, ...) and which carries the constraint catalog.

## How a timetable is scored

`convert_problem` turns a `TimetableProblem` dict ([API_SPEC.md](API_SPEC.md)) into a
`st.Timetable`, which `solve()` solves in place: one lesson per weekly period of a course, a parallel group
merged into one lesson, fixed slots as pinned lessons. A lesson is assigned a timeslot.
The score is kept per **unit**: one timeslot, with the lessons assigned to it as its
**members**. A move changes one or two lessons, so only the slots they leave and join
are scored again.

Every solve scores on an **assembly**: one component per constraint, `cpp/st/score/constraint/`,
kept current move by move.

| | `st.solve(table)` | `st.solve(table, constraints=[...])` |
| --- | --- | --- |
| Constraints | the seventeen, soft weights from `config.cost.weights` | the ones you list, with your knobs |
| Steps per second | 1.36 million | 1.34 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The search is the same for both, so a seeded solve with `get_constraints()` ends on the timetable
of the default solve of the same length. The speeds are the M school of
`school_timetabling_cpsat/gen_canonical.py` in `benchmarks/school-timetabling/cpsat` (12
classes, 408 lessons, 34 slots), 2 million steps, one thread of an Apple M4 Max;
[step 6](#6-measure) has the script. With `constraints=` Python hands the picks to
`st.Solver(config).solve_with_constraints(table, picks)`, which builds a
`DecomposedCalculator` per start and runs `Solver::solve(table, calculator)` on each.

`ScoreCalculator` (`cpp/st/score/calculation/canonical_score_calculator.cpp`) computes the default
score from nothing. It gives `calculate_score` and the final score of a default solve, and
`st_canonical_plugin_test` checks the default assembly against it on 500 random assignments and
over 3,000 random moves, bit for bit.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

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

`solve_request(request, constraints=picks)` does the same for a `models.TimetableRequest`.

`penalties` in the result are always the raw soft counts of all soft constraints;
`objective_value` weighs them with your picks (a dropped constraint counts 0). To try weights
without solving again, score the finished timetable with other picks:

```python
from optimaru.school_timetabling.constraints import score

raw = st.constraint_costs(converted.table, picks)          # raw cost of every constraint, per slot or total
print(score(raw, picks))                                   # the score those picks give this timetable
```

The knobs (`weight`, `level`, `exponent`, `offset`, `clip`), picking a constraint twice, and
partial timetabling (`unassigned_lessons_cost` demoted to soft) are described in
[`constraints.py`](../../../optimaru/school_timetabling/constraints.py) and
[python.md](python.md#plugin-constraint-assembly-constraints). To change nothing but soft weights,
`config.cost.weights.teacher_gap_cost = 40` (a request's `weights={"teacher_gap_cost": 40}`)
does it without a list, and keeps the parallel starts. Stop here if the constraint you need is one of the seventeen.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are applied
by the engine. The existing components are of four kinds:

| Kind | Base | Members |
| --- | --- | --- |
| one lesson on one slot | `CanonUnitConstraint` with `sums_member_facts()` | avoided and non-preferred periods |
| what a slot takes of a class, a teacher or a room type | `SlotLoadConstraint`, which reads the shared context `Occupancy` | class and teacher conflicts, room capacity, disallowed slots |
| the shape of a day or a week | `OccupancyMetricConstraint`: one total of `Occupancy` | the five `teacher/` constraints, `classGapCost` |
| anything else across slots | `MemberChangeGlobalConstraint`: own totals, kept in `on_member_changed()` | per course, per block group, unassigned lessons, the two structural constraints |

The example reads only the slot and the lessons on it, so it is a
`CanonUnitConstraint`, and `cost()` is all it needs. Four edits:

**1. The component**, `optimaru/school_timetabling/cpp/st/score/constraint/special_room_last_period_cost.hpp`:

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

The name passed to the base,
`"specialRoomLastPeriodCost"`, is the struct name with a lower-case first letter; Python
derives `special_room_last_period_cost` from it. That one name is the constraint's name in
every layer: the catalog, `constraint_costs()`, the `penalties` keys and the `weights`
keys.

The defaults live in the two constants and nowhere else; Python reads them through
`st.constraint_info()`. `kDefaultLevel` is `Hard` or `Soft`: this use case has no medium
level, and `level="medium"` raises `ValueError`. A hard constraint's weight must be a whole
number, because the full recompute adds the hard total in `int64` (a
`static_assert` there checks it once the constraint is in it). Every component
requires `ScoreCalculator::prepare(table)` to have run, hence `requirePrepared` in
`on_reset()`.

**2. The assembly**, `cpp/st/canonical_constraints.hpp`: include the header, and
add one line to `detail::buildDefaultSet()`, after `NonPreferredPeriodCost`:

```cpp
    add(std::make_unique<SpecialRoomLastPeriodCost>());
```

`defaultConstraints()` and `constraintOrder()` are both built from that list, and its
order is the catalog order of `list_constraints()`: the CP-SAT reference's numbering,
then the two structural constraints last. A constraint has to be in it for Python to see it.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/school_timetabling/_constraints/special_room_last_period_cost.py`:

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

**4. Its default instance**, in `optimaru/school_timetabling/constraints.py`: the import `from ._constraints.special_room_last_period_cost import SpecialRoomLastPeriodCost`, `special_room_last_period_cost =
SpecialRoomLastPeriodCost()` with the other instances, that instance in `_DEFAULTS` at
the same place as in `buildDefaultSet()`, and both names in `__all__`.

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

On the M school that count is 7. A default solve of the same length
(`constraints=None`) leaves it at 18. The new key is in every result's `penalties`
from this step on, which is a change of the response.

`st.ObjectiveWeights`, the soft weights of a solve without `constraints=`, has no field for the
constraint yet; it gets one in [step 5](#5-turn-it-on-by-default). Until then such a solve scores it
at the component default (0 here), its `objective_value` weighs the count at the same, and a
request's `weights` refuses any other value for it (`ValueError:
['special_room_last_period_cost'] cannot be reweighted here`). A solve with `constraints=` scores
it at the weight you pick, as above.

## 3. Check it

**A case worked out by hand**, in `tests/school_timetabling/cpp/st_canonical_plugin_test.cpp`,
next to the other cases of `verifyRawCostsByHand()` (one positive and one zero case per
constraint, on two days of five periods, read through `constraint_costs()`):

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

**The catalog.** An eighteenth constraint fails these checks. Update them:

- `st_canonical_plugin_test.cpp`, `verifyCatalog()`: the `expected` list of
  `constraintOrder()`, a check of the new row (`rowIs()` expects a constraint that is on by
  default, so check weight 0 and `!default_enabled` directly), and the label "the
  fifteen other constraints flip both ways";
- `test_constraint_specs.py`: `NAMES`, the count in `test_returned_list_is_a_fresh_copy`,
  and the rows of
  `test_constraint_info_reports_the_cpp_defaults`;
- `test_constraints.py`: `DEFAULT_WEIGHTS` (the new name at 0) and the counts in
  `test_list_constraints_matches_core_registry` and `test_drop_component`;
- `test_solve.py` (`test_demo_problem_solves_feasible`, `test_solve_weights_override`)
  and `test_convert.py` (`test_round_trip_rooms_and_penalties`): the soft names and
  weight dicts. All four Python files are in `tests/school_timetabling/`.

```sh
uv run pytest -q tests/school_timetabling tests/test_constraints_contract.py
```

**Incremental against full.** Solve with every score checked against a full recompute.
It raises `RuntimeError: Score corruption: incremental score ... != full recompute ...`
(`ScoreMismatchError` in C++) if a move leaves the score stale:

```python
st.solve(st.convert_problem(problem).table, time_limit_seconds=5, random_seed=1, constraints=picks, full_assert=True)
```

Run it with the constraint picked at a weight above 0. The parity checks of
`st_canonical_plugin_test` compare the default assembly with the full recompute, where the
constraint sits at weight 0 and scores nothing, so they do not test it. A checked solve makes the
same moves as an unchecked one: with the same seed and a step limit both end on the same
timetable.

**The tables and the CP-SAT model.** The constraint table in [python.md](python.md) and
the file list of "Adding a hard or soft cost" in [README.md](README.md#extending) name
every constraint; add the row. The CP-SAT model this use case is compared with lives in this
repository, not in external-solver: `benchmarks/school-timetabling/cpsat`, package
`teacher_scheduling` (the comparison next to it is the package `school_timetabling_cpsat`). It has one plugin per constraint, a subclass of the engine's spec, in
`teacher_scheduling/solver/registry.py` (`CONSTRAINT_TYPES` follows the catalog order),
and its `validate.py` computes the penalties that the benchmark rescoring and
`tests/test_engine_parity.py` compare. Add the constraint there so the benchmark stays like
for like.

## 4. Make it cheaper per move

Most changes a search tries are rejected. When every constraint can say what a change would cost
before it is made (a **preview**), the engine writes only the changes it keeps. That holds for one
lesson (`supports_change_preview()`) and for several at once, a swap or a whole block
(`supports_batch_preview()`). One constraint that cannot say, such as the example with `cost()`
alone, sends every move of the solve back to being made, scored and undone. What a constraint is
asked depends on what it is:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per lesson, a fact of the problem | `CanonUnitConstraint` with `delta_cost()` and `sums_member_facts()` | two numbers of a table that all such constraints share | [`slot/avoided_period_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/avoided_period_cost.hpp) |
| a function of what a slot takes of a class, a teacher or a room type | `SlotLoadConstraint`: `Occupancy::marginal()` and `batched()` with your cost of one count | one count per class, teacher or room of the lesson | [`slot/room_capacity_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/slot/room_capacity_cost.hpp) |
| a metric of the periods a teacher or a class is busy in | `OccupancyMetricConstraint` and a new `Occupancy::Metric`, folded in `foldTeacherDay()`, `foldTeacherWeek()` or `foldClassDay()` | one fold per day that changes, worked out once for all such constraints | [`teacher/teacher_gap_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/teacher/teacher_gap_cost.hpp) |
| anything else across slots | `MemberChangeGlobalConstraint`: own totals in `on_member_changed()`, and previews with `change_preview_cost()` and `batch_preview_cost()` | what your update costs | [`global/course_max_periods_per_day_cost.hpp`](../../../optimaru/school_timetabling/cpp/st/score/constraint/global/course_max_periods_per_day_cost.hpp) |

The example is a sum of one term per lesson, so it can state what one lesson adds:

```cpp
    // What one lesson adds to its slot: a fact of the problem, whoever else is there.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return lastOfDay(table, unit) ? static_cast<double>(roomsOf(table.lessons[entity])) : 0.0;
    }
```

`delta_cost()` must equal `cost(with the lesson) - cost(without it)` exactly, and it must read
the problem's facts only, not where any lesson is now: the engine looks every term up once, when
a solve starts, and adds the weighted terms of all such constraints into one table. So the two
loops of the helpers cost a move nothing. The `full_assert` solve of step 3 checks the delta, and a
seeded solve ends on the same objective as before (1428 with the constraint at weight 20), as it
must. In million steps per second on the M school:

| | The constraint at weight 20 |
| --- | --- |
| step 2, `cost()` alone | 0.37 |
| with the delta | 1.30 |
| the seventeen without it, for reference | 1.34 |

A solve with another constraint visits other timetables, so the last row is a reference, not a
baseline.

**Name who breaks a hard constraint.** While a hard constraint is violated, the search draws most
of the lessons it moves from the ones behind a violation. It asks every hard constraint in the
assembly for them through `violation_source()`: how many places are violated, and a lesson behind
one of them. `Occupancy` keeps the clashes, the full rooms, the misplaced lessons and the overlong
days; `courseMaxPeriodsPerDayCost` and `blockAdjacencyCost` keep their own with the same helper,
`OwnerViolations`. A hard constraint without a source is still solved. The search draws from the
slots a unit constraint without one is violated on only while no constraint names a place, and
does not aim at a violated global without one. The example is soft and needs none.

**A constraint at weight 0 costs a move nothing.** `get_constraints()` now returns eighteen
constraints, and a solve with them ran at 1.37 million steps per second, as fast as the
seventeen, even with `cost()` alone.

**Keep raw costs whole numbers.** Every constraint here counts lessons, rooms or periods, so
sums stay exact and a hard total is never rounded.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search
follows the weight by itself, since it scores on the assembly. The full recompute must follow too:
`st_canonical_plugin_test` compares the two (checks (a), (b), (e) and (g)), so it fails from the
moment the weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 5.0;`. A
soft weight may be fractional; a hard one must be whole.

**2. The weight field.** `config.cost.weights` (a request's `weights`) sets the soft weights of a
solve without `constraints=` through `ObjectiveWeights`
(`cpp/st/score/calculation/objective_weights.hpp`).
Add the field, which reads the default from the component:

```cpp
    double specialRoomLastPeriodCost = SpecialRoomLastPeriodCost::kDefaultWeight;
```

then, in `cpp/st/canonical_solver.cpp`, a line in `weightedDefaults()`, which puts the weights on
the default assembly:

```cpp
                             .weight("specialRoomLastPeriodCost", weights.specialRoomLastPeriodCost)
```

and, in `cpp/bindings.cpp`, the field in `kWeightFields`, an argument of the
`ObjectiveWeights` constructor, and the field in its `__eq__` and `__repr__`; the stub
`_core.pyi` lists the same field. Python finds the field by the constraint's name, so
`weights={"special_room_last_period_cost": 8}` in a request works from here on. A hard constraint needs
no field.

**3. The full recompute**, `canonical_score_calculator.hpp` and `.cpp`: a `Breakdown`
member named like the constraint, its term at the end of `Breakdown::softPenalty()`, and the
count in the room-demand loop of `computeBreakdown()`, with the component's `lastOfDay()` made
public:

```cpp
            if (SpecialRoomLastPeriodCost::lastOfDay(table, s))
                b.specialRoomLastPeriodCost += lesson.roomTypeDemand[type];
```

The soft total is a sum of doubles and the parity checks compare bit for bit, so keep the order of
the terms the catalog order. A hard constraint goes into `Breakdown::hardTotal()` instead.

With these, a default solve with `full_assert=True` passed. It ran at 1.47 million steps per second
with the eighteenth constraint in it at weight 5.

**4. What else moves.** A constraint that is on by default changes every default score. Up
to ten Python tests failed, all for one reason: they weigh `penalties` with a hand-written dict
of default weights that still holds 0 for the constraint (`DEFAULT_WEIGHTS` in
`test_constraints.py`, the dicts in `test_solve.py`), or expect the opt-in catalog row. The
two `unassigned_lessons` tests below solve against a time limit and fail only when their
timetable keeps a special room in a last period, so a run shows eight or ten:

- `test_constraint_specs.py::test_constraint_info_reports_the_cpp_defaults`;
- `test_constraints.py`: `test_plugin_solve_default_assembly_parity`,
  `test_weight_override_applies_to_score_and_result`, `test_drop_component`,
  `test_relaxed_unassigned_lessons_return_a_partial_timetable`,
  `test_a_plain_list_may_pick_a_constraint_twice`,
  `test_one_hard_instance_keeps_unassigned_lessons_hard`,
  `test_soft_weights_need_not_be_integers`;
- `test_solve.py`: `test_demo_problem_solves_feasible`, `test_solve_weights_override`.

Then also:

- the "six soft" and "20/3/30/10/5/1" in [python.md](python.md), `constraints.py`,
  `__init__.py`, `_core.pyi`, `objective_weights.hpp` and `canonical_constraints.hpp`;
- the CP-SAT plugin and `validate.py` of step 3, which now count in every comparison;
  without them [`benchmarks/school-timetabling`](../../../benchmarks/school-timetabling)
  no longer compares one objective, nor does `tests/test_engine_parity.py` there, which
  checks that both backends report the same penalties;
- the published results in `benchmarks/school-timetabling/RESULTS.md`, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps with one seed:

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

Both lines end on the same objective: same seed, same steps, same scoring. Compare two rates only
when the two solves end on the same objective: then they made the same moves, and the difference is
the scoring. (The last line is faster only because its search visits other timetables.) The rate also changes as the search moves on, so compare at the same step count. The
figures are CPU time, the median of five runs. The first three lines made the same moves, and so did
the next two.

| Measured on the M school, 2 million steps | Million steps per second |
| --- | --- |
| default solve, seventeen constraints | 1.36 |
| picks, seventeen constraints | 1.34 |
| picks, seventeen constraints and the constraint of step 2 at weight 0 | 1.37 |
| picks, seventeen constraints and the constraint of step 2 at weight 20 | 0.37 |
| picks, the same with the delta of step 4 | 1.30 |
| default solve, eighteen constraints (step 5) | 1.47 |

**Quality at a fixed time.** A constraint changes what the search can reach, so compare scores
at the same budget over several seeds, before and after. The canonical domain is
benchmark track 2, `school-timetabling-compare`, which solves the schools of `gen_canonical`
with the engine and with the CP-SAT model and rescores both with `validate.py`; the S, M and L
schools are its instances `canonical_6`, `canonical_12` and `canonical_24`:

```sh
cd benchmarks/school-timetabling/cpsat
export OPTIMARU_USE_CASES=school_timetabling   # keep it set: uv rebuilds when it changes
uv sync
uv run school-timetabling-compare --instance canonical_6 --instance canonical_12 \
  --instance canonical_24 --seconds 10 --seed 1   # --seed 2, 3, ... for more seeds
```

The C++ quality bench `benchmarks/school-timetabling/cpp/st_quality_bench.cpp` (which solves
the instance files `school_timetabling_cpsat/gen_quickstart.py` writes) and
`school-timetabling-quickstart-compare` are track 1: they run the quickstart domain and say
nothing about a canonical constraint. Partial timetabling is track 3
(`school-timetabling-partial-compare`); see the
[benchmark README](../../../benchmarks/school-timetabling/README.md).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/st/score/constraint/<subject>_cost.hpp` | new | | `delta_cost`, `sums_member_facts` | weight |
| `cpp/st/canonical_constraints.hpp` | include, `add` | | | |
| `cpp/st/score/calculation/objective_weights.hpp`, `cpp/st/canonical_solver.cpp`, `cpp/bindings.cpp`, `_core.pyi` | | | | weight field |
| `_constraints/special_room_last_period_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/school_timetabling/cpp/st_canonical_plugin_test.cpp` | | case, catalog | | catalog row |
| `tests/school_timetabling/test_*.py` (four files) | | names, counts, weight dicts | | expected scores |
| `docs/use-cases/school-timetabling/python.md`, `README.md` | | table row | | defaults |
| `cpp/st/score/calculation/canonical_score_calculator.cpp` (+ `.hpp`) | | | | the term |
| `benchmarks/school-timetabling/cpsat` | | the plugin, `validate.py` | | results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
