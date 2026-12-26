# Container loading: adding a constraint, step by step

Add a constraint to container loading in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its seventeen constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | one C++ test case, the lists in the tests, the two reference scorers |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, the decode |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `gravityHeightCost`: how high the centre of gravity of a container's load sits.

## How a loading is scored

- The score is kept per **unit**: one container. Its **members** are the items of its list, in loading order. A move changes one or two lists, so only those are scored again.
- Most costs depend on where the items **stand**. The decoder ([`packing.hpp`](../../../optimaru/container_loading/cpp/cl/score/calculation/packing.hpp)) places a list and returns a `Packing`: the placed boxes with their positions. The constraints share one decode per container and list.
- Most candidate moves are only **previewed**: every constraint says what the changed lists would cost, and the engine applies the moves it accepts.
- Every solve searches on an assembly of the components in `cpp/cl/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/container_loading/cpp/cl/score/calculation/score_calculator.cpp). `cl_plugin_test` checks that both give the same score.

## 1. Change a constraint that exists

```python
import optimaru.container_loading as cl
from optimaru.container_loading.constraints import GroupSplitCost, StackingLoadCost, UsedLengthCost, get_constraints

problem = cl.generate_demo_data(item_count=120, container_count=8)
changed = {"group_split_cost", "stacking_load_cost", "used_length_cost", "load_balance_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    GroupSplitCost(weight=0.2),                    # lighter (default 1): a pallet saved beats an order kept whole
    StackingLoadCost(level="soft", weight=0.001),  # hard by default
    UsedLengthCost(weight=0.0005),                 # opt-in: 0 by default
]                                                  # the balance: dropped
cl.solve(problem, time_limit_seconds=10, constraints=picks)           # solves in place
```

To try weights without solving again, score a finished loading with other picks:

```python
from optimaru.container_loading.constraints import score

