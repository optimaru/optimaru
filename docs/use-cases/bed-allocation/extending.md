# Bed allocation: adding a constraint, step by step

Add a constraint to bed allocation in six steps, from a change in Python to one that every solve uses by default.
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

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `unusedRoomEquipmentCost`: the nights a stay spends in a room times the equipment of that room the patient neither requires nor prefers. It keeps equipped rooms free for the patients who need them.

## How a plan is scored

- The score is kept per **unit**. A unit is one bed, or the "no bed" value; its **members** are the stays assigned to it. A move changes one or two stays, so only the units they leave and join are scored again.
- Every solve searches on an **assembly**, one component per constraint (`cpp/ba/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in `cpp/ba/score/calculation/score_calculator.cpp`, scores a finished plan with the same components, built from nothing. The tests compare the incremental score with it, and the default one with an independent scorer, [`ba_reference.hpp`](../../../tests/bed_allocation/cpp/ba_reference.hpp).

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Most constraints are a sum of one term per stay. Pick its base in [`score/constraint/common.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp) by what the term reads:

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

// Off by default (weight 0). Room equipment the patient has no use for. Per bed: the sum over its
// stays of nights * the items of the room that the patient neither requires nor prefers.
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

**2. The Python spec**, `optimaru/bed_allocation/_constraints/unused_room_equipment_cost.py`:

```python
from ..._constraint import Constraint


class UnusedRoomEquipmentCost(Constraint):
    """Nights in a room * its equipment the patient has no use for. Default: soft, weight 0 (off)."""

    name = "unused_room_equipment_cost"
    label_en = "Unused room equipment"
    label_ko = "쓰지 않는 병실 장비"
    description_en = (
        "For each stay: its nights times the number of equipment items of its room that the patient "
        "neither requires nor prefers. 0 means no equipped room is taken by a patient with no use for it."
    )
    description_ko = (
        "입원마다 환자에게 필요하지도 않고 환자가 선호하지도 않는 병실 장비 수에 재원 일수(박)를 곱해 더합니다. "
        "0이면 쓰지 않을 장비가 있는 병실에 배정된 환자가 없습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and costs a move nothing.

Build and use it:

```sh
export OPTIMARU_USE_CASES=bed_allocation
uv sync                                    # rebuilds optimaru.bed_allocation._core
```

The build also rewrites `optimaru/bed_allocation/_catalog.py`, which imports the class and makes its instance `unused_room_equipment_cost`. Commit that file with yours.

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

**A test file of its own**, `tests/bed_allocation/test_unused_room_equipment_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""unused_room_equipment_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.bed_allocation as ba
from optimaru.bed_allocation.constraints import UnusedRoomEquipmentCost, get_constraints

from .._settings import step_limited


def plan(*beds):
    """Two rooms with oxygen and a monitor, and a stay of 6 nights per bed given. The patients prefer a monitor."""
    return ba.BedPlan(
        [ba.Department("d0", "Dept", {"default": 1})],
        [ba.Room(f"r{i}", f"r{i}", equipment=["oxygen", "monitor"]) for i in range(2)],
        [ba.Bed(f"b{i}", i) for i in range(2)],
        [
            ba.Stay(f"s{i}", "", ba.Gender.MALE, 30, 0, 5, "default", patient_preferred_equipment=["monitor"], bed=bed)
            for i, bed in enumerate(beds)
        ],
    )


@pytest.mark.parametrize(
    ("beds", "costs"),
    [
        ([0, 1], [6, 6, 0]),  # the oxygen of each room, 6 nights
        ([0, 2], [6, 0, 0]),  # without a bed a stay keeps no equipment
        ([2, 2], [0, 0, 0]),
    ],
)
def test_the_cost_by_hand(beds, costs):
    picks = [UnusedRoomEquipmentCost(weight=5)]
    assert ba.constraint_costs(plan(*beds), picks)["unused_room_equipment_cost"]["costs"] == costs


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "unused_room_equipment_cost"]
    picks = [*others, UnusedRoomEquipmentCost(weight=5)]
    solved = ba.solve(plan(-1, -1), config=step_limited(ba, 5_000), constraints=picks, full_assert=True)
    assert (solved.score.hard, solved.score.medium, solved.score.soft) == (0, 0, -60)
