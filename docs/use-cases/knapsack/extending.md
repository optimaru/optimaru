# Knapsack: adding a constraint, step by step

Add a constraint to the knapsack in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-three-functions) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `unusedCapacityCost`: the capacity the selected items leave unused. It makes the search prefer a full knapsack.

## How a selection is scored

- All constraints are **global**: each keeps one raw total for the whole selection. It is told about every item that becomes selected or stops being selected, and is asked for its total at every score.
- Every solve searches on an assembly of these components (`cpp/ks/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in `cpp/ks/score/calculation/score_calculator.cpp`, scores a finished selection with the same components, built from nothing. The tests compare the incremental score with it.

## 1. Change a constraint that exists

```python
import random

from optimaru import knapsack
from optimaru.knapsack.constraints import KnapsackCapacityCost, SelectedValueCost, get_constraints
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

rng = random.Random(4)  # n500 of the benchmark
items = [ItemModel(id=f"I{i}", weight=rng.randint(5, 60), value=rng.randint(10, 100)) for i in range(500)]
problem = KnapsackProblemModel(capacity=sum(item.weight for item in items) // 3, items=items)

changed = {"knapsack_capacity_cost", "selected_value_cost", "item_dependency_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    SelectedValueCost(weight=2),                                       # heavier (default 1)
    KnapsackCapacityCost(level="soft", weight=50),                     # hard by default
]                                                                      # item_dependency_cost: dropped
result = knapsack.solve(problem, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished selection with other picks:

```python
from optimaru.knapsack.constraints import score

raw = knapsack.constraint_costs(result, picks)  # raw total of every constraint
print(score(raw, picks))                        # the score those picks give this selection
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from three functions

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

It derives from `detail::SelectionConstraint` in [`score/constraint/common.hpp`](../../../optimaru/knapsack/cpp/ks/score/constraint/common.hpp) and has three functions:

| Function | When it runs | What it does |
| --- | --- | --- |
| `reset()` | when the objective is rebuilt | builds the total from the selection |
| `onSelectionChanged()` | each time an item becomes selected or stops being selected | updates the total |
| `cost()` | at every score | returns the total |

**1. The component**, `optimaru/knapsack/cpp/ks/score/constraint/unused_capacity_cost.hpp`:

```cpp
#ifndef KS_SCORE_CONSTRAINT_UNUSED_CAPACITY_COST_HPP
#define KS_SCORE_CONSTRAINT_UNUSED_CAPACITY_COST_HPP

#include <cstdint>
#include <vector>

#include "ks/score/constraint/common.hpp"

namespace ks {

// Off by default (weight 0). Capacity left unused. One total: max(0, capacity - selected weight).
// O(1) per flip.
struct UnusedCapacityCost final : detail::SelectionConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UnusedCapacityCost(double weight = kDefaultWeight)
        : detail::SelectionConstraint("unusedCapacityCost", weight, kDefaultLevel) {}

    void reset(const KnapsackProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        capacity_ = problem.capacity;
        load_ = 0;
        const std::vector<char> selected = detail::selectedFlags(problem, members_per_unit);
        for (std::size_t i = 0; i < selected.size(); ++i) {
            if (selected[i]) load_ += problem.items[i].weight;
        }
    }

    void onSelectionChanged(const KnapsackProblem& problem, int item, bool selected) override {
        const std::int64_t weight = problem.items[item].weight;
        load_ += selected ? weight : -weight;
    }

    double cost() const override {
        const std::int64_t unused = capacity_ - load_;
        return unused > 0 ? static_cast<double>(unused) : 0.0;
    }

private:
    std::int64_t capacity_ = 0;
    std::int64_t load_ = 0;
};

}  // namespace ks

#endif  // KS_SCORE_CONSTRAINT_UNUSED_CAPACITY_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `unused_capacity_cost` from it.
- `reset()` starts with `detail::requirePrepared(problem)`, which makes sure the indexes of `ScoreCalculator::prepare()` exist.
- An undecided item (value -1, for a moment inside ruin and recreate) counts as not selected.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers.
- A reward (a quantity to maximize, such as `selectedValueCost`) returns 0 or less and sets `reward = true; level_flippable = false;` in its constructor.

**2. The Python spec**, `optimaru/knapsack/_constraints/unused_capacity_cost.py`:

```python
from ..._constraint import Constraint


class UnusedCapacityCost(Constraint):
    """Capacity the selection leaves unused. Default: soft, weight 0 (off)."""

    name = "unused_capacity_cost"
    label_en = "Unused capacity"
    label_ko = "남는 배낭 용량"
    description_en = (
        "The knapsack capacity the selected items leave unused. "
        "One unit of cost is one unit of weight below the capacity; 0 means the knapsack is full."
    )
    description_ko = (
        "선택한 물품을 담고 남은 배낭 용량입니다. 남은 용량 1단위가 비용 1이며, 0이면 배낭이 가득 찬 상태입니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`problem` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=knapsack
uv sync                                    # rebuilds optimaru.knapsack._core
```

The build also rewrites `optimaru/knapsack/_catalog.py`, which imports the class and makes its instance `unused_capacity_cost`. Commit that file with yours.

```python
from optimaru.knapsack.constraints import UnusedCapacityCost

others = [spec for spec in get_constraints() if spec.name != "unused_capacity_cost"]
picks = [*others, UnusedCapacityCost(weight=10)]
config = knapsack.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = knapsack.solve(problem, config=config, constraints=picks)
print(knapsack.constraint_costs(result, picks)["unused_capacity_cost"]["costs"], result.total_value)
```

On n500 this prints `[0.0] 17445`: the knapsack is full. A default solve of the same length leaves 2 of 5,229 unused at a value of 17,466, so the last two units cost 21 of value (0.4.3).

## 3. Check it

**A test file of its own**, `tests/knapsack/test_unused_capacity_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""unused_capacity_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

from optimaru import knapsack
from optimaru.knapsack.constraints import UnusedCapacityCost, get_constraints, score
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

from .._settings import step_limited

OTHERS = [spec for spec in get_constraints() if spec.name != "unused_capacity_cost"]


def selected(*ids):
    """A weighs 6, B 4 and C 5, on a capacity of 10."""
    sizes = {"A": (6, 9), "B": (4, 7), "C": (5, 8)}
    items = [ItemModel(id=i, weight=w, value=v, selected=i in ids) for i, (w, v) in sizes.items()]
    return KnapsackProblemModel(capacity=10, items=items)


@pytest.mark.parametrize(("ids", "cost"), [("B", 6), ("AB", 0), ("ABC", 0)])  # below, at and over the capacity
def test_the_cost_by_hand(ids, cost):
    picks = [*OTHERS, UnusedCapacityCost(weight=3)]
    costs = knapsack.constraint_costs(selected(*ids), picks)
    assert costs["unused_capacity_cost"]["costs"] == [cost]
    assert score(costs, [UnusedCapacityCost(weight=3)]) == (0, -3 * cost)


def test_a_solve_keeps_the_score_right():
    picks = [*OTHERS, UnusedCapacityCost(weight=1)]
    solved = knapsack.solve(selected(), config=step_limited(knapsack, 5_000), constraints=picks, full_assert=True)
    assert (solved.score_hard, solved.score_soft) == (0, 16)  # A and B fill the knapsack
```

```sh
uv run pytest -q tests/knapsack tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=knapsack && cmake --build build -j
ctest --test-dir build --output-on-failure        # ks_test and ks_plugin_test
```

The other tests find the new constraint by themselves. `ks_plugin_test` walks at random with every constraint at a weight and compares each total with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `knapsack.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/knapsack/reference_knapsack.py`, after your pull request.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
knapsack.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a stale total scores the same and nothing fails.

## 4. Make it cheaper per move

`onSelectionChanged()` runs on every flip and `cost()` at every score: 6.9 and 5.8 million times in 1 million steps on a 200-item instance. `reset()` ran twice. So make the first two cheap:

| The constraint is | Keep | Per flip | Example to copy |
| --- | --- | --- | --- |
| a sum of one number per selected item | one `int64` total | one addition | [`mandatory_items_cost.hpp`](../../../optimaru/knapsack/cpp/ks/score/constraint/mandatory_items_cost.hpp) |
| a threshold on such a sum | the sum; apply the threshold in `cost()` | one addition | step 2 |
| a sum over resources or groups of one threshold each | the amount per resource or group, and the summed total | the item's resources or groups | [`resource_capacity_cost.hpp`](../../../optimaru/knapsack/cpp/ks/score/constraint/resource_capacity_cost.hpp) |
| a count over pairs of items | a copy of the selection, and the count | the item's pairs | [`item_dependency_cost.hpp`](../../../optimaru/knapsack/cpp/ks/score/constraint/item_dependency_cost.hpp) |

The example is the second row and has nothing left to cut. With a `cost()` that adds up all 500 items instead, the search ran at 0.44 instead of 1.0 million steps per second.

**Let it sit out at weight 0.** The engine calls a global constraint at weight 0 too, unless it says it can be left out ([when it can](../../adding-a-cost.md#2-the-component)):

```cpp
    bool idle_at_weight_zero() const override { return true; }
```

**Read the per-item indexes.** `ScoreCalculator::prepare()` builds `itemResources`, `itemGroups`, `mandatoryCount`, `forbiddenCount`, `dependenciesAsItem` and `dependenciesAsRequired` once per solve ([`domain.hpp`](../../../optimaru/knapsack/cpp/ks/model/domain.hpp)). A flip then visits only what the item refers to. Add another index there, or build a table in `reset()`.

**Keep totals in whole numbers.** A refused move is undone by the inverse flips, and the total must come back exactly. Keep an `int64` and convert in `cost()`.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `ks_test`, `verifyPartialAssemblies()` of `ks_plugin_test`, `test_constraint_specs.py` and `test_solve.py`.
- The independent scorer, `tests/knapsack/reference_knapsack.py`, which the tests compare the default score with.
- The constraint table and lists in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings.
- The published results of [`benchmarks/knapsack`](../../../benchmarks/knapsack) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

steps = 5_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    core = problem.to_core()
    config = knapsack.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    knapsack.solve(core, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:14s} {steps / seconds / 1e6:5.2f} M steps/s  {core.score}")
```

Measured on n500 (500 items; optimaru 0.20.0, one thread of an Apple M4 Max, median of three runs). Differences below 5% are noise.

| Assembly | Million steps per second |
| --- | --- |
| seven constraints | 1.03 to 1.07 |
| + the example at weight 0 | 1.00 |
| + the example at weight 0, with `idle_at_weight_zero()` | 1.03 |
| + the example at weight 10 | 0.99 |
| + the example with a `cost()` over all items | 0.44 |
| eight constraints by default (step 5) | 0.96 to 0.98 |

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    config = knapsack.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = seed
    for picked in (others, picks):
        result = knapsack.solve(problem, config=config, constraints=picked)
        print(seed, result.total_value, problem.capacity - result.total_weight)
```

Each line is the value and the unused capacity, first without the constraint, then with it. On n500 the solves without it leave 2 to 5 unused; with it 0 or 1, at 6 to 34 less value (0.4.3).

Against CP-SAT, after step 5: `uv run knapsack-compare --seconds 10 --workers 8` in `benchmarks/knapsack/cpsat` ([README](../../../benchmarks/knapsack/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ks/score/constraint/<subject>_cost.hpp` | new | | the totals it keeps, `idle_at_weight_zero()` | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/knapsack/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/knapsack/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/knapsack/`, the reference scorer | | | | expected scores |
| `benchmarks/knapsack` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
