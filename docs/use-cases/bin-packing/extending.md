# Bin packing: adding a constraint, step by step

Add a constraint to bin packing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its four constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | hand cases, the full recompute's raw total, the reference scorer, the lists in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `loadBalanceCost`: how far the load of a bin in use is below the even share. The even share is the total weight divided by the fewest bins that could hold it.

## How a packing is scored

- The score is kept per **unit**: one bin. Its **members** are the items assigned to it.
- A change moves one item and a swap two, so only the bins they leave and join are scored again. The use case's own moves that are on by default (`EmptyBinMove`, `RepackMove`, `TradeMove`) change several items at once and take most of a step.
- Every solve searches on an assembly of the components in `cpp/bp/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/bin_packing/cpp/bp/score/calculation/score_calculator.cpp): the four defaults written out by hand. `bp_plugin_test` checks that both give the same score.

## 1. Change a constraint that exists

Run this from the repository root:

```python
import json
from pathlib import Path

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import ColorConflictCost, UsedBinsCost, get_constraints
from optimaru.bin_packing.models import BinPackingProblemModel

demo = json.loads(Path("tests/bin_packing/fixtures/web_demo.json").read_text())
problem = BinPackingProblemModel.model_validate(demo).to_core()  # 20 items, capacity 100
changed = {"color_conflict_cost", "used_bins_cost", "item_conflict_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    UsedBinsCost(weight=10),                                           # heavier (default 1)
    ColorConflictCost(level="soft"),                                   # hard by default
]                                                                      # item_conflict_cost: dropped
bp.solve(problem, time_limit_seconds=2, constraints=picks)             # solves in place
```

To try weights without solving again, score a finished packing with other picks:

```python
from optimaru.bin_packing.constraints import score

raw = bp.constraint_costs(problem, picks)  # raw cost of every constraint, per bin
print(score(raw, picks))                   # the score those picks give this packing
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Its base is one of two in [`score/constraint/common.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/common.hpp):

| The constraint is | Base | You write | `exponent` and `offset` shape |
| --- | --- | --- | --- |
| a cost per bin, read off the items in it | `BpUnitConstraint` | `cost(problem, bin, members)` | each bin's cost |
| one number for the whole packing (a count of bins) | `BpGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` | the total |

**1. The component**, `optimaru/bin_packing/cpp/bp/score/constraint/load_balance_cost.hpp`:

```cpp
#ifndef BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
#define BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Soft, off by default (weight 0): loadBalanceCost — the load a bin in use is
// short of the even share. The even share is the total item weight divided by
// the fewest bins that could hold it, ceil(total / binCapacity), rounded
// down. Raw cost per bin = max(0, share - load) for a bin holding at least one
// item, so 0 = every bin in use carries its share (an empty bin costs 0).
//
// No delta contract: the clamp makes the cost a function of the whole bin,
// not a sum of per-item terms (see binCapacityCost).
struct LoadBalanceCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LoadBalanceCost(double weight = kDefaultWeight)
        : BpUnitConstraint("loadBalanceCost", weight, kDefaultLevel) {}
    void on_reset(const BinPackingProblem& problem) override { detail::requirePrepared(problem); }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        std::int64_t total = 0;
        for (const Item& item : problem.items) total += item.weight;
        const std::int64_t fewestBins = (total + problem.binCapacity - 1) / problem.binCapacity;
        const std::int64_t share = total / fewestBins;
        std::int64_t load = 0;
        for (int item : members) load += problem.items[item].weight;
        return load < share ? static_cast<double>(share - load) : 0.0;
    }
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `load_balance_cost` from it.
- `on_reset()` calls `detail::requirePrepared(problem)`: `ScoreCalculator::prepare()` has checked the input.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: count weight, items or bins in `int64`.

**2. The assembly**, `cpp/bp/constraints.hpp`: include the header and add one line to `defaultConstraints()`, before `UsedBinsCost`:

```cpp
    assembly.emplace<LoadBalanceCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/bin_packing/_constraints/load_balance_cost.py`:

