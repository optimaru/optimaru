# Semiconductor fab scheduling: adding a constraint, step by step

Add a constraint to fab scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its twenty constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-unit-formula) | Add a constraint, off by default | one header, a `Term`, four lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, the lists of constraints in the tests, the reference scorer |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | nothing for the example |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, one line in `ScoreCalculator::scoreOf` |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `lateLotsCost`: the number of lots that complete after their due time. `weightedTardinessCost` charges how late the lots are; this constraint charges how many are late.

## How a schedule is scored

- Each operation row (one lot, one route step) holds one number: its place in the order and its machine. The decoder ([`decoder.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/model/decoder.hpp)) derives the schedule from all of them, so changing one row can move every later operation.
- So all twenty constraints are **global**. They read one shared view of the decoded schedule, the `ScheduleEvaluator` ([`evaluator.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/calculation/evaluator.hpp)).
- After a move the evaluator decodes again from the earliest step that can change, and re-costs only the **units** whose operations moved: rows, lots, machines, groups of machines, resources and pins.
- Every solve searches on an **assembly**, one component per constraint (`cpp/fab/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator` in `cpp/fab/score/calculation/score_calculator.cpp`. Tests check that both give the same score and the same raw totals.

## 1. Change a constraint that exists

```python
import optimaru.semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.constraints import MaxQueueTimeCost, WeightedTardinessCost, get_constraints
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleModel

problem = SemiconductorScheduleModel.model_validate_json(open("tests/semiconductor_scheduling/fixtures/web_demo.json").read())
changed = {"weighted_tardiness_cost", "max_queue_time_cost", "machine_load_imbalance_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    WeightedTardinessCost(weight=40),                                  # heavier (default 10)
    MaxQueueTimeCost(level="soft"),                                    # hard by default
]                                                                      # machine_load_imbalance_cost: dropped
result = fab.solve(problem, time_limit_seconds=2, constraints=picks)
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.semiconductor_scheduling.constraints import score

raw = fab.constraint_costs(result, picks)  # raw total of every constraint
print(score(raw, picks))                   # the score those picks give this schedule
print(fab.constraint_items(result)["weighted_tardiness_cost"])  # one item per completed lot
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`. Here `exponent` and `offset` shape a constraint's total, not each lot.

## 2. A new constraint from one unit formula

A constraint is a struct in its own header. It gives a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

All twenty derive from `ScheduleViewConstraint` in [`score/constraint/common.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/common.hpp). The base binds the shared view and returns the total of the component's `Term`. You write no virtual function: only the `Term`, and the formula as a static function over one unit. The evaluator and the full recompute both call it. Pick the unit by what the constraint reads:

| The constraint reads | Static function | Example |
| --- | --- | --- |
| one operation row and its placement | `rowCost(schedule, row, p)` | `machine_preference_cost.hpp` |
| the route of one lot | `lotCost(schedule, lot, route, items)` | `cycle_time_cost.hpp` |
| the assignments of one machine, sorted | `machineCost(schedule, machine, rows, items)` | `missing_setup_time_cost.hpp` |
| the users of one auxiliary resource | `resourceCost(schedule, resource, rows, items)` | `auxiliary_resource_capacity_cost.hpp` |
| one pin | `pinCost(schedule, pin, actual)` | `pinned_assignments_cost.hpp` |
| the machine loads of one group | `machineLoad(rows)`, then `groupCost(loads, items)` | `machine_load_imbalance_cost.hpp` |
| the whole schedule | `scheduleCost(completions, items)` | `makespan_cost.hpp` |

The example reads the last step of one lot, so it is a `lotCost`. Six edits:

**1. The component**, `optimaru/semiconductor_scheduling/cpp/fab/score/constraint/late_lots_cost.hpp`:

```cpp
#ifndef FAB_SCORE_CONSTRAINT_LATE_LOTS_COST_HPP
#define FAB_SCORE_CONSTRAINT_LATE_LOTS_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Soft, off by default (weight 0): lateLotsCost — the number of late lots,
// whatever their delay and priority. Raw cost per lot with its last route step
// assigned = 1 when that step ends after the due time, else 0. 0 = every
// completed lot is on time.
struct LateLotsCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr Term kTerm = Term::LateLotsCost;

    explicit LateLotsCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("lateLotsCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t lotCost(const SemiconductorSchedule& schedule, int lot,
                                const ScorePlacement* const* route,
                                std::vector<std::int64_t>* items) {
        const Lot& l = schedule.lots[static_cast<std::size_t>(lot)];
        const ScorePlacement* last = route[l.operations.size() - 1];
        if (last == nullptr) return 0;
        return terms::emit(items, last->end > l.dueTime ? 1 : 0);
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_LATE_LOTS_COST_HPP
```

Rules for the component:

- `route` holds one placement per route step, `nullptr` where the decoder stopped the lot.
- `terms::emit()` adds the lot's item to the list that `fab.constraint_items()` returns: here 0 or 1 per completed lot.
- The name is the struct name with a lower-case first letter. Python derives `late_lots_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`: this use case has no medium level.
- A hard constraint returns whole numbers: hard totals are rounded per constraint.

**2. The `Term`**, in [`score_terms.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/calculation/score_terms.hpp): `LateLotsCost,` in `enum class Term` between `CycleTimeCost` and `MakespanCost`, and `kTermCount = 21`.

- The order of `Term` must equal the order of `defaultConstraints()`: `constraint_items()` pairs lists and names by position.
- The first `kHardTermCount` (14) terms are the hard ones. A soft constraint goes after them.

**3. The assembly**, `cpp/fab/constraints.hpp`: include the header and add one line to `defaultConstraints()`, after `CycleTimeCost`:

```cpp
    assembly.emplace<LateLotsCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**4. The two callers of the formula.** The full recompute, `rawCostsOf()` in `cpp/fab/score/calculation/score_calculator.cpp`, in the loop over the lots:

```cpp
        add(Term::LateLotsCost,
            LateLotsCost::lotCost(schedule, lot, route, list(Term::LateLotsCost)));
```

The evaluator, `ScheduleEvaluator::recost()` in `cpp/fab/score/calculation/evaluator.cpp`, in the loop over the dirty lots, with a field `late` added to `LotCache` in `evaluator.hpp`. `move()` replaces the lot's old value in the running total by the new one:

```cpp
        move(Term::LateLotsCost, c.late,
             LateLotsCost::lotCost(schedule, lot, route.data(), nullptr));
```

**5. The Python spec**, `optimaru/semiconductor_scheduling/_constraints/late_lots_cost.py`. A test looks for the word `Default:` in the docstring:

```python
from ..._constraint import Constraint


class LateLotsCost(Constraint):
    """Number of late lots, whatever their delay. Default: soft, weight 0 (opt-in)."""

    name = "late_lots_cost"
    label_en = "Late lots"
    label_ko = "납기 지연 로트 수"
    description_en = (
        "The number of lots with a completed route whose completion passes their due time, whatever the delay "
        "and the priority. One unit is one late lot; 0 means every completed lot is on time."
    )
    description_ko = (
        "공정을 모두 마친 로트 가운데 완료 시각이 납기를 넘긴 로트의 수입니다. 지연 시간과 우선순위는 따지지 않습니다. "
        "지연 로트 1개가 비용 1이며, 0이면 공정을 마친 모든 로트가 납기를 지킵니다."
    )
```

**6. Its default instance**, in `optimaru/semiconductor_scheduling/constraints.py`: the import `from ._constraints.late_lots_cost import LateLotsCost`, `late_lots_cost = LateLotsCost()` with the other instances, that instance in `_DEFAULTS` before `makespan_cost`, and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=semiconductor_scheduling
uv sync                                    # rebuilds optimaru.semiconductor_scheduling._core
```

```python
from optimaru.semiconductor_scheduling.constraints import LateLotsCost

problem = lots24()  # the benchmark instance, built by the script of step 6
others = [spec for spec in get_constraints() if spec.name != "late_lots_cost"]
picks = [*others, LateLotsCost(weight=50)]
config = fab.SolverConfig()
config.stop.step_limit = 500_000
config.stop.time_limit_seconds = 600
config.run.random_seed = 1
result = fab.solve(problem, config=config, constraints=picks)
print(fab.constraint_costs(result, picks)["late_lots_cost"]["costs"], result.total_weighted_tardiness)
```

This prints `[4.0] 96`: four late lots, at a weighted tardiness of 96. A default solve of the same length leaves 8 lots late, at 88 (0.20.0). Keep the time limit generous, or the solve does not repeat.

## 3. Check it

**Cases worked out by hand.** The positive case, in `testHandCalculated()` of `tests/semiconductor_scheduling/cpp/fab_test.cpp`:

```cpp
    check(raw(fab, Term::LateLotsCost) == 1, "fab: L1 ends 15 past its due 12 -> 1 late lot");
```

The zero case is there already: a loop over the zero fixture checks every term. In `fab_plugin_test.cpp`, add `{"lateLotsCost", 1}` to the map of `verifyRawCostsByHand()`, and this case to `verifyOverrides()`:

```cpp
    {
        // lateLotsCost is opt-in: weight 0 by default, so it scores at a weight.
        DecomposedCalculator calculator;
        defaultConstraints().weight("lateLotsCost", 5).into(calculator);
        const Score score = scoreWith(calculator, s);
        check(score.hard == -26 && score.soft == -(135.0 + 5 * 1),
              "(d) lateLotsCost at weight 5: L1 is the one late lot, 5 soft");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=semiconductor_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the twenty-first:

| File | What to add |
| --- | --- |
| `tests/semiconductor_scheduling/cpp/fab_fixtures.hpp` | `"lateLotsCost"` in `kTermNames`, before `"makespanCost"`. A missing name still compiles, and then `fab_plugin_test` crashes |
| `tests/semiconductor_scheduling/cpp/fab_plugin_test.cpp` | the count of 20 in `verifyCatalog()` and the new row, checked field by field, because `rowIs()` expects a constraint that is on by default; in `verifyComponentsAlone()`, read the weight from `defaultConstraints().info()` |
| `tests/semiconductor_scheduling/cpp/fab_test.cpp` | in `testCatalog()`, the count of 20, and `default_enabled == (default_weight > 0.0)` |
| `tests/semiconductor_scheduling/test_constraint_specs.py` | `NAMES`; the row in `test_constraint_info_reports_the_cpp_defaults`, and its assertion that every row is on by default; the weights in `test_weight_none_means_the_component_default` |
| [README.md](README.md) | the row in the constraint table, equal to `fab.constraint_info()`, and the "20" below it |

**The reference scorer.** `tests/semiconductor_scheduling/reference_semiconductor_scheduling.py` is a second scorer and decoder in plain Python, and `test_reference_parity.py` compares the engine with it. Add `"late_lots"` to `REFERENCE_NAMES` and `"late_lots_cost"` to `ENGINE_NAMES` (both before the makespan), `"late_lots": (False, 0.0)` to `DEFAULTS`, and the items to `constraint_costs()`, in the loop over the lots:

```python
            late_lots.append(int(last.end > lot.due_time))
```

with `late_lots = []` before the loop and `"late_lots": late_lots` in the dict it returns.

**Incremental against full.** Two checks catch different mistakes:

- The random walks of `fab_test` and `fab_plugin_test` compare every term of the evaluator with `rawCostsOf()`. A formula missing from one of the two callers fails here, and only here.
- A solve with every score checked against a rebuild raises `RuntimeError` ("Score corruption: ...") if a move leaves a unit stale. The rebuild uses the same evaluator, so it does not see a formula that is wrong or missing there:

```python
fab.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

**The CP-SAT model.** `external_solver.semiconductor_scheduling` in [external-solver](https://github.com/optimaru/external-solver) has one plugin per constraint, and its catalog equals `constraint_info()`. Add the plugin there, with a positive and a zero case in its parity test.

## 4. Make it cheaper per move

The example has nothing left to cut: its formula is one comparison, run only for the lots a move touched. Most of a step is the decode, which all constraints share. This use case differs from most others:

- **Every formula always runs.** The evaluator computes every `Term` at every score, picked or not and at any weight. A slow formula slows `fab.solve(problem)` from step 2 on.
- **Do not declare `idle_at_weight_zero()`.** Each component helps to keep the view that all of them read.

A constraint is cheap when its unit is small and its formula reads only that unit:

| The constraint reads | Re-costed when | Per call | Example to copy |
| --- | --- | --- | --- |
| a row | its placement moved | O(1) | [`machine_preference_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/machine_preference_cost.hpp) |
| a lot's route | any step of the lot moved | the lot's steps | [`max_queue_time_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/max_queue_time_cost.hpp) |
| a machine's sequence | an assignment joined, left or moved on it; the rows come sorted once for all machine constraints | the machine's assignments | [`missing_setup_time_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/missing_setup_time_cost.hpp) |
| a resource's users | one of them moved | a sweep over its users | [`auxiliary_resource_capacity_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/auxiliary_resource_capacity_cost.hpp) |
| a group of machines | one of its machines changed; each machine's load is cached in `MachineCache` | the group's machines | [`machine_load_imbalance_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/machine_load_imbalance_cost.hpp) |
| the whole schedule | any row moved; it reads the lots' cached completions | all lots | [`makespan_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/makespan_cost.hpp) |

- **Another kind of unit** needs a new cache and dirty list in the evaluator, filled in `markRowDirty()` or `markMachineDirty()`, and the same loop in `rawCostsOf()`.
- **Read the lookups of `prepare()`.** `ScoreCalculator::prepare()` builds tables of the facts once, before a solve: `setupByKey`, `transportByGroup`, `lastOptionOfMachine`, `pinOfRow`, `rowsUsingResource` and more, described in [`domain.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/model/domain.hpp). Add your own table there.
- **Keep raw costs whole numbers, with `checked::` arithmetic.** Every raw cost is an `int64`. `checked::add`, `sub` and `mul` in `domain.hpp` throw `OverflowError` instead of wrapping.

## 5. Put it on the default path

Do this when every solve should use the constraint. `fab_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 50.0;`. A soft weight need not be whole.

**2. The term**, in `cpp/fab/score/calculation/score_calculator.cpp`. Read the weight off the component:

```cpp
constexpr double kLateLotsWeight = LateLotsCost::kDefaultWeight;
```

and add it to the list that `ScoreCalculator::scoreOf()` sums, between cycle time and makespan. The order must be that of the catalog, because the two scores are compared bit for bit:

```cpp
                                       std::pair{kLateLotsWeight, Term::LateLotsCost},
```

The Python reference gets the weight too: `"late_lots": (False, 50.0)` in `DEFAULTS`.

A constraint that is hard by default needs more: its `Term` goes into the hard block, `kHardTermCount` grows by one, and the `static_assert` in `score_calculator.cpp` takes it in. Hard default weights must be 1, because `scoreOf()` adds the hard terms unweighted.

**3. What states a score at the defaults**, and changes with it

- Expected scores in `fab_test.cpp` and in `verifyOverrides()` of `fab_plugin_test.cpp`; the row in `verifyCatalog()` and in `test_constraint_info_reports_the_cpp_defaults`.
- The table and counts in [README.md](README.md), the C++ comments and the Python docstrings.
- The weight in the CP-SAT model, and then the published results of [`benchmarks/semiconductor-scheduling`](../../../benchmarks/semiconductor-scheduling) and `CHANGELOG.md`. Until the model has the same weight, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, on lots24 of the benchmark.

```python
import random
import time

import optimaru.semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.constraints import get_constraints
from optimaru.semiconductor_scheduling.models import (
    LotModel,
    MachineModel,
    MachineOptionModel,
    OperationModel,
    SemiconductorScheduleModel,
)


def lots24() -> SemiconductorScheduleModel:
    """lots24 of benchmarks/semiconductor-scheduling: 24 lots of 4 steps on 6 machines."""
    rng = random.Random(3)
    families = ["PHOTO", "ETCH", "DIFF"]
    machines = [MachineModel(id=f"{family}{m}", group=family) for family in families for m in range(2)]
    lots = []
    for lot in range(24):
        operations = []
        for step in range(4):
            family = families[step % len(families)]
            options = [MachineOptionModel(machine_id=f"{family}{m}", duration=rng.randint(2, 8)) for m in range(2)]
            operations.append(OperationModel(id=f"S{step}", family=family, eligible_machines=options))
        lots.append(
            LotModel(
                id=f"L{lot}",
                product=f"P{lot % 3}",
                release_time=rng.randint(0, 10),
                due_time=rng.randint(40, 80),
                operations=operations,
            )
        )
    return SemiconductorScheduleModel(lots=lots, machines=machines)


problem = lots24()
steps = 500_000
for label, picked in (("default", None), ("get_constraints", get_constraints())):
    config = fab.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.process_time()
    result = fab.solve(problem, config=config, constraints=picked)
    seconds = time.process_time() - start
    print(f"{label:16s} {steps / seconds / 1e3:6.1f} k steps/s  {result.score_hard} hard {result.score_soft} soft")
```

Both lines must end on the same score: they make the same moves. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on lots24 (optimaru 0.20.0, one thread of an Apple M4 Max, 500,000 steps, median of five runs). Runs of one row differ by up to 6 thousand steps per second, so these differences are noise.

| Assembly | Thousand steps per second |
| --- | --- |
| default solve, twenty constraints | 94.0 |
| picks, `get_constraints()`, twenty constraints | 93.2 |
| picks, twenty and the example at weight 0 | 93.5 |
| picks, twenty and the example at weight 50 | 93.9 |
| default solve, twenty-one constraints (step 5) | 94.9 |

**What it buys**: compare the results at the same budget over several seeds, with and without the constraint (`others` and `picks` of step 2).

```python
for seed in range(1, 6):
    config = fab.SolverConfig()
    config.stop.step_limit = 500_000
    config.stop.time_limit_seconds = 600
    config.run.random_seed = seed
    for picked in (others, picks):
        result = fab.solve(problem, config=config, constraints=picked)
        late = fab.constraint_costs(result)["late_lots_cost"]["costs"][0]
        print(seed, late, result.total_weighted_tardiness, result.makespan)
```

Without the constraint the five solves left 6 to 8 lots late; with it at weight 50, 4 each time, at a weighted tardiness of 93 to 111 instead of 82 to 105 (0.20.0). Fewer lots are late, and those wait longer.

Against CP-SAT: `uv run semiconductor-scheduling-compare --seconds 10 --workers 8` in `benchmarks/semiconductor-scheduling/cpsat` ([README](../../../benchmarks/semiconductor-scheduling/README.md)). It uses the default constraints, so it measures a constraint after step 5.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fab/score/constraint/<subject>_cost.hpp` | new | | | weight |
| `cpp/fab/score/calculation/score_terms.hpp` | `Term`, `kTermCount` | | | |
| `cpp/fab/constraints.hpp` | include, `emplace` | | | |
| `cpp/fab/score/calculation/score_calculator.cpp` | `rawCostsOf()` | | | `scoreOf()` |
| `cpp/fab/score/calculation/evaluator.cpp`, `evaluator.hpp` | `recost()`, cache field | | a new unit, if any | |
| `_constraints/late_lots_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/semiconductor_scheduling/cpp/fab_fixtures.hpp` | | `kTermNames` | | |
| `tests/semiconductor_scheduling/cpp/fab_test.cpp` | | case, count | | expected score |
| `tests/semiconductor_scheduling/cpp/fab_plugin_test.cpp` | | cases, counts, weights | | expected scores, row |
| `tests/semiconductor_scheduling/test_constraint_specs.py` | | lists | | row |
| `tests/semiconductor_scheduling/reference_semiconductor_scheduling.py` | | the constraint | | weight |
| `docs/use-cases/semiconductor-scheduling/README.md` | | table row | | defaults |
| external-solver, `benchmarks/semiconductor-scheduling` | | the same constraint | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
