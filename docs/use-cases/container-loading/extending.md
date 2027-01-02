# Container loading: adding a constraint, step by step

Add a constraint to container loading in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, the decode |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `gravityHeightCost`: how high the centre of gravity of a container's load sits.

## How a loading is scored

- The score is kept per **unit**: one container. Its **members** are the items of its list, in loading order. A move changes one or two lists, so only those are scored again.
- Most costs depend on where the items **stand**. The decoder ([`packing.hpp`](../../../optimaru/container_loading/cpp/cl/score/calculation/packing.hpp)) places a list and returns a `Packing`: the placed boxes with their positions. The constraints share one decode per container and list.
- Most candidate moves are only **previewed**: every constraint says what the changed lists would cost, and the engine applies the moves it accepts.
- Every solve searches on an assembly of the components in `cpp/cl/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/container_loading/cpp/cl/score/calculation/score_calculator.cpp), scores a finished loading with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/container_loading/cpp/cl/score/constraint/common.hpp) by what the constraint is:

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

// Off by default (weight 0). How high the load sits. Per container: the height of its placed items'
// centre of gravity, in thousandths of the container's height (500 = half way up); 0 when they
// weigh nothing.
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

**2. The Python spec**, `optimaru/container_loading/_constraints/gravity_height_cost.py`:

```python
from ..._constraint import Constraint


class GravityHeightCost(Constraint):
    """Height of each load's centre of gravity. Default: soft, weight 0 (off)."""

    name = "gravity_height_cost"
    label_en = "Height of the centre of gravity"
    label_ko = "무게중심 높이"
    description_en = (
        "For each container, the height of its load's centre of gravity in thousandths of the "
        "container's height (0 = on the floor, 500 = half way up). 0 for a container whose "
        "placed items weigh nothing. Off until it is given a weight."
    )
    description_ko = (
        "컨테이너마다 적재물 무게중심의 높이를 더합니다. 단위는 컨테이너 높이의 1/1000입니다(0 = 바닥, "
        "500 = 절반 높이). 적재된 물품의 무게가 0이면 0입니다. 가중치를 지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and costs a move nothing.

Build and use it:

```sh
export OPTIMARU_USE_CASES=container_loading
uv sync --reinstall-package optimaru       # rebuilds optimaru.container_loading._core
```

The build also rewrites `optimaru/container_loading/_catalog.py`, which imports the class and makes its instance `gravity_height_cost`. Commit that file with yours.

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

This prints `0hard/-32.48soft` with 5 pallets, and the centres of gravity at 370 thousandths of the height on average. At weight 0 the solve ends on 6 pallets and 439 (0.8.0). The loads sit lower, but the stores are split more often.

## 3. Check it

**A test file of its own**, `tests/container_loading/test_gravity_height_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score and every preview with a full recompute.

```python
"""gravity_height_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.container_loading as cl
from optimaru.container_loading.constraints import GravityHeightCost, get_constraints

from .._settings import step_limited


@pytest.mark.parametrize(
    ("loading", "cost"),
    [
        ([0, 1], 188),  # the heavy box below: (30 * 2 + 10 * 6) / 40 = 3 of 16
        ([1, 0], 313),  # the heavy box on top: (10 * 2 + 30 * 6) / 40 = 5 of 16
        ([], 0),
    ],
)
def test_the_cost_by_hand(loading, cost):
    boxes = [cl.Item("heavy", 4, 4, 4, weight=30), cl.Item("light", 4, 4, 4, weight=10)]
    problem = cl.ContainerLoadingProblem([cl.Container("c", 4, 4, 16)], boxes)
    problem.set_loading([loading])
    assert cl.constraint_costs(problem, [GravityHeightCost(weight=5)])["gravity_height_cost"]["costs"] == [cost]


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "gravity_height_cost"]
    picks = [*others, GravityHeightCost(weight=0.01)]
    problem = cl.generate_demo_data()
    cl.solve(problem, config=step_limited(cl, 2_000), constraints=picks, full_assert=True)
    assert problem.score.hard == 0
```

```sh
uv run pytest -q tests/container_loading tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=container_loading && cmake --build build -j
ctest --test-dir build --output-on-failure     # cl_test, cl_plugin_test
```

The other tests find the new constraint by themselves. `cl_plugin_test` walks at random with every constraint at a weight and compares each container's cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `cl.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the two independent scorers after your pull request: `raw_costs()` in `tests/container_loading/reference_container_loading.py` and in `benchmarks/container-loading/cpsat/container_loading_cpsat/evaluator`. They compute it from the positions and not from the `Packing`.

**On a loading of your own**, solve with every score checked the same way. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
cl.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 the engine does not ask it on a move.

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

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 0.01;`.

A whole number, with the raw cost in a coarser unit, is better. A fraction makes the search's running sum differ from the full recompute in the last bits, and `test_on_new_best_reports_step_and_score` and `test_solve_stops_at_the_first_feasible_solution_and_reports_it` compare the two exactly.

What states a score at the defaults changes with it:

- Expected scores in `tests/container_loading/cpp/` and in the Python tests.
- The two independent scorers of step 3: the tests fail until the one in `tests/container_loading/` has the constraint.
- The tables and the score text in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings, `CHANGELOG.md` and the notebook.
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
| the defaults | 39.4 |
| the defaults, listed | 41.8 |
| the defaults + the example at weight 0 | 40.1 |
| the defaults + the example at weight 0.01 | 40.9 |
| the same, kept with the decode (step 4) | 42.1 |
| the example on by default (step 5) | 41.7 |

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
| `cpp/cl/score/calculation/packing.hpp`, `packing.cpp` | | | the field, its reset, the function | |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/container_loading/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/container-loading/README.md`, `CHANGELOG.md` | | a row, a line | | defaults, score text |
| the other tests in `tests/container_loading/` | | | | expected scores, the reference |
| `benchmarks/container-loading` | | | | the evaluator, the model's objective, results |

Moves, the construction and the placement rule are a different subject: [Extending](README.md#extending) in the guide.