```python
from ..._constraint import Constraint


class LoadBalanceCost(Constraint):
    """Load a bin in use is short of the even share, per bin. Opt-in: soft, weight 0."""

    name = "load_balance_cost"
    label_en = "Load balance"
    label_ko = "상자 무게 균형"
    description_en = (
        "For each bin in use: how far its load is below the even share, the total item weight divided by "
        "the fewest bins that could hold it. 0 means every bin in use carries at least its share."
    )
    description_ko = (
        "사용한 상자마다 담긴 무게가 균등 몫에 못 미치는 양을 더합니다. 균등 몫은 전체 물건 무게를 "
        "그 무게를 담을 수 있는 최소 상자 수로 나눈 값입니다. 0이면 사용한 상자가 모두 균등 몫 이상을 담고 있습니다."
    )
```

**4. Its default instance**, in `optimaru/bin_packing/constraints.py`: the import `from ._constraints.load_balance_cost import LoadBalanceCost`, `load_balance_cost = LoadBalanceCost()` with the other instances, that instance in `_DEFAULTS` before `used_bins_cost` (the catalog lists the global last), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=bin_packing
uv sync                                    # rebuilds optimaru.bin_packing._core
```

```python
from optimaru.bin_packing.constraints import LoadBalanceCost

others = [spec for spec in get_constraints() if spec.name != "load_balance_cost"]
picks = [*others, LoadBalanceCost(weight=1)]
config = bp.SolverConfig()
config.stop.step_limit = 200_000
config.run.random_seed = 1
problem = BinPackingProblemModel.model_validate(demo).to_core()
bp.solve(problem, config=config, constraints=picks)
print(sum(bp.constraint_costs(problem, picks)["load_balance_cost"]["costs"]), problem.bin_loads())
```

This prints 4, with loads from 91 to 97. A default solve of the same length leaves 22, with loads from 84 to 100. Both use 8 bins (0.4.3).

## 3. Check it

**Cases worked out by hand**, in `verifyRawCostsByHand()` of `tests/bin_packing/cpp/bp_plugin_test.cpp`:

```cpp
    // loadBalanceCost: 20 of weight on capacity 10 fits 2 bins at best, so the
    // even share is 10.
    check(rawCosts(fourItems({0, 0, 1, 1}), "loadBalanceCost") == std::vector<double>{0, 5, 0, 0},
          "loadBalanceCost: {C3,D2} is 5 short of the share -> [0, 5, 0, 0]");
    check(rawCosts(fourItems({0, 1, 2, 2}), "loadBalanceCost") == std::vector<double>{2, 3, 5, 0},
          "loadBalanceCost: {A8} {B7} {C3,D2} -> [2, 3, 5, 0], the empty bin costs 0");
    check(rawCosts(fourItems({0, 1, 1, 0}), "loadBalanceCost") == std::vector<double>{0, 0, 0, 0},
          "loadBalanceCost: both bins carry 10 -> [0, 0, 0, 0]");
```

Add a case at a weight: the first packing scores -5hard/-2soft by default, and -5hard/-12soft with the constraint at weight 2.

```sh
cmake -B build -DOPTIMARU_USE_CASES=bin_packing && cmake --build build -j
ctest --test-dir build --output-on-failure        # bp_test and bp_plugin_test
uv run pytest -q tests/bin_packing tests/test_constraints_contract.py
```

**The raw total in the full recompute.** Here the tests compare every raw total with the full recompute, also one that no weight counts yet. In `cpp/bp/score/calculation/`, add a field `loadBalance` to `RawCosts` (`score_calculator.hpp`, and its `operator==`) before `usedBins`, and compute it in `ScoreCalculator::rawCosts()`:

```cpp
    // soft 5: loadBalanceCost -- what a bin in use is short of the even share.
    std::int64_t total = 0;
    for (const Item& item : problem.items) total += item.weight;
    const std::int64_t share =
            total == 0 ? 0 : total / ((total + problem.binCapacity - 1) / problem.binCapacity);
    std::int64_t belowShare = 0;
    for (int b = 0; b < n; ++b) {
        if (count[b] > 0 && load[b] < share) belowShare += share - load[b];
    }