raw = cl.constraint_costs(problem, picks)   # raw cost of every constraint, per container
print(score(raw, picks))                    # the (hard, soft) those picks give this loading
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick its base in [`score/constraint/common.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/common.hpp):

| The constraint is | Base | You write |
| --- | --- | --- |
| a cost of where the items stand | `detail::PackedConstraint` | `cost(problem, unit, members)`, reading `packing(problem, unit, members)` |
| a cost of the list alone (weights, counts) | `ClUnitConstraint` | `cost(problem, unit, members)` |
| a cost across containers | `ClGlobalConstraint` | see [step 4](#4-make-it-cheaper-per-move) |

A `Packing` has `boxes` (the placed items in loading order, each with `item`, `x`, `y`, `z`, `length`, `width`, `height`), `unplaced()`, `loadedVolume`, `loadedWeight` and `usedLength`.

**1. The component**, `optimaru/container_loading/cpp/cl/score/constraint/gravity_height_cost.hpp`:

```cpp
#ifndef CL_SCORE_CONSTRAINT_GRAVITY_HEIGHT_COST_HPP
#define CL_SCORE_CONSTRAINT_GRAVITY_HEIGHT_COST_HPP

#include <cmath>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Soft, weight 0 (opt-in, default_enabled = false): gravityHeightCost -- how
// high a container's load sits. Raw cost per container = the height of its
// placed items' centre of gravity, in thousandths of the container's height
// (0 = on the floor, 500 = half way up); 0 for a container whose placed items
// weigh nothing. Give it a weight to put the heavy items at the bottom.
struct GravityHeightCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit GravityHeightCost(double weight = kDefaultWeight)
        : PackedConstraint("gravityHeightCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        double weight = 0.0;
        double moment = 0.0;
        for (const Box& box : packing(problem, unit, members).boxes) {
            const double w =
                    static_cast<double>(problem.items[static_cast<std::size_t>(box.item)].weight);
            weight += w;
            moment += w * (static_cast<double>(box.z) + 0.5 * static_cast<double>(box.height));
        }
        if (weight == 0.0) return 0.0;
        const double height =
                static_cast<double>(problem.containers[static_cast<std::size_t>(unit)].height);
        return std::floor(1000.0 * moment / (weight * height) + 0.5);
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_GRAVITY_HEIGHT_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `gravity_height_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- **Never read the derived fields** of an `Item` or a `Container` (`item.x`, `container.placedItems`, ...). They describe the last scored lists, and a preview asks about other ones.
- A hard constraint returns whole numbers: a hard cost is rounded per container.

**2. The assembly**, `cpp/cl/constraints.hpp`: include the header and add one line to `defaultConstraints()`, after `ShippingCost` (the unit constraints come before the three globals):

```cpp
    assembly.emplace<GravityHeightCost>();
```

Python sees only constraints listed here. At weight 0 it changes no solve.

**3. The Python spec**, `optimaru/container_loading/_constraints/gravity_height_cost.py`:

```python
from ..._constraint import Constraint


class GravityHeightCost(Constraint):
    """How high each load's centre of gravity sits. Default: soft, weight 0 (opt-in)."""

    name = "gravity_height_cost"
    label_en = "Height of the centre of gravity"
    label_ko = "무게중심 높이"
    description_en = (
        "For each container, the height of its load's centre of gravity in thousandths of the "
        "container's height (0 = on the floor, 500 = half way up). 0 for a container whose "
        "placed items weigh nothing. Off until it is given a weight."
    )
    description_ko = (
        "컨테이너마다 적재물 무게중심의 높이를 컨테이너 높이의 천분율로 더합니다(0 = 바닥, "
        "500 = 절반 높이). 놓인 물품의 무게가 0이면 0입니다. 가중치를 주기 전에는 꺼져 있습니다."
    )
```

**4. Its default instance**, in `optimaru/container_loading/constraints.py`: the import `from ._constraints.gravity_height_cost import GravityHeightCost`, `gravity_height_cost = GravityHeightCost()` with the other instances, that instance in `_DEFAULTS` after `shipping_cost` (the order of the catalog), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=container_loading
uv sync --reinstall-package optimaru       # rebuilds optimaru.container_loading._core
```

```python
from optimaru.container_loading.constraints import GravityHeightCost

others = [spec for spec in get_constraints() if spec.name != "gravity_height_cost"]
picks = [*others, GravityHeightCost(weight=0.01)]
problem = cl.generate_demo_data(item_count=120, container_count=8)
config = cl.SolverConfig()
config.stop.step_limit = 200_000
config.run.random_seed = 1
cl.solve(problem, config=config, constraints=picks)
raw = cl.constraint_costs(problem, picks)
print(problem.score, problem.containers_used(), raw["gravity_height_cost"]["costs"])
```

This prints `0hard/-32.48soft` with 5 pallets, and the centres of gravity at 370 thousandths of the height on average. At weight 0 the solve ends on 6 pallets and 439 (0.8.0). The loads sit lower and the stores are split more often: a weight is a price.

## 3. Check it

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/container_loading/cpp/cl_plugin_test.cpp`:

```cpp
    {
        // gravityHeightCost: a column of two boxes of 4 x 4 x 4 in a space 16
        // high. The heavy one (30) below the light one (10): the centre of
        // gravity is at (30 * 2 + 10 * 6) / 40 = 3, 188 thousandths of 16. The
        // other way round: (10 * 2 + 30 * 6) / 40 = 5, 313 thousandths.
        ContainerLoadingProblem p;
        addContainer(p, 4, 4, 16);
        addContainer(p, 4, 4, 16);
        const int heavy = addItem(p, 4, 4, 4, 30);
        const int light = addItem(p, 4, 4, 4, 10);
        p.containers[0].items = {heavy, light};
        check(rawCosts(p, "gravityHeightCost") == std::vector<double>({188.0, 0.0}),
              "gravityHeightCost: the heavy box below; 0 for an empty container");
        p.containers[0].items = {light, heavy};
        check(rawCosts(p, "gravityHeightCost") == std::vector<double>({313.0, 0.0}),
              "gravityHeightCost: higher with the heavy box on top");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=container_loading && cmake --build build -j
ctest --test-dir build --output-on-failure     # cl_test, cl_plugin_test
uv run pytest -q tests/container_loading tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the eighteenth:

| File | What to add |
| --- | --- |
| `tests/container_loading/cpp/cl_plugin_test.cpp` | the counts of 17 in `verifyCatalog()` and `verifyConstraintTotals()`, the row `rowIs<GravityHeightCost>(rows[14], "gravityHeightCost", soft, 0.0, false)`, and the three globals one row down |
| `tests/container_loading/test_constraint_specs.py` | `NAMES`, `CLASSES`, the rows of `test_constraint_info_reports_the_cpp_defaults`, the raw costs of `test_constraint_costs_are_the_raw_costs_by_hand` |
| `tests/container_loading/reference_container_loading.py`, `raw_costs()` | the cost, computed from the positions and not from the `Packing` |
| `benchmarks/container-loading/cpsat/container_loading_cpsat/evaluator`, `raw_costs()` | the same |
| [README.md](README.md) | the row in the constraint table, equal to `cl.constraint_info()` |
| this page | "seventeen" in the first paragraph; `tests/test_layout.py` reads it |
| `constraints.py`, `__init__.py`, `_core.pyi`, `common.hpp`, `constraints.hpp`, `examples/container-loading.ipynb` | the counts and lists in the texts; the notebook's output |

**Incremental against full.** Solve with every score checked against a full recompute, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
cl.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does: at weight 0 it is not asked on a move. To keep the check, add it with a weight to `weightedAssembly()` in `cl_plugin_test.cpp`.

## 4. Make it cheaper per move

The expensive part is the decode, and it is shared:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a function of the list alone (weights, counts) | `ClUnitConstraint` with `cost()` over `members` | one pass over each changed list, no decode | `excess()` in [`container_weight_cost.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/container_weight_cost.hpp) |
| a function of where the items stand | `detail::PackedConstraint`, `packing()` in `cost()` | the shared decode, plus your pass over the boxes | [`used_length_cost.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/used_length_cost.hpp), the example |
| the same, and not linear in the boxes (pairs, loads passed down) | a function next to `decode()` that keeps its result with the `Packing` | the shared decode, plus your function once per decode | [`stacking_load_cost.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/stacking_load_cost.hpp) with `stackingExcess()` in `packing.cpp` |
| anything across containers | `ClGlobalConstraint` with `supports_preview()` and `preview_cost()` | what your preview costs | [`group_split_cost.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/group_split_cost.hpp) |

**Keep it with the decode** when the cost is more than one pass over the boxes. It takes a field `mutable int gravityPerMille = -1;` in `Packing`, `out.gravityPerMille = -1;` at the end of `decode()`, and a function declared in `packing.hpp`:

```cpp
int gravityPerMille(const ContainerLoadingProblem& problem, int container, const Packing& packing) {
    if (packing.gravityPerMille >= 0) return packing.gravityPerMille;
    double weight = 0.0;
    double moment = 0.0;
    for (const Box& box : packing.boxes) {
        const double w = static_cast<double>(problem.items[static_cast<std::size_t>(box.item)].weight);
        weight += w;
        moment += w * (static_cast<double>(box.z) + 0.5 * static_cast<double>(box.height));
    }
    int result = 0;
    if (weight > 0.0) {
        const double height =
                static_cast<double>(problem.containers[static_cast<std::size_t>(container)].height);
        result = static_cast<int>(std::floor(1000.0 * moment / (weight * height) + 0.5));
    }
    packing.gravityPerMille = result;
    return result;
}
```

`cost()` becomes `return static_cast<double>(gravityPerMille(problem, unit, packing(problem, unit, members)));`. For the example it makes no measurable difference: one pass over the twenty boxes of a pallet is small next to their decode.

- **A fact that a kept cost reads and the decode does not** also goes into `factsOf()` in `packing_cache.cpp`. It decides whether kept decodes are still valid.
- **A global constraint must preview.** Without `supports_preview()` it switches the previews off for the whole assembly, and every candidate is applied, scored and undone.
- **A constraint at weight 0 costs a move nothing.**
- **Return whole numbers** as `static_cast<double>`, so that sums stay exact.

## 5. Turn it on by default

Do this when every solve should use the constraint. The default assembly already holds it. `cl_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 0.01;`.

Better still, make it a whole number by counting the raw cost in a coarser unit, as every default weight in the engine's use cases is. A fraction makes the search's running sum differ from the full recompute in the last bits, and `test_on_new_best_reports_step_and_score` and `test_solve_stops_at_the_first_feasible_solution_and_reports_it` compare the two exactly.

**2. The full recompute**, `cpp/cl/score/calculation/score_calculator.hpp` and `.cpp`: a member `gravityHeightCost` in `ConstraintTotals`, its term in `toScore()`,

```cpp
                        GravityHeightCost::kDefaultWeight * static_cast<double>(gravityHeightCost);
```

and one line in the loop of `ScoreCalculator::calculateTotals()`, with the kept function of step 4:

```cpp
        totals.gravityHeightCost += gravityPerMille(problem, unit, packing);
```

**3. What states a score at the defaults**, and changes with it

- Expected scores in `cl_plugin_test.cpp` (`verifyOverrides()`, `verifyCatalog()`), `cl_test.cpp` (`verifyScoreCalculator()`, `verifyMoves()`) and the Python tests of `tests/container_loading`.
- The tables and the score text in [README.md](README.md), [python.md](python.md), `constraints.py`, `__init__.py`, `_core.pyi`, `domain.hpp`, `common.hpp`, `constraints.hpp` and `CHANGELOG.md`, and the notebook.
- The CP-SAT model of the benchmark, `benchmarks/container-loading/cpsat/container_loading_cpsat/model.py`, has the default objective written out. Add the cost or let the model refuse it; until then the benchmark compares two objectives. `test_the_model_covers_weight_limits_costs_and_groups` works a default score out by hand.

## 6. Measure

**Steps per second**: the same number of steps and one seed, on the larger demo:

```python
import time

import optimaru.container_loading as cl
from optimaru.container_loading.constraints import get_constraints

steps = 200_000
for label, picked in (("default", None), ("the defaults, listed", get_constraints())):
    problem = cl.generate_demo_data(item_count=120, container_count=8)  # solve() works in place
    config = cl.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    cl.solve(problem, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:22s} {steps / seconds / 1e3:6.1f} k steps/s  {problem.score}")
```

Both lines end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on 120 boxes and 8 pallets (one thread of an Apple M4 Max, median of seven solves, on 0.8.0 when the use case had eight constraints), in thousand steps per second:

| Solve | Rate |
| --- | ---: |
| default, eight constraints | 39.4 |
| the eight, listed | 41.8 |
| the eight + the example at weight 0 | 40.1 |
| the eight + the example at weight 0.01 | 40.9 |
| the same, kept with the decode (step 4) | 42.1 |
| default, nine constraints (step 5) | 41.7 |

The first two are one search, so differences of two thousand are noise: the example costs nothing you can measure.

**What it buys**: compare the score, the containers and the raw totals at the same budget over several seeds, before and after.

```python
for seed in range(1, 6):
    problem = cl.generate_demo_data(item_count=120, container_count=8)
    cl.solve(problem, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = cl.constraint_costs(problem, picks)
    print(seed, problem.score, problem.containers_used(), raw["gravity_height_cost"]["costs"])
```

In `benchmarks/container-loading/cpsat`, `uv run container-loading-known-optimum --seconds 10` runs the engine where the fewest containers is known, and `uv run container-loading-compare --seconds 10 --workers 8` compares it with CP-SAT ([README](../../../benchmarks/container-loading/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/cl/score/constraint/<subject>_cost.hpp` | new | | `cost()` calls the kept function | weight |
| `cpp/cl/constraints.hpp` | include, `emplace` | | | |
| `_constraints/gravity_height_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | the default in the text |
| `cpp/cl/score/calculation/packing.hpp`, `packing.cpp` | | | the field, its reset, the function | |
| `tests/container_loading/cpp/cl_plugin_test.cpp` | | case, catalog row, counts | | catalog row, expected scores |
| `tests/container_loading/test_constraint_specs.py` | | lists | | catalog list, expected scores |
| `tests/container_loading/reference_container_loading.py`, `benchmarks/container-loading/cpsat/container_loading_cpsat/evaluator` | | the cost, from the positions | | |
| `docs/use-cases/container-loading/README.md`, `python.md`, `_core.pyi`, the notebook | | table row, counts | | defaults, score text |
| `cpp/cl/score/calculation/score_calculator.hpp`, `score_calculator.cpp` | | | | `ConstraintTotals` member, the term |
| `benchmarks/container-loading` | | | | the model's objective, results |

Moves, the construction and the placement rule are a different subject: [Extending](README.md#extending) in the guide.