```

```sh
uv run pytest -q tests/bed_allocation tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=bed_allocation && cmake --build build -j
ctest --test-dir build --output-on-failure        # ba_test and ba_plugin_test
```

The other tests find the new constraint by themselves. `ba_plugin_test` walks at random with every constraint at a weight and compares each bed's cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `ba.constraint_info()`, and a line to `CHANGELOG.md`.

**On a plan of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ba.solve(plan, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a wrong score would not show.

## 4. Make it cheaper per move

The engine asks what a change would cost before it makes it (a **preview**), and makes only the ones it keeps. What a constraint does then depends on its base:

| The constraint is | Use | Per change | Example to copy |
| --- | --- | --- | --- |
| a sum of per-stay terms, each a fact of the problem | `PerStayConstraint`, `PerStayRoomConstraint` | nothing of its own: two reads of the table all of them share | step 2 |
| a sum over pairs of stays in one bed | `BaUnitConstraint` with `delta_cost()` and `batch_delta_cost()` | what the two functions read | [`bed_conflict_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/bed_conflict_cost.hpp) |
| anything that spans beds (a room, a department, the whole plan) | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | none here |
| the same, read off counts the constraints share | `ContextGlobalConstraint<BedPlan, NightOccupancy>` with `change_preview_cost()` and `batch_preview_cost()` | what the previews read | [`mixed_gender_room_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/mixed_gender_room_cost.hpp) |

The example is in the first row and has nothing left to cut.

- **Write the delta.** With `cost()` alone the engine recomputes the whole bed on every change. `delta_cost()` returns what one stay adds given the others: exactly `cost(with the stay) - cost(without it)`.
- **Answer the previews.** One constraint that does not makes the engine write and undo every change of the solve. `supports_change_preview()` covers one stay that moves (a unit constraint answers with `delta_cost()`). `supports_batch_preview()` covers several at once, such as a swap: `batch_delta_cost()` for a unit constraint, `batch_preview_cost()` for a global. `full_assert` checks every delta and preview.
- **Share counts.** `NightOccupancy` in `common.hpp` counts the stays per night of every bed and, per gender, of every `SAME_GENDER` room. A unit constraint binds it with `shared_context_key()`, `create_shared_context()` and `bind_shared_context()`, and calls `reset_once(plan)` in its reset, as `bed_conflict_cost.hpp` does.
- **Say which units it can charge.** `scoped_units()` returns them, and the engine skips the others. `PerStayRoomConstraint` returns the real beds, so "no bed" is never asked.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count. A hard term that is not whole stays out of the shared table.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 2.0;`. What states a score at the defaults changes with it:

- Expected scores in `tests/bed_allocation/cpp/ba_test.cpp` and in the Python tests. With the example at weight 2, one case of `ba_test` that expected a soft score of 0 gets -12.
- The independent scorer, `tests/bed_allocation/cpp/ba_reference.hpp`, which `ba_plugin_test` compares the default score with on random plans: add the cost there, written out without the component.
- The constraint table in [README.md](README.md), the C++ comments and the Python docstrings.
- The published results of [`benchmarks/bed-allocation`](../../../benchmarks/bed-allocation) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Both lines must end on the same soft score. Compare two rates only when the solves end on the same score: then they made the same moves.

Measured on the demo instance (optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of five runs). Runs differ by 1 to 3 percent, so these differences are noise.

| Assembly | Million steps per second |
| --- | --- |
| default solve | 11.9 |
| picks, the defaults | 12.0 |
| picks, the defaults and the example at weight 0 | 12.0 |
| picks, the defaults and the example at weight 5 | 11.8 |
| default solve with the example (step 5, weight 2) | 12.0 |

**What it buys**: compare the results at the same budget over several seeds, before and after.

```sh
cmake --build build --target ba_quality_bench
uv run --project benchmarks/bed-allocation/cpsat bed-allocation-dump-instances /tmp/ba   # the comparison instances
./build/bed_allocation/ba_quality_bench /tmp/ba/<name>.batxt 10 1    # seconds, seed
```

`ba_quality_bench` runs the default solve only, so it measures a constraint after step 5. Build the tree before and after the change into two directories and run the two binaries in turn. Against CP-SAT: `uv run bed-allocation-compare --seconds 10 --workers 8` in `benchmarks/bed-allocation/cpsat` ([README](../../../benchmarks/bed-allocation/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ba/score/constraint/<subject>_cost.hpp` | new | | delta, previews | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/bed_allocation/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/bed-allocation/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/bed_allocation/cpp/ba_reference.hpp` | | | | the cost |
| the other tests in `tests/bed_allocation/` | | | | expected scores |
| `benchmarks/bed-allocation` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