```

Store `belowShare` in `raw.loadBalance`.

**The lists of constraints.** The tests list every constraint, so they fail until you add the fifth:

| File | What to add |
| --- | --- |
| `tests/bin_packing/cpp/bp_fixtures.hpp` | the field in `asList()` and the name in `kConstraintNames`, both before `usedBinsCost` |
| `tests/bin_packing/cpp/bp_plugin_test.cpp` | the counts of 4 (`constraint_totals()` and `verifyCatalog()`), and the new row `rows[3]`. `rowIs()` expects a constraint that is on by default, so check its fields directly (`!rows[3].default_enabled`) |
| `tests/bin_packing/test_constraint_specs.py` | `NAMES`, the instance lists, the `constraint_info()` row, the raw costs of `test_the_hand_instance` |
| `tests/bin_packing/reference_bin_packing.py`, the independent scorer in Python | `REFERENCE_NAMES`, `ENGINE_NAME`, and an entry with weight 0 in `constraint_costs()`, written independently |
| `tests/bin_packing/test_reference_parity.py` | the spec in `SPEC_OF` |
| [README.md](README.md) | the row in the constraint table, equal to `bp.constraint_info()` |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.bin_packing` | the same constraint for CP-SAT: its parity test compares every name of `list_constraints()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
bp.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

A move costs one call for the bin an item leaves and one for the bin it joins, per constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| read off the whole bin (a clamp, a threshold) | `BpUnitConstraint` with `cost()` | one pass over the items of the bin | [`bin_capacity_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/bin_capacity_cost.hpp), step 2 |
| a sum of terms per item or per pair of items in one bin | the same, with `supports_delta()` and `delta_cost()` | one pass over the bin's other items, for the moved item only | [`color_conflict_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/color_conflict_cost.hpp), [`item_conflict_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/item_conflict_cost.hpp) |
| one number across bins | `BpGlobalConstraint` with `supports_member_change()` and `on_member_changed()`: keep your own totals | what your update costs | [`used_bins_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/used_bins_cost.hpp) |

- `delta_cost()` must equal `cost(with the item) - cost(without it)` exactly. The `full_assert` solve of step 3 checks it.
- The example gains nothing from a delta: what one item adds depends on the whole load.
- **A constraint at weight 0 costs a move nothing**, if it is a unit constraint.
- **Do not allocate per call.** `ColorConflictCost` and `ItemConflictCost` size a `mutable` buffer in `on_reset()` and leave it zeroed after every call.
- **Compute once per solve** what reads only facts. For the example that is the share, in `on_reset()`:

```cpp
    // One number per solve: cost() below is then one pass over the bin's items.
    void on_reset(const BinPackingProblem& problem) override {
        detail::requirePrepared(problem);
        share_ = evenShare(problem);
    }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        std::int64_t load = 0;
        for (int item : members) load += problem.items[item].weight;
        return load < share_ ? static_cast<double>(share_ - load) : 0.0;
    }

    // The loop of step 2, moved here unchanged (0 for a problem without items).
    static std::int64_t evenShare(const BinPackingProblem& problem) {
        std::int64_t total = 0;
        for (const Item& item : problem.items) total += item.weight;
        if (total == 0) return 0;
        const std::int64_t fewestBins = (total + problem.binCapacity - 1) / problem.binCapacity;
        return total / fewestBins;
    }

private:
    std::int64_t share_ = 0;  // the even share of this solve's problem
```

With the constraint at weight 1 and the use case's own moves off, this took the search from 5.80 to 6.40 million steps per second. The full recompute of step 3 can now call `LoadBalanceCost::evenShare(problem)` too.

## 5. Put it on the default path

Do this when every solve should use the constraint. `bp_plugin_test` fails from the moment the weight is not 0 until the full recompute weighs the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/bp/score/calculation/score_calculator.cpp`. The raw total is there since step 3. Read the weight off the component as `kLoadBalanceWeight`, next to the other weights and in their `static_assert`, and weigh the total in `ScoreCalculator::score()`:

```cpp
    score.soft = static_cast<double>(
            -(kUsedBinsWeight * raw.usedBins + kLoadBalanceWeight * raw.loadBalance));
```

