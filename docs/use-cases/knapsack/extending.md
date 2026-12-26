# Knapsack: adding a constraint, step by step

Add a constraint to the knapsack in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its seven constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-three-functions) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests, the Python reference scorer |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `unusedCapacityCost`: the capacity the selected items leave unused. It makes the search prefer a full knapsack.

## How a selection is scored

- All seven constraints are **global**: each keeps one raw total for the whole selection. It is told about every item that becomes selected or stops being selected, and is asked for its total at every score.
- Every solve searches on an assembly of these components (`cpp/ks/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in `cpp/ks/score/calculation/score_calculator.cpp`: the seven defaults written out by hand. Tests check that both give the same score.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): unusedCapacityCost — the capacity the
// selection leaves unused. Raw cost = max(0, capacity - sum of selected
// weights), one total; 0 = the knapsack is full (a selection over the
// capacity costs 0 here: the overflow is knapsackCapacityCost's). Keeps the
// selected load, O(1) per flip.
struct UnusedCapacityCost final : detail::SelectionConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UnusedCapacityCost(double weight = kDefaultWeight)
        : detail::SelectionConstraint("unusedCapacityCost", weight, kDefaultLevel) {}

    // The aggregate from scratch: the load of the selected items.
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

    // One flip: the item's weight joins or leaves the load.
    void onSelectionChanged(const KnapsackProblem& problem, int item, bool selected) override {
        const std::int64_t weight = problem.items[item].weight;
        load_ += selected ? weight : -weight;
    }

    // The raw total, asked at every score.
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

**2. The assembly**, `cpp/ks/constraints.hpp`: include the header and add one line to `defaultConstraints()`, before `SelectedValueCost`:

```cpp
    assembly.emplace<UnusedCapacityCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/knapsack/_constraints/unused_capacity_cost.py`:

```python
from ..._constraint import Constraint


class UnusedCapacityCost(Constraint):
    """Capacity the selection leaves unused. Opt-in: soft, weight 0."""

    name = "unused_capacity_cost"
    label_en = "Unused capacity"
    label_ko = "남는 배낭 용량"
    description_en = (
        "The knapsack capacity the selected items leave unused. "
        "One unit of cost is one unit of weight below the capacity; 0 means the knapsack is full."
    )
    description_ko = (
        "선택한 물품의 무게 합이 배낭 용량에 못 미치는 양입니다. "
        "남는 무게 1단위가 비용 1이며, 0이면 배낭 용량을 남김없이 채운 것입니다."
    )
```

**4. Its default instance**, in `optimaru/knapsack/constraints.py`: the import `from ._constraints.unused_capacity_cost import UnusedCapacityCost`, `unused_capacity_cost = UnusedCapacityCost()` with the other instances, that instance in `_DEFAULTS` before `selected_value_cost`, and both names in `__all__`.

Build and use it (`problem` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=knapsack
uv sync                                    # rebuilds optimaru.knapsack._core
```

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

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/knapsack/cpp/ks_plugin_test.cpp`: a positive total and its score at a weight. Add two zero cases, at the capacity and over it.

```cpp
        // unusedCapacityCost: what the selection leaves of capacity 10, and 0
        // from the capacity upwards. It is opt-in, so it scores at a weight.
        KnapsackProblem p = basicInstance();
        select(p, {1});  // B: 4 on 10
        check(rawCosts(p, "unusedCapacityCost") == Costs{6.0},
              "unusedCapacityCost: [6] (B, 4 on 10)");
        DecomposedCalculator calculator;
        defaultConstraints().weight("unusedCapacityCost", 3).into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{0, 7.0 - 18.0}),
              "unusedCapacityCost at weight 3: 3 x 6 soft off the value 7");
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=knapsack && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the eighth:

