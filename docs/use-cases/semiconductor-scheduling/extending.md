# Semiconductor fab scheduling: adding a constraint, step by step

Add a constraint to fab scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | nothing for the example |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `lateLotsCost`: the number of lots that complete after their due time. `weightedTardinessCost` charges how late the lots are; this constraint charges how many are late.

## How a schedule is scored

- Each operation row (one lot, one route step) holds one number: its place in the order and its machine. The decoder ([`decoder.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/model/decoder.hpp)) derives the schedule from all of them, so changing one row can move every later operation.
- So every constraint is **global**. They all read one shared view of the decoded schedule, the `ScheduleEvaluator` ([`evaluator.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/calculation/evaluator.hpp)).
- After a move the evaluator decodes again from the earliest step that can change, and prices again only what moved: operations, lots, machines, groups of machines, resources and pins.
- Every solve searches on an **assembly**, one component per constraint (`cpp/fab/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `rawCostsOf()` in [`score_calculator.cpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/calculation/score_calculator.cpp), prices a whole schedule with the same formulas, without the evaluator. The tests compare the evaluator with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`. Here `exponent` and `offset` shape a constraint's total, not each lot.

## 2. A new constraint from one function

A constraint is a struct in its own header. It gives a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Every constraint derives from `ScheduleViewConstraint<YourCost, Per::...>` in [`score/constraint/common.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/common.hpp). The base returns the constraint's total in the shared view, so you write no virtual function: only what the constraint prices one by one (`Per`), and the raw cost of one such item as a static function. The evaluator and the full recompute find the function through the catalog. Pick `Per` by what the constraint reads:

| The constraint reads | `Per::` | Static function | Example |
| --- | --- | --- | --- |
| one operation and its placement | `Operation` | `rowCost(schedule, row, p)` | `machine_preference_cost.hpp` |
| the route of one lot | `Lot` | `lotCost(schedule, lot, route, items)` | `cycle_time_cost.hpp` |
| the assignments of one machine, sorted | `Machine` | `machineCost(schedule, machine, rows, items)` | `missing_setup_time_cost.hpp` |
| the users of one auxiliary resource | `Resource` | `resourceCost(schedule, resource, users, items)` | `auxiliary_resource_capacity_cost.hpp` |
| one pin | `Pin` | `pinCost(schedule, pin, actual)` | `pinned_assignments_cost.hpp` |
| the machine loads of one group | `MachineGroup` | `groupCost(loads, items)` | `machine_load_imbalance_cost.hpp` |
| the whole schedule | `Schedule` | `scheduleCost(schedule, placements, items)` | `makespan_cost.hpp` |