**3. The reference scorer**: the default weight becomes 1.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `bp_test.cpp`, `bp_plugin_test.cpp`, `test_bin_packing.py`, `test_constraint_specs.py` and `test_solve.py`, and the two checks of step 3 that say the constraint is off.
- `verifyConstraintsByHand()` of `bp_test.cpp`: a positive and a zero case for the new constraint.
- The tables, the score formulas and the counts in [README.md](README.md), [python.md](python.md), `_core.pyi`, the C++ comments and the Python docstrings.
- The published results of [`benchmarks/bin-packing`](../../../benchmarks/bin-packing), the recorded baseline of its `quality_bench.py`, and `CHANGELOG.md`. Until the CP-SAT model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, with the use case's own moves and without. Run it with `uv run python` in `benchmarks/bin-packing/cpsat`, whose package holds the generated instances:

```python
import time

import optimaru.bin_packing as bp
from bin_packing_cpsat.quality_bench import review_instance  # the generated instances
from optimaru.bin_packing.constraints import get_constraints
from optimaru.bin_packing.models import BinPackingProblemModel

data = review_instance(20261031)  # "sq1": 120 items, 4 colours, 10 conflict pairs
for macro_moves, steps in ((True, 2_000_000), (False, 10_000_000)):
    for label, picked in (("default path", None), ("assembly", get_constraints())):
        problem = BinPackingProblemModel.model_validate(data).to_core()
        config = bp.SolverConfig()
        config.stop.step_limit = steps
        config.stop.time_limit_seconds = 600
        config.run.random_seed = 1
        config.custom_moves.empty_bin = config.custom_moves.repack = macro_moves
        config.custom_moves.trade = config.acceptance.fill_tie_break = macro_moves
        start = time.perf_counter()
        bp.solve(problem, config=config, constraints=picked)
        seconds = time.perf_counter() - start
        print(f"{label:14s} macro moves {macro_moves!s:5s} {steps / seconds / 1e6:5.2f} M steps/s  {problem.score}")
```

The two lines of each search end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on sq1 (120 items; optimaru 0.20.0, one thread of an Apple M4 Max, median of three runs), in million steps per second:

| Solve | Default search, 2 million steps | Own moves off, 10 million steps |
| --- | --- | --- |
| default path, four constraints | 0.97 | 7.35 |
| assembly, four constraints | 0.99 | 7.33 |
| assembly, four + the example at weight 1 | 0.93 | 5.80 |
| assembly, four + the example with the share of step 4, at weight 1 | 0.94 | 6.40 |
| default path, five constraints (step 5) | 0.94 | 6.44 |

Read what a constraint costs per move in the right-hand column. The search without its own moves is only for measuring: it ends on 46 bins where the default search reaches 43.

**What it buys**: compare the bins at the same budget over several seeds, before and after.

```sh
cd benchmarks/bin-packing/cpsat
export OPTIMARU_USE_CASES=bin_packing      # keep it set: uv rebuilds when it changes
uv sync
uv run bin-packing-quality-bench --seconds 2 --seeds 1,2,3    # bins per seed
uv run python -m bin_packing_cpsat.benchmark --seconds 1 --workers 2 --cpsat-grace 20
```

The first bench solves on the default path only, so it measures a constraint after step 5. Its `--check` fails when a run uses more bins than the recorded baseline. The second compares with CP-SAT on generated instances, and `bin-packing-public-bench` on public ones ([README](../../../benchmarks/bin-packing/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/bp/score/constraint/<subject>_cost.hpp` | new | | `on_reset` | weight |
| `cpp/bp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/load_balance_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `cpp/bp/score/calculation/score_calculator.hpp`, `.cpp` | | `RawCosts`, the raw total | `evenShare()` | the weight |
| `tests/bin_packing/cpp/bp_plugin_test.cpp` | | cases, counts | | expected scores |
| `tests/bin_packing/cpp/bp_fixtures.hpp` | | `asList()`, `kConstraintNames` | | |
| `tests/bin_packing/test_constraint_specs.py` | | lists | | expected scores |
| `tests/bin_packing/reference_bin_packing.py`, `test_reference_parity.py` | | the constraint, weight 0 | | weight |
| `docs/use-cases/bin-packing/README.md`, `python.md` | | table row | | defaults |
| `tests/bin_packing/cpp/bp_test.cpp`, `test_bin_packing.py`, `test_solve.py` | | | | expected scores, cases |
| external-solver, `benchmarks/bin-packing` | | the same constraint | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
