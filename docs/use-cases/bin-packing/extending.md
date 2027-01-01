# Bin packing: adding a constraint, step by step

Add a constraint to bin packing in six steps, from a change in Python to one that every solve uses by default.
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

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. The draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) has the files of steps 2 to 4.

The example is `loadBalanceCost`: how far the load of a bin in use is below the even share. The even share is the total weight divided by the fewest bins that could hold it.

## How a packing is scored

- The score is kept per **unit**: one bin. Its **members** are the items assigned to it.
- A change moves one item and a swap two, so only the bins they leave and join are scored again. The use case's own moves, in `cpp/bp/move/custom/`, change several items at once and take most of a step.
- Every solve searches on an assembly of the components in `cpp/bp/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/bin_packing/cpp/bp/score/calculation/score_calculator.cpp), scores a finished packing with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Off by default (weight 0). Load below the even share. Per bin in use: max(0, share - load), where
// the share is the total weight divided by the fewest bins that could hold it, rounded down.
// Without a delta: the clamp makes an item's share depend on the whole bin.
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

**2. The Python spec**, `optimaru/bin_packing/_constraints/load_balance_cost.py`:

```python
from ..._constraint import Constraint


class LoadBalanceCost(Constraint):
    """Load below the even share, per bin in use. Default: soft, weight 0 (off)."""

    name = "load_balance_cost"
    label_en = "Load balance"
    label_ko = "상자 무게 균형"
    description_en = (
        "For each bin in use: how far its load is below the even share, the total item weight divided by "
        "the fewest bins that could hold it. 0 means every bin in use carries at least its share."
    )
    description_ko = (
        "사용한 상자마다 평균 무게에 모자라는 양을 더합니다. 평균 무게는 전체 물품 무게를 "
        "그 무게를 담을 수 있는 최소 상자 수로 나눈 값입니다. 0이면 사용한 상자마다 평균 이상을 담고 있습니다."
    )
```

The file name is the class name in snake_case, for the header too: `lifo_cost.hpp` holds `LifoCost`. At weight 0 the constraint changes no default score.

Build and use it:

```sh
export OPTIMARU_USE_CASES=bin_packing
uv sync                                    # rebuilds optimaru.bin_packing._core
```

The build also rewrites `optimaru/bin_packing/_catalog.py`, which imports the class and makes its instance `load_balance_cost`. Commit that file with yours.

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

**A test file of its own**, `tests/bin_packing/test_load_balance_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""load_balance_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import LoadBalanceCost, get_constraints


def packed(bins):
    """Weights 8, 7, 3 and 2 fit 2 bins of 10, so the even share is 10."""
    items = [bp.Item("A", 8), bp.Item("B", 7), bp.Item("C", 3), bp.Item("D", 2)]
    problem = bp.BinPackingProblem(10, items)
    problem.set_assignment(bins)
    return problem


@pytest.mark.parametrize(
    ("bins", "costs"),
    [
        ([0, 0, 1, 1], [0, 5, 0, 0]),  # the second bin carries 5
        ([0, 1, 2, 2], [2, 3, 5, 0]),  # an empty bin costs nothing
        ([0, 1, 1, 0], [0, 0, 0, 0]),  # both carry 10
    ],
)
def test_the_cost_by_hand(bins, costs):
    assert bp.constraint_costs(packed(bins))["load_balance_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    others = [spec for spec in get_constraints() if spec.name != "load_balance_cost"]
    assert bp.calculate_score(packed([0, 0, 1, 1])) == bp.Score(-5, -2)
    assert bp.calculate_score(packed([0, 0, 1, 1]), [*others, LoadBalanceCost(weight=2)]) == bp.Score(-5, -12)


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "load_balance_cost"]
    config = bp.SolverConfig()
    config.stop.step_limit = 5_000
    picks = [*others, LoadBalanceCost(weight=1)]
    solved = bp.solve(packed([-1, -1, -1, -1]), config=config, constraints=picks, full_assert=True)
    assert solved.score == bp.Score(0, -2)
```

```sh
uv run pytest -q tests/bin_packing tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=bin_packing && cmake --build build -j
ctest --test-dir build --output-on-failure        # bp_test and bp_plugin_test
```

The other tests find the new constraint by themselves. `bp_plugin_test` walks at random with every constraint at a weight and compares each bin's cost with a fresh calculation, and `test_constraint_specs.py` scores random picks in C++ and in Python.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `bp.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/bin_packing/reference_bin_packing.py`, after your pull request.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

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

- `delta_cost()` is exactly `cost(with the item) - cost(without it)`. The `full_assert` solve of step 3 checks it. The example gains nothing from a delta: what one item adds depends on the whole load.
- **A constraint at weight 0 costs a move nothing**, if it is a unit constraint.
- **Do not allocate per call.** `ColorConflictCost` and `ItemConflictCost` size a `mutable` buffer in `on_reset()` and leave it zeroed after every call.
- **Compute once per solve** what reads only facts. For the example that is the share: `cost()` is then one pass over the bin's items, and the loop of step 2 moves to `evenShare()`.

```cpp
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

    // 0 for a problem without items.
    static std::int64_t evenShare(const BinPackingProblem& problem) {
        std::int64_t total = 0;
        for (const Item& item : problem.items) total += item.weight;
        if (total == 0) return 0;
        const std::int64_t fewestBins = (total + problem.binCapacity - 1) / problem.binCapacity;
        return total / fewestBins;
    }

private:
    std::int64_t share_ = 0;
```

With the constraint at weight 1 and the use case's own moves off, this took the search from 5.80 to 6.40 million steps per second. [Adding a cost](../../adding-a-cost.md#2-the-component) says what each function promises.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `bp_test.cpp`, `bp_plugin_test.cpp`, `test_bin_packing.py`, `test_constraint_specs.py` and `test_solve.py`, and the check of step 3 that says the constraint is off.
- `verifyConstraintsByHand()` of `bp_test.cpp`: a positive and a zero case for the new constraint.
- The independent scorer, `tests/bin_packing/reference_bin_packing.py`, which the tests compare the default score with.
- The tables and the score formulas in [README.md](README.md), [python.md](python.md), `_core.pyi`, the C++ comments and the Python docstrings.
- The published results of [`benchmarks/bin-packing`](../../../benchmarks/bin-packing), the recorded baseline of its `quality_bench.py`, and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, with the use case's own moves and without. Run it with `uv run python` in `benchmarks/bin-packing/cpsat`, whose package holds the generated instances:

```python
import time

import optimaru.bin_packing as bp
from bin_packing_cpsat.quality_bench import coloured_instance  # the generated instances
from optimaru.bin_packing.constraints import get_constraints
from optimaru.bin_packing.models import BinPackingProblemModel

data = coloured_instance(20261031)  # "sq1": 120 items, 4 colours, 10 conflict pairs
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
| `cpp/bp/score/constraint/<subject>_cost.hpp` | new | | `on_reset`, `evenShare()` | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/bin_packing/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/bin-packing/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/bin_packing/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/bin-packing` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
