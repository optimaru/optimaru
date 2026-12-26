# Bed allocation: adding a constraint, step by step

Add a constraint to bed allocation in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its twelve constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | one C++ test case, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `unusedRoomEquipmentCost`: the nights a stay spends in a room times the equipment of that room the patient neither requires nor prefers. It keeps equipped rooms free for the patients who need them.

## How a plan is scored

- The score is kept per **unit**. A unit is one bed, or the "no bed" value; its **members** are the stays assigned to it. A move changes one or two stays, so only the units they leave and join are scored again.
- Every solve searches on an **assembly**, one component per constraint (`cpp/ba/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve and `calculate_score` report the score of the full recompute, `ScoreCalculator` in `cpp/ba/score/calculation/score_calculator.cpp`: the twelve written out by hand. Tests check that both give the same score.

## 1. Change a constraint that exists

```python
import optimaru.bed_allocation as ba
from optimaru.bed_allocation.constraints import DepartmentSpecialtyCost, UnassignedStaysCost, get_constraints
from optimaru.bed_allocation.demo import generate_demo_data

plan = generate_demo_data()
changed = {"department_specialty_cost", "unassigned_stays_cost", "department_max_age_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    DepartmentSpecialtyCost(weight=40),                                # heavier (default 10)
    UnassignedStaysCost(level="hard"),                                 # medium by default
]                                                                      # department_max_age_cost: dropped
result = ba.solve(plan, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished plan with other picks:

```python
from optimaru.bed_allocation.constraints import score

raw = ba.constraint_costs(result.to_core(), picks)  # raw cost of every constraint, per bed
print(score(raw, picks))                            # the score those picks give this plan
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Ten of the twelve are a sum of one term per stay. Pick the base in [`score/constraint/common.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp) by what the term reads:

| The term reads | Base | You write |
| --- | --- | --- |
| the stay and its room | `PerStayRoomConstraint` | `roomCost(plan, roomIndex, stayIndex)` |
| the stay and its bed, or the "no bed" value | `PerStayConstraint` | `stayCost(plan, unit, stayIndex)` |

**1. The component**, `optimaru/bed_allocation/cpp/ba/score/constraint/unused_room_equipment_cost.hpp`:

```cpp
#ifndef BA_SCORE_CONSTRAINT_UNUSED_ROOM_EQUIPMENT_COST_HPP
#define BA_SCORE_CONSTRAINT_UNUSED_ROOM_EQUIPMENT_COST_HPP

#include <algorithm>

#include "ba/score/constraint/common.hpp"

namespace ba {

// Soft, off by default (weight 0): unusedRoomEquipmentCost — every night a
// stay spends in a room, weighed by the equipment of that room the patient
// neither requires nor prefers. Raw cost per bed = sum over its stays of
// nights * (unused items), so 0 = no equipped room is taken by a patient with
// no use for its equipment.
struct UnusedRoomEquipmentCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UnusedRoomEquipmentCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("unusedRoomEquipmentCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        const auto listed = [](const std::vector<int>& ids, int id) {
            return std::find(ids.begin(), ids.end(), id) != ids.end();
        };
        std::int64_t unused = 0;
        for (int id = 0; id < plan.equipmentTypeCount; ++id) {
            if (!plan.roomHasEquipment(roomIndex, id)) continue;
            if (!listed(stay.requiredEquipmentIds, id) && !listed(stay.preferredEquipmentIds, id))
                ++unused;
        }
        return static_cast<double>(stay.nightCount() * unused);
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_UNUSED_ROOM_EQUIPMENT_COST_HPP
```

Rules for the component:

- `roomCost` reads only facts of the problem (the stay, the room), never where other stays are. The engine calls it once per stay and room when a solve starts, and moves read the results from a table.
- The name is the struct name with a lower-case first letter. Python derives `unused_room_equipment_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level: a medium weight does not carry the 10^9 (`kMediumFold` in `domain.hpp` does).
- A hard constraint returns whole numbers: hard contributions are rounded per bed.

**2. The assembly**, `cpp/ba/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<UnusedRoomEquipmentCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score and costs a move nothing.

**3. The Python spec**, `optimaru/bed_allocation/_constraints/unused_room_equipment_cost.py`:

```python
from ..._constraint import Constraint


class UnusedRoomEquipmentCost(Constraint):
    """Nights in a room, valued by the room equipment the patient has no use for. Opt-in: soft, weight 0."""

    name = "unused_room_equipment_cost"
    label_en = "Unused room equipment"
    label_ko = "쓰지 않는 병실 장비"
    description_en = (
        "For each stay: its nights times the number of equipment items of its room that the patient "
        "neither requires nor prefers. 0 means no equipped room is taken by a patient with no use for it."
    )
    description_ko = (
        "입원마다 재원 밤 수에, 병실 장비 중 환자가 필요로 하지도 선호하지도 않는 장비 수를 곱해 더합니다. "
        "0이면 장비를 쓰지 않는 환자가 장비를 갖춘 병실을 차지한 경우가 없습니다."
    )
```

**4. Its default instance**, in `optimaru/bed_allocation/constraints.py`: the import `from ._constraints.unused_room_equipment_cost import UnusedRoomEquipmentCost`, `unused_room_equipment_cost = UnusedRoomEquipmentCost()` with the other instances, that instance in `_DEFAULTS` before `mixed_gender_room_cost` (the per-bed constraints come first, the global last), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=bed_allocation
uv sync                                    # rebuilds optimaru.bed_allocation._core
```

```python
from optimaru.bed_allocation.constraints import UnusedRoomEquipmentCost

others = [spec for spec in get_constraints() if spec.name != "unused_room_equipment_cost"]
picks = [*others, UnusedRoomEquipmentCost(weight=5)]
config = ba.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = ba.solve(plan, config=config, constraints=picks)
print(sum(ba.constraint_costs(result.to_core(), picks)["unused_room_equipment_cost"]["costs"]))
```

On the demo instance this prints 143. A default solve of the same length leaves it at 150 (0.20.0).

## 3. Check it

**A case worked out by hand**, in `verifyPartialAssemblies()` of `tests/bed_allocation/cpp/ba_plugin_test.cpp`:

```cpp
    {  // unusedRoomEquipmentCost alone: six nights in a room with two items,
        // one of them preferred, so 6 nights * 1 unused item.
        BedPlan plan = makeBase();
        const int room = addRoom(plan, GenderLimitation::ANY_GENDER, 1, {"oxygen", "monitor"});
        const int stay = addStay(plan, 0, 5, Gender::MALE, addBed(plan, room));
        plan.stays[stay].patientPreferredEquipment = {"monitor"};
        ScoreCalculator::prepare(plan);
        DecomposedCalculator calculator;
        calculator.emplace<UnusedRoomEquipmentCost>(1.0);
        checkScore("unusedRoomEquipmentCost alone", scoreWith(calculator, plan), 0, 0, -6);
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=bed_allocation && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the thirteenth:

| File | What to add |
| --- | --- |
| `tests/bed_allocation/cpp/ba_plugin_test.cpp` | the two counts of 12, `constraint_totals().size()` and `rows.size()`; the new row in `verifyCatalog()`, before `mixedGenderRoomCost`, checked field by field (`!rows[11].default_enabled`), because `rowIs()` expects a constraint that is on by default |
| `tests/bed_allocation/test_constraint_specs.py` | the name in `test_list_constraints_matches_the_spec_names`; the row in `EXPECTED_INFO`, and the assertion beside it that every row is on by default |
| [README.md](README.md) | the row in the constraint table, equal to `ba.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ba.solve(plan, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a wrong score would not show.

## 4. Make it cheaper per move

Most changes a search tries are rejected. So the engine asks what a change would cost before it makes it (a **preview**), and makes only the ones it keeps. What a constraint does then depends on its base:

| The constraint is | Use | Per change | Example to copy |
| --- | --- | --- | --- |
| a sum of per-stay terms, each a fact of the problem | `PerStayConstraint`, `PerStayRoomConstraint` | nothing of its own: two reads of the table all of them share | step 2 |
| a sum over pairs of stays in one bed | `BaUnitConstraint` with `delta_cost()` and `batch_delta_cost()` | what the two functions read | [`bed_conflict_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/bed_conflict_cost.hpp) |
| anything that spans beds (a room, a department, the whole plan) | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | none here |
| the same, read off counts the constraints share | `ContextGlobalConstraint<BedPlan, NightOccupancy>` with `change_preview_cost()` and `batch_preview_cost()` | what the previews read | [`mixed_gender_room_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/mixed_gender_room_cost.hpp) |

The example is in the first row and has nothing left to cut.

- **Write the delta.** With `cost()` alone the engine recomputes the whole bed on every change. `delta_cost()`, announced by `supports_delta()`, returns what one stay adds given the others. It must equal `cost(with the stay) - cost(without it)` exactly.
- **Answer the previews.** One constraint that does not makes the engine write and undo every change of the solve. `supports_change_preview()` covers one stay that moves (a unit constraint answers with `delta_cost()`). `supports_batch_preview()` covers several at once, such as a swap: `batch_delta_cost()` for a unit constraint, `batch_preview_cost()` for a global. `full_assert` checks every delta and preview.
- **Share counts.** `NightOccupancy` in `common.hpp` counts the stays per night of every bed and, per gender, of every `SAME_GENDER` room. A unit constraint binds it with `shared_context_key()`, `create_shared_context()` and `bind_shared_context()`, and calls `resetOnce(plan)` in its reset, as `bed_conflict_cost.hpp` does.
- **Say which units it can charge.** `scoped_units()` returns them, and the engine skips the others. `PerStayRoomConstraint` returns the real beds, so "no bed" is never asked.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count. A hard term that is not whole stays out of the shared table.

## 5. Turn it on by default

Do this when every solve should use the constraint. `ba_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 2.0;`. It must be a whole number, because the full recompute adds in `int64`; a `static_assert` in `score_calculator.cpp` refuses anything else.

**2. The term**, in `cpp/ba/score/calculation/score_calculator.cpp`. Include the header, read the weight off the component, add the level to the `static_assert`, and add the term to `ScoreCalculator::singleStayImpact()`:

```cpp
constexpr std::int64_t kUnusedEquipmentWeight = integralWeight<UnusedRoomEquipmentCost>();
```

```cpp
    // soft 13: unusedRoomEquipmentCost — weigh by the room equipment the
    // patient neither requires nor prefers.
    const auto listed = [](const std::vector<int>& ids, int id) {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    };
    std::int64_t unused = 0;
    for (int id = 0; id < plan.equipmentTypeCount; ++id) {
        if (!plan.roomHasEquipment(roomIndex, id)) continue;
        if (!listed(stay.requiredEquipmentIds, id) && !listed(stay.preferredEquipmentIds, id))
            ++unused;
    }
    impact.soft += kUnusedEquipmentWeight * nights * unused;
```

A constraint over pairs adds its sum to the loops over the beds or the rooms in `ScoreCalculator::score()`. They may be slow: no move runs them.

**3. What states a score at the defaults**, and changes with it

- The catalog checks of step 3: the row's weight, and that it is on by default.
- Expected scores in `tests/bed_allocation/cpp/ba_test.cpp` and in the Python tests. With the example at weight 2, one case of `ba_test` that expected a soft score of 0 gets -12.
- The table and counts in [README.md](README.md), the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.bed_allocation` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/bed-allocation`](../../../benchmarks/bed-allocation) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.bed_allocation as ba
from optimaru.bed_allocation.constraints import get_constraints
from optimaru.bed_allocation.demo import generate_demo_data

plan = generate_demo_data()
steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    config = ba.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    result = ba.solve(plan, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  soft {result.score_soft}")
```

Both lines must end on the same soft score. Compare two rates only when the solves end on the same score: then they made the same moves, and the difference is the scoring.

Measured on the demo instance (optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of five runs). Runs differ by 1 to 3 percent, so these differences are noise.

| Assembly | Million steps per second |
| --- | --- |
| default solve, twelve constraints | 11.9 |
| picks, twelve constraints | 12.0 |
| picks, twelve and the example at weight 0 | 12.0 |
| picks, twelve and the example at weight 5 | 11.8 |
| default solve, thirteen constraints (step 5, weight 2) | 12.0 |

**What it buys**: compare the results at the same budget over several seeds, before and after.

```sh
cmake --build build --target ba_quality_bench
uv run --project benchmarks/bed-allocation/cpsat \
    python benchmarks/bed-allocation/dump_instances.py /tmp/ba        # the comparison instances
./build/bed_allocation/ba_quality_bench /tmp/ba/<name>.batxt 10 1    # seconds, seed
```

`ba_quality_bench` runs the default solve only, so it measures a constraint after step 5. Build the tree before and after the change into two directories and run the two binaries in turn. Against CP-SAT: `uv run bed-allocation-compare --seconds 10 --workers 8` in `benchmarks/bed-allocation/cpsat` ([README](../../../benchmarks/bed-allocation/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ba/score/constraint/<subject>_cost.hpp` | new | | delta, previews | weight |
| `cpp/ba/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unused_room_equipment_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/bed_allocation/cpp/ba_plugin_test.cpp` | | case, counts | | the row |
| `tests/bed_allocation/test_constraint_specs.py` | | lists | | the row |
| `docs/use-cases/bed-allocation/README.md` | | table row | | defaults |
| `cpp/ba/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/bed_allocation/cpp/ba_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/bed-allocation` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