| File | What to add |
| --- | --- |
| `tests/knapsack/cpp/ks_plugin_test.cpp` | the name in `kCatalogNames` and the loops over it; the total in `expectedTotals()`, computed from the facts; the counts of 7; the row in `verifyCatalog()`, where `rowIs()` must compare `row.default_enabled` with `weight > 0.0` |
| `tests/knapsack/test_constraint_specs.py` | the name, the instance, the `constraint_info()` row and the raw total by hand; a case that picks it, at a weight and on the hard level |
| `tests/knapsack/reference_knapsack.py`, the independent scorer in Python | `REFERENCE_NAMES`, `ENGINE_NAME`, `REFERENCE_DEFAULTS`, and the total in `constraint_costs()`, below |
| [README.md](README.md) | the row in the constraint table, equal to `knapsack.constraint_info()` |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.knapsack` | the same constraint for CP-SAT; its parity test fails for a constraint without one |

```python
        "unused_capacity": [max(0, problem["capacity"] - weight)],
```

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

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

**Let it sit out at weight 0.** The engine calls a global constraint at weight 0 too, unless it says it can be left out. It can when only its own `cost()` reads what it keeps and `reset()` rebuilds all of it:

```cpp
    // Nothing but cost() reads the load, and reset() rebuilds it.
    bool idle_at_weight_zero() const override { return true; }
```

**Read the per-item indexes.** `ScoreCalculator::prepare()` builds `itemResources`, `itemGroups`, `mandatoryCount`, `forbiddenCount`, `dependenciesAsItem` and `dependenciesAsRequired` once per solve ([`domain.hpp`](../../../optimaru/knapsack/cpp/ks/model/domain.hpp)). A flip then visits only what the item refers to. Add another index there, or build a table in `reset()`.

**Keep totals in whole numbers.** A refused move is undone by the inverse flips, and the total must come back exactly. Keep an `int64` and convert in `cost()`.

## 5. Put it on the default path

Do this when every solve should use the constraint. `ks_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/ks/score/calculation/`. Add a field to `RawCosts` in `score_calculator.hpp`, and to its `operator==`:

```cpp
    std::int64_t capacityUnused = 0;     // unusedCapacityCost
```

In `score_calculator.cpp`, include the header, read the weight off the component as `kUnusedWeight`, and add the weight to the first `static_assert` and the level to the second. Then the total in `rawCosts()`, stored in `raw.capacityUnused`, and the term in `score()`:

```cpp
    // soft 7. unusedCapacityCost: the other side of the same load.
    const std::int64_t capacityUnused = load < problem.capacity ? problem.capacity - load : 0;
```

```cpp
    score.soft = static_cast<double>(kValueWeight * raw.value - kUnusedWeight * raw.capacityUnused);
```

**3. The checks that compare both sides**

- `ks_plugin_test.cpp`: `expectedTotals()` reads `raw.capacityUnused`; the row in `verifyCatalog()` has weight 1.
- `ks_test.cpp`: the eighth entry in `catalogOrder()`, `kCatalogNames` and the loops of `verifyIncrementalWalk()`.
- Python: the weight in `REFERENCE_DEFAULTS` and in `test_constraint_info_reports_the_cpp_defaults`.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `ks_test`, `verifyPartialAssemblies()` of `ks_plugin_test`, `test_constraint_specs.py` and `test_solve.py`.
- The constraint table, lists and counts in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model in `external_solver.knapsack`, and then the published results of [`benchmarks/knapsack`](../../../benchmarks/knapsack) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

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

Against CP-SAT, after step 5 and with the constraint in the CP-SAT model: `uv run knapsack-compare --seconds 10 --workers 8` in `benchmarks/knapsack/cpsat` ([README](../../../benchmarks/knapsack/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ks/score/constraint/<subject>_cost.hpp` | new | | the totals it keeps, `idle_at_weight_zero()` | weight |
| `cpp/ks/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unused_capacity_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/knapsack/cpp/ks_plugin_test.cpp` | | case, totals, counts | | totals, row |
| `tests/knapsack/test_constraint_specs.py` | | lists, cases | | row, expected scores |
| `tests/knapsack/reference_knapsack.py` | | the constraint | | weight |
| `docs/use-cases/knapsack/README.md`, `python.md` | | table row | | defaults |
| `cpp/ks/score/calculation/score_calculator.hpp`, `.cpp` | | | | `RawCosts` field, the term |
| `tests/knapsack/cpp/ks_test.cpp` | | | | totals, expected scores |
| external-solver, `benchmarks/knapsack` | | the same constraint | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
