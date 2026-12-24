# Bed allocation: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its
twelve constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | one C++ test case, four counts in the tests |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `unusedRoomEquipmentCost` multiplies the length of each stay in nights
by the number of equipment items the patient neither needs nor prefers. It keeps equipped
rooms free for the patients who need them. Every snippet below was compiled and run, and every
figure measured, on 0.20.0, the first release with a single scoring path. Timing results may
vary with the solver version.

## How a plan is scored

A stay is assigned a bed. The score is kept per **unit**: one bed, or the "no bed"
value, with the stays assigned to it as its **members**. A move changes one or two
stays, so only the units they leave and join are scored again.

Every solve scores on an **assembly**: one component per constraint, `cpp/ba/score/constraint/`,
kept current move by move.

| | `ba.solve(plan)` | `ba.solve(plan, constraints=[...])` |
| --- | --- | --- |
| Constraints | the twelve, at their defaults | the ones you list, with your settings |
| Steps per second | 11.9 million | 12.0 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The search is the same for both, so a seeded solve with `get_constraints()` ends on the score of
the default solve of the same length. The speeds are the demo instance (80 stays, 13 beds), 2 million
steps, one thread of an Apple M4 Max; [step 6](#6-measure) has the script.

`ScoreCalculator` (`cpp/ba/score/calculation/score_calculator.cpp`) computes the default score from
nothing. It gives `calculate_score` and the final score of a default solve, and `ba_plugin_test`
checks the default assembly against it on 500 random plans and over 3,000 random moves.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.bed_allocation as ba
from optimaru.bed_allocation.constraints import DepartmentSpecialtyCost, UnassignedStaysCost, get_constraints
from optimaru.bed_allocation.demo import generate_demo_data

plan = generate_demo_data()
changed = {"department_specialty_cost", "unassigned_stays_cost", "department_max_age_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/bed_allocation/constraints.py).
Stop here if the constraint you need is one of the twelve.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

Ten of the twelve constraints are a sum of one term per stay, and
[`score/constraint/common.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp)
has a base for that. Pick the base by what the term reads:

| The term reads | Base | You write |
| --- | --- | --- |
| the stay and its room | `PerStayRoomConstraint` | `roomCost(plan, roomIndex, stayIndex)` |
| the stay and its bed, or the "no bed" value | `PerStayConstraint` | `stayCost(plan, unit, stayIndex)` |

The example reads the room, so it is one function. Four edits:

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

`roomCost` reads only the problem's facts (the stay, the room), never where other
stays are: it is read once per solve (step 4). The base's other cost functions are
`final`, so a move and a full re-cost read the same numbers.

The name passed to the base, `"unusedRoomEquipmentCost"`, is the struct name with a
lower-case first letter. Python derives `unused_room_equipment_cost` from it.

The defaults live in these two constants and nowhere else; Python reads them through
`ba.constraint_info()`. `kDefaultLevel` is `Hard`, `Medium` or `Soft`, and the weight is
in units of that level. A medium constraint states its weight in medium units
(`unassignedStaysCost`: 1): the domain folds the medium level into the engine's score
itself (`kMediumFold` in `domain.hpp`), so no weight carries the 10^9. A hard constraint
returns whole numbers, because a hard contribution is rounded per bed.

**2. The assembly**, `cpp/ba/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<UnusedRoomEquipmentCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/bed_allocation/_constraints/unused_room_equipment_cost.py`:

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

**4. Its default instance**, in `optimaru/bed_allocation/constraints.py`: the import `from ._constraints.unused_room_equipment_cost import UnusedRoomEquipmentCost`, `unused_room_equipment_cost =
UnusedRoomEquipmentCost()` with the other instances, that instance in `_DEFAULTS`
before `mixed_gender_room_cost` (the per-bed constraints come first, the one global
last), and both names in `__all__`.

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

On the demo instance that sum is 143. A default solve of the same length
(`constraints=None`) leaves it at 150.

What the base gave you: `cost()` of a bed is the sum of `roomCost` over its stays, and
`sums_member_facts()` tells the engine that each term is a fact of the problem. When a solve
starts the engine calls every `roomCost` once per stay and room, and adds the weighted terms of all
the constraints on this base into one table. A move then reads two entries of that table, for the bed
the stay leaves and the bed it joins, however many constraints are in it.

A constraint at weight 0 costs a move nothing. The engine leaves it out of every move and
computes it only when a solve starts and ends, and when `ba.constraint_costs()` reports it.
`get_constraints()` now returns thirteen constraints, the new one at weight 0. Solving with
that list ran at 12.0 million steps per second, against 12.0 with the twelve, and
ends on the same score.

## 3. Check it

**A case worked out by hand**, in `tests/bed_allocation/cpp/ba_plugin_test.cpp`,
next to the other single-component cases in `verifyPartialAssemblies()`:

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

**The counts.** A thirteenth constraint fails four checks that count or list the catalog.
Update them:

- `ba_plugin_test.cpp`: `constraint_totals().size() == 12`, and `rows.size() == 12` in
  `verifyCatalog()`. Add the new row there, before `mixedGenderRoomCost`. `rowIs()`
  expects a constraint that is on by default, so check the new row's fields directly
  (`!rows[11].default_enabled`);
- `tests/bed_allocation/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list), and
  `test_constraint_info_reports_the_cpp_defaults` (`EXPECTED_INFO`, and its assertion
  that every row is on by default).

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
ba.solve(plan, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

`ba_plugin_test` does the same for the default assembly, which now holds the constraint:
3,000 random moves, each score against a full recompute, and 9,000 random changes priced before
they are made.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `ba.constraint_info()`; add the row. The notebook
`examples/bed-allocation.ipynb` prints the constraint list.

## 4. Make it cheaper per move

Most changes a search tries are rejected, so the engine asks what a change would cost before it
writes it (a **preview**), and writes only the ones it keeps. What a constraint does then depends on
its base:

| The constraint is | Use | Per change | Example to copy |
| --- | --- | --- | --- |
| a sum of per-stay terms, each a fact of the problem | `PerStayConstraint` / `PerStayRoomConstraint` | nothing of its own: two reads of the table all of them share | step 2 |
| a sum over pairs of stays in one bed | `BaUnitConstraint` with `delta_cost()` and `batch_delta_cost()` | what the two functions read | [`bed_conflict_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/bed_conflict_cost.hpp): the nights the other stays already fill, from the shared counts below |
| anything that spans beds (a room, a department, the whole plan) | a global: a `MemberChangeGlobalConstraint` that keeps its own totals in `on_member_changed()`, or one that reads counts a shared context keeps, with `change_preview_cost()` and `batch_preview_cost()` | what the previews read | [`mixed_gender_room_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/mixed_gender_room_cost.hpp), the second kind: its total is kept by `NightOccupancy` |

The example of step 2 is in the first row, so there is nothing left to do for it: with it at weight 5
the solve ran at 11.8 million steps per second, and a table of your own in `roomCost` buys nothing.

**Write the delta.** A unit constraint with `cost()` alone is correct: the engine then recomputes the
whole bed on every change, which for a constraint over pairs is quadratic in the stays of the bed.
`delta_cost()`, announced by `supports_delta()`, returns what one stay adds given the others, and must
equal `cost(with the stay) - cost(without it)` exactly.

**Answer the previews.** One constraint that does not answer them makes the engine write and undo
every change of the solve, whatever the other twelve do. `supports_change_preview()` says the
constraint can price one stay moving, which a unit constraint does with `delta_cost()`, asked while
the stay is still where it was. `supports_batch_preview()` says it can price several at once, a swap
of two stays for one: `batch_delta_cost()` for a unit constraint, `batch_preview_cost()` for a
global. `full_assert` (step 3) compares every delta and preview with the full recompute.

**Share counts between constraints.** When several constraints read the same running
counts, keep them once in a `SharedConstraintContext` (see
[Extending a use case](../../extending.md)): `NightOccupancy` in `common.hpp`
counts the stays per night of every bed and, per gender, of every `SAME_GENDER`
room. It hears each join and leave itself, before the constraints, so
`bedConflictCost` reads how many nights a stay would share and
`mixedGenderRoomCost` reads the mixed pairs it keeps. A new global whose whole cost is read off the
context derives from `optimaru::ContextGlobalConstraint<BedPlan, NightOccupancy>` and writes
`cost()` and its previews from `context()`, as `mixed_gender_room_cost.hpp` does; the engine then
sends it no change. A unit constraint binds the same context with three overrides, as
`bed_conflict_cost.hpp` does: `shared_context_key()` returns `NightOccupancy::kKey`,
`create_shared_context()` makes a `NightOccupancy`, and `bind_shared_context()` keeps
`&optimaru::shared_context_as<NightOccupancy>(context)`; its reset calls `resetOnce(plan)`.

**Say which units the constraint can charge.** `scoped_units()` returns the units the constraint
is ever non-zero for, and the engine skips it on the others.
`PerStayRoomConstraint` already returns the real beds, so the "no bed" value is
never asked.

**Keep raw costs whole numbers.** Every constraint here counts nights, so sums stay exact
and a hard total is never rounded. A hard term that is not whole also stays out of the shared table.
Return `static_cast<double>` of an integer count.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search
follows the weight by itself, since it scores on the assembly. The full recompute must follow too:
`ba_plugin_test` compares the two on random plans, so it fails from the moment the
weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 2.0;`.
It must be a whole number, because the full recompute adds in `int64`; a `static_assert` in
`score_calculator.cpp` refuses anything else.

**2. The term**, in `cpp/ba/score/calculation/score_calculator.cpp`. Include the header, read the
weight off the component, add the level to the `static_assert`, and add the term
to `ScoreCalculator::singleStayImpact()`:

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

That is all for a per-stay constraint. The default solve ran at 12.0 million steps per second with
the thirteenth constraint in it. A constraint over pairs adds its sum to the loops over the beds or
the rooms in `ScoreCalculator::score()`, which are allowed to be slow: no move runs them.

**3. What else moves.** A constraint that is on by default changes every default score:

- the catalog checks of step 3 again: the row's weight, and that it is on by default;
- the hand-computed scores in `tests/bed_allocation/cpp/ba_test.cpp` (with the
  example at weight 2, one case that expected a soft score of 0 gets -12) and any
  Python test that expects a score at the defaults;
- the tables and the "twelve" in [README.md](README.md), [python.md](python.md),
  `constraints.py`, `__init__.py`, `_core.pyi` and `common.hpp`;
- the CP-SAT model the benchmark compares against, `external_solver.bed_allocation`
  in [external-solver](https://github.com/optimaru/external-solver). Without the
  same constraint there, [`benchmarks/bed-allocation`](../../../benchmarks/bed-allocation)
  no longer compares one objective;
- the published results in `benchmarks/bed-allocation/README.md`, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps with one seed:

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

Both lines end on the same soft score: same seed, same steps, same scoring.

Compare two rates only when the two solves end on the same score: then they made the same moves, and
the difference is the scoring. A solve with other constraints visits other plans, and its rate
differs for that reason too. Below, the first three lines made the same moves.

| Measured on the demo instance, 2 million steps | Million steps per second |
| --- | --- |
| default solve, twelve constraints | 11.9 |
| picks, twelve constraints | 12.0 |
| picks, twelve and the constraint of step 2 at weight 0 | 12.0 |
| picks, twelve and the constraint of step 2 at weight 5 | 11.8 |
| default solve, thirteen constraints (step 5, weight 2) | 12.0 |

Each figure is the median of five runs, all taken in one session. Runs of one line differ by 1 to 3
percent, so none of the differences above is outside the noise.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after:

```sh
cmake --build build --target ba_quality_bench
uv run --project benchmarks/bed-allocation/cpsat \
    python benchmarks/bed-allocation/dump_instances.py /tmp/ba        # the comparison instances
./build/bed_allocation/ba_quality_bench /tmp/ba/<name>.batxt 10 1    # seconds, seed
```

`ba_quality_bench` runs the default solve only, so it measures a constraint after step 5.
Build the tree before and after the change into two build directories and run the
two binaries in turn on the same instances and seeds. The comments on `Solver::Config` in
[`solver.hpp`](../../../optimaru/bed_allocation/cpp/ba/solver.hpp) show what
such a comparison reports. Against CP-SAT: `uv run bed-allocation-compare --seconds 10
--workers 8` in `benchmarks/bed-allocation/cpsat`
([README](../../../benchmarks/bed-allocation/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ba/score/constraint/<subject>_cost.hpp` | new | | delta, previews | weight |
| `cpp/ba/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unused_room_equipment_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/bed_allocation/cpp/ba_plugin_test.cpp` | | case, counts | | |
| `tests/bed_allocation/test_constraint_specs.py` | | lists | | |
| `docs/use-cases/bed-allocation/README.md`, `python.md` | | table row | | defaults |
| `cpp/ba/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/bed_allocation/cpp/ba_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/bed-allocation` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