The arguments are described at `Per`, in [`score_terms.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/calculation/score_terms.hpp). The example reads the last step of one lot, so it is `Per::Lot`.

**1. The component**, `optimaru/semiconductor_scheduling/cpp/fab/score/constraint/late_lots_cost.hpp`:

```cpp
#ifndef FAB_SCORE_CONSTRAINT_LATE_LOTS_COST_HPP
#define FAB_SCORE_CONSTRAINT_LATE_LOTS_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Off by default (weight 0). Lots that complete after their due time, whatever the delay and the
// priority. Per lot with its last route step assigned: 1 when it is late, else 0.
struct LateLotsCost final : ScheduleViewConstraint<LateLotsCost, Per::Lot> {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LateLotsCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("lateLotsCost", weight, kDefaultLevel) {}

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

**2. The Python spec**, `optimaru/semiconductor_scheduling/_constraints/late_lots_cost.py`:

```python
from ..._constraint import Constraint


class LateLotsCost(Constraint):
    """Number of late lots, whatever their delay. Default: soft, weight 0 (off)."""

    name = "late_lots_cost"
    label_en = "Late lots"
    label_ko = "납기 지연 로트 수"
    description_en = (
        "The number of lots with a completed route whose completion passes their due time, whatever the delay "
        "and the priority. One unit is one late lot; 0 means every completed lot is on time."
    )
    description_ko = (
        "공정을 모두 마친 로트 가운데 납기를 넘겨 완료된 로트의 수입니다. 지연 시간과 우선순위는 반영하지 않습니다. "
        "지연 로트 1개가 비용 1이며, 0이면 공정을 마친 모든 로트가 납기를 지킵니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it:

```sh
export OPTIMARU_USE_CASES=semiconductor_scheduling
uv sync                                    # rebuilds optimaru.semiconductor_scheduling._core
```

The build also rewrites `optimaru/semiconductor_scheduling/_catalog.py`, which imports the class and makes its instance `late_lots_cost`. Commit that file with yours.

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

**A test file of its own**, `tests/semiconductor_scheduling/test_late_lots_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""late_lots_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.constraints import LateLotsCost, get_constraints, score
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleModel

OTHERS = [spec for spec in get_constraints() if spec.name != "late_lots_cost"]


def problem_of(*lots):
    """One machine; every lot is (due time, the start of its one step of length 4, or None)."""
    step = {"id": "S", "family": "ETCH", "eligible_machines": [{"machine_id": "M", "duration": 4}]}
    return SemiconductorScheduleModel.model_validate(
        {
            "machines": [{"id": "M", "group": "ETCH"}],
            "lots": [
                {"id": f"L{i}", "product": "P", "due_time": due, "operations": [step]}
                for i, (due, _) in enumerate(lots)
            ],
            "assignments": [
                {"lot_id": f"L{i}", "operation_id": "S", "machine_id": "M", "start": start, "end": start + 4}
                for i, (_, start) in enumerate(lots)
                if start is not None
            ],
        }
    )


@pytest.mark.parametrize(
    ("lots", "late"),
    [
        ([(4, 0), (20, 4)], [0, 0]),  # on time, one of them to the minute
        ([(3, 0), (5, 4), (20, 8)], [1, 1, 0]),  # 1 and 3 past the due time: both count once
        ([(3, None), (3, 0)], [1]),  # the lot without an assignment has no item
    ],
)
def test_the_cost_by_hand(lots, late):
    problem = problem_of(*lots)
    assert fab.constraint_items(problem)["late_lots_cost"] == late
    assert fab.constraint_costs(problem)["late_lots_cost"]["costs"] == [sum(late)]


def test_it_counts_once_it_has_a_weight():
    raw = fab.constraint_costs(problem_of((3, 0)))
    assert score(raw, [*OTHERS, LateLotsCost(weight=50)]).soft == score(raw).soft - 50


def test_a_solve_keeps_the_score_right():
    picks = [*OTHERS, LateLotsCost(weight=50)]
    config = fab.SolverConfig()
    config.stop.step_limit = 2_000
    config.run.full_assert = True
    result = fab.solve(problem_of((12, None), (4, None), (8, None)), config=config, constraints=picks)
    assert fab.constraint_costs(result, picks)["late_lots_cost"]["costs"] == [0]  # by due time, all are on time
```

```sh
uv run pytest -q tests/semiconductor_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=semiconductor_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure        # fab_test and fab_plugin_test
```

The other tests find the new constraint by themselves. `fab_test` walks at random and compares every total of the evaluator with the full recompute.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `fab.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/semiconductor_scheduling/reference_semiconductor_scheduling.py`, after your pull request.

**On a schedule of your own**, solve with every score checked against a rebuild. A move that leaves a total stale raises `RuntimeError` ("Score corruption: ..."):

```python
fab.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does: at weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

The example has nothing left to cut: its formula is one comparison, run only for the lots a move touched. Most of a step is the decode, which all constraints share. This use case differs from most others:

- **Every formula always runs.** The evaluator keeps the total of every constraint, picked or not and at any weight. A slow formula slows `fab.solve(problem)` from step 2 on.
- **Do not declare `idle_at_weight_zero()`.** Each component helps to keep the view that all of them read.

A constraint is cheap when what it prices one by one is small, and its formula reads nothing else:

| The constraint reads | Priced again when | Per call | Example to copy |
| --- | --- | --- | --- |
| an operation | its placement moved | O(1) | [`machine_preference_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/machine_preference_cost.hpp) |
| a lot's route | any step of the lot moved | the lot's steps | [`max_queue_time_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/max_queue_time_cost.hpp) |
| a machine's sequence | an assignment joined, left or moved on it; the rows come sorted once for all machine constraints | the machine's assignments | [`missing_setup_time_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/missing_setup_time_cost.hpp) |
| a resource's users | one of them moved | a sweep over its users | [`auxiliary_resource_capacity_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/auxiliary_resource_capacity_cost.hpp) |
| a group of machines | one of its machines changed; each machine's load is cached | the group's machines | [`machine_load_imbalance_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/machine_load_imbalance_cost.hpp) |
| the whole schedule | any operation moved | whatever your formula reads; here the last step of every lot | [`makespan_cost.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/score/constraint/makespan_cost.hpp) |

- **Another kind of item** is a new value of `Per`, with a dirty list in the evaluator, filled in `markRowDirty()` or `markMachineDirty()`, and the same loop in `recost()` and `rawCostsOf()`. Without it, use `Per::Schedule`, which can read everything.
- **Read the lookups of `prepare()`.** `ScoreCalculator::prepare()` builds tables of the facts once, before a solve: `setupByKey`, `transportByGroup`, `lastOptionOfMachine`, `pinOfRow`, `rowsUsingResource` and more, described in [`domain.hpp`](../../../optimaru/semiconductor_scheduling/cpp/fab/model/domain.hpp). Add your own table there.
- **Keep raw costs whole numbers, with `checked::` arithmetic.** Every raw cost is an `int64`. `checked::add`, `sub` and `mul` in `domain.hpp` throw `OverflowError` instead of wrapping.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 50.0;`. What states a score at the defaults changes with it:

- Expected scores in `fab_test.cpp`, `fab_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off.
- The independent scorer, `tests/semiconductor_scheduling/reference_semiconductor_scheduling.py`, which the tests compare the default score with.
- The table in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/semiconductor-scheduling`](../../../benchmarks/semiconductor-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Both lines must end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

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
| `cpp/fab/score/constraint/<subject>_cost.hpp` | new | |  | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/semiconductor_scheduling/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/semiconductor-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/semiconductor_scheduling/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/semiconductor-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
