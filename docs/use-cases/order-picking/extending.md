# Order picking: adding a constraint, step by step

Add a constraint to order picking in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its four constraints are in the [guide](README.md), the C++ files in [cpp.md](cpp.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, one field of the shared walk |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `orderRevisitCost`: the picks that bring a trolley back to an order it already left. Orders never share a bucket, so each return means finding the right bucket again.

## How a plan is scored

- The score is kept per **unit**: one trolley. Its **members** are its picks, in picking order.
- All four constraints are a sum of one term per trolley. A move changes one or two lists, so only those are scored again.
- Every solve scores on an assembly of these components (`cpp/op/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- Before a move is made, the engine asks what the changed trolleys would cost (a **move preview**). It hands over each candidate list as pieces of the lists that exist. A rejected move is never written.
- The four read one shared context, `TrolleyLoads` ([`trolley_loads.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp)): the meters walked after each pick, and the volume and picks of every order on every trolley. `OrderConsolidateMove` reads it too.
- A default solve reports the score of the full recompute, `ScoreCalculator` in `cpp/op/score/calculation/score_calculator.cpp`. `op_plugin_test` checks that both give the same score.

## 1. Change a constraint that exists

```python
import optimaru.order_picking as op
from optimaru.order_picking.constraints import OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints

solution = op.generate_demo_data(trolleys_count=10, orders_count=24)
changed = {"order_split_by_trolley_cost", "trolley_capacity_cost", "distance_from_last_pick_task_to_path_origin_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    OrderSplitByTrolleyCost(weight=100),                               # lighter (default 1000)
    TrolleyCapacityCost(level="soft", weight=5000),                    # hard by default
]                                                                      # the walk back: dropped
op.solve(solution, time_limit_seconds=10, constraints=picks)          # solves in place
```

To try weights without solving again, score a finished plan with other picks:

```python
from optimaru.order_picking.constraints import score

raw = op.constraint_costs(solution, picks)  # raw cost of every constraint, per trolley
print(score(raw, picks))                    # the (hard, soft) those picks give this plan
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

It derives from `OpUnitConstraint` ([`score/constraint/common.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/common.hpp)) and has one function, `cost(solution, unit, members)`: the raw cost of trolley `unit` picking `members` in that order.

**1. The component**, `optimaru/order_picking/cpp/op/score/constraint/order_revisit_cost.hpp`:

```cpp
#ifndef OP_SCORE_CONSTRAINT_ORDER_REVISIT_COST_HPP
#define OP_SCORE_CONSTRAINT_ORDER_REVISIT_COST_HPP

#include "op/score/constraint/common.hpp"

namespace op {

// Soft, weight 0 (opt-in, default_enabled = false): orderRevisitCost — a
// trolley that leaves an order for another and comes back to it later. Each
// order has its own bucket, so a picker who jumps between orders has to find
// the right bucket again. Raw cost per trolley = the picks whose order is
// not the previous pick's but was picked earlier on this trolley; 0 = every
// order's picks follow each other. Give it a weight to pick order by order.
struct OrderRevisitCost final : OpUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit OrderRevisitCost(double weight = kDefaultWeight)
        : OpUnitConstraint("orderRevisitCost", weight, kDefaultLevel) {}
    double cost(const OrderPickingSolution& solution, int /*unit*/,
                const std::vector<int>& members) const override {
        std::vector<char> left(solution.orders.size(), 0);  // order picked, then left
        std::int64_t revisits = 0;
        int previous = -1;
        for (int pickIndex : members) {
            const int order = solution.pickTasks[pickIndex].orderIndex;
            if (order == previous) continue;
            if (left[order]) ++revisits;
            if (previous >= 0) left[previous] = 1;
            previous = order;
        }
        return static_cast<double>(revisits);
    }
};

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_ORDER_REVISIT_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `order_revisit_cost` from it.
- `cost()` reads the solution's facts and its arguments only. It never reads a pick's `trolleyIndex`, `previousPickTask` or `nextPickTask`: a preview asks about lists that do not exist yet.
- `calculateDistance(solution.warehouse, a, b)` gives the distance between two locations.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: a hard contribution is rounded per trolley.
- A constraint that is not a sum over trolleys derives from `OpGlobalConstraint`; [step 4](#4-make-it-cheaper-per-move) says what that costs.

**2. The assembly**, `cpp/op/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<OrderRevisitCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/order_picking/_constraints/order_revisit_cost.py`:

```python
from ..._constraint import Constraint


class OrderRevisitCost(Constraint):
    """Picks that return to an order the trolley already left. Default: soft, weight 0 (opt-in)."""

    name = "order_revisit_cost"
    label_en = "Orders picked in pieces"
    label_ko = "끊어서 피킹한 주문"
    description_en = (
        "For each trolley, the picks whose order is not the previous pick's but was picked "
        "earlier on that trolley: each order has its own bucket, and every return means finding "
        "it again. One unit of cost is one return; 0 means every order's picks follow each other. "
        "Opt-in: the default weight is 0."
    )
    description_ko = (
        "트롤리마다, 바로 앞 피킹과 주문이 다르지만 그 트롤리에서 앞서 피킹한 적이 있는 주문의 피킹 "
        "수를 셉니다. 주문마다 버킷이 따로 있어 다시 돌아올 때마다 그 버킷을 찾아야 합니다. 한 번 "
        "돌아오는 것이 비용 1이며, 0이면 모든 주문의 피킹이 이어서 이루어집니다. 기본 가중치가 0이므로 "
        "쓰려면 가중치를 직접 지정해야 합니다."
    )
```

**4. Its default instance**, in `optimaru/order_picking/constraints.py`: the import `from ._constraints.order_revisit_cost import OrderRevisitCost`, `order_revisit_cost = OrderRevisitCost()` with the other instances, that instance at the end of `_DEFAULTS`, and both names in `__all__`.

Build and use it (`op` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=order_picking
uv sync --reinstall-package optimaru       # rebuilds optimaru.order_picking._core
```

```python
from optimaru.order_picking.constraints import OrderRevisitCost

others = [spec for spec in get_constraints() if spec.name != "order_revisit_cost"]
picks = [*others, OrderRevisitCost(weight=10)]
solution = op.generate_demo_data(trolleys_count=10, orders_count=24)
config = op.SolverConfig()
config.stop.step_limit = 3_000_000
config.run.random_seed = 1
op.solve(solution, config=config, constraints=picks)
raw = op.constraint_costs(solution, picks)
walk = sum(raw["distance_from_previous_pick_task_cost"]["costs"]) + sum(
    raw["distance_from_last_pick_task_to_path_origin_cost"]["costs"]
)
print(sum(raw["order_revisit_cost"]["costs"]), walk)
```

This prints 43 returns and 2,054 m of walking. At weight 0 the same solve leaves 206 returns and walks 1,422 m (0.20.0).

## 3. Check it

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/order_picking/cpp/op_plugin_test.cpp`:

```cpp
    {
        // Orders 0 1 0 1 0 on the first trolley: the third, fourth and fifth
        // picks each come back to an order the trolley left. Orders 0 0 1 on
        // the second: none does.
        OrderPickingSolution s = makeBase(2);
        const int t1 = addTrolley(s, 10, 100, origin);
        const int t2 = addTrolley(s, 10, 100, origin);
        for (int order : {0, 1, 0, 1, 0})
            s.trolleys[t1].pickTaskIndices.push_back(addPick(s, order, 1, origin));
        for (int order : {0, 0, 1})
            s.trolleys[t2].pickTaskIndices.push_back(addPick(s, order, 1, origin));
        check(rawCosts(s, "orderRevisitCost") == std::vector<double>{3.0, 0.0},
              "orderRevisitCost: [3, 0] (0 1 0 1 0; 0 0 1)");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=order_picking && cmake --build build -j
ctest --test-dir build --output-on-failure     # op_test, op_plugin_test
uv run pytest -q tests/order_picking tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the fifth:

| File | What to add |
| --- | --- |
| `tests/order_picking/cpp/op_plugin_test.cpp` | the count in `verifyConstraintTotals()`; the count and the row in `verifyCatalog()`. `rowIs()` expects a constraint that is on by default, so check the new row's fields directly (`rows[4].name == "orderRevisitCost"`, `!rows[4].default_enabled`, ...) |
| `tests/order_picking/test_constraint_specs.py` | the lists in `test_list_constraints_matches_the_spec_names`, `test_default_instance_carries_no_overrides` and `test_constraint_info_reports_the_cpp_defaults` |
| [README.md](README.md) | the row in the constraint table, equal to `op.constraint_info()` |
| [cpp.md](cpp.md), `constraints.py`, `_core.pyi`, `common.hpp`, `constraints.hpp`, `examples/order-picking.ipynb` | the counts and lists in the text |

**Incremental against full.** Solve with every score checked against a full recompute, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
op.solve(solution, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

The component of step 2 gets each candidate list written out and walks all of it. The other four join a few pieces instead. What each kind costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a function of the whole list | `OpUnitConstraint` with `cost()` over `members` | each changed list written out, and one walk of it | step 2 |
| a sum along the walk | `TrolleyLoadsConstraint` and a field of `TrolleyLoads` | one subtraction per piece | [`distance_from_previous_pick_task_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/distance_from_previous_pick_task_cost.hpp), the example below |
| a sum over the orders on a trolley | the same, in `takeChanges()` of `candidate()` | one term per order that leaves or joins | [`order_split_by_trolley_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/order_split_by_trolley_cost.hpp), [`trolley_capacity_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_capacity_cost.hpp) |
| anything across trolleys | `OpGlobalConstraint` with `supports_preview()` and `preview_cost()` | what your preview costs | food packaging's [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |

**Look for a sum that can be joined.** "Picked earlier on this trolley" looks back over the whole list, which pieces cannot answer. Count the **runs** instead, the stretches of picks of one order. The first run of an order is its start and every further one a return, so returns = runs - distinct orders. The context already has the orders, and the runs add up along the walk as the meters do.

**Add the sum to the shared walk**, in [`trolley_loads.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp). `TrolleyLoads::Sums` holds what adds up along the walk, and `leg()` and `firstLeg()` what one more pick adds:

```cpp
        std::int64_t runs = 0;      // stretches of picks of one order

        Sums operator+(const Sums& more) const {
            return {forward + more.forward, backward + more.backward, runs + more.runs};
        }
        Sums operator-(const Sums& less) const {
            return {forward - less.forward, backward - less.backward, runs - less.runs};
        }
```

```cpp
    Sums leg(const Pick& from, const Pick& to) const {
        return {meters(from, to), meters(to, from), from.order != to.order};
    }
    Sums firstLeg(const Pick& start, const Pick& to) const { return {meters(start, to), 0, 1}; }
```

`TrolleyLoads::Totals` gets the figure the component reads:

```cpp
        std::int64_t runs = 0;  // stretches of picks of one order on it
```

`takeUp()` sets it next to `state.totals.outbound`:

```cpp
        state.totals.runs = along.back().runs;
```

`holding()` adds to it in its loop, before `previous` moves on:

```cpp
            totals.runs += previous->order != picks_[pick].order;
```

`candidate()` clears it where it clears `totals.outbound`, and adds to it for a detached pick and for a piece:

```cpp
        totals.runs = 0;
```

```cpp
                totals.runs += previous->order != picks_[piece.begin].order;
```

```cpp
            totals.runs += (previous->order != first.order) + inside.runs;
```

**Read the field in the component.** Its base becomes `detail::TrolleyLoadsConstraint<OrderRevisitCost>`, in the struct and in the constructor, and `cost()` gives way to:

```cpp
    static std::int64_t of(const Trolley& /*trolley*/, const detail::TrolleyLoads::Totals& totals) {
        return totals.runs - totals.orders;
    }
```

The base answers `cost()` and the preview from it. The walk now adds the term in every solve, picked or not: here one comparison per pick. A term that costs more is better left in a component of its own.

**Three more rules**

- **Answer the preview in a global.** One global constraint without `supports_preview()` and `preview_cost()` (or `supports_piecewise_preview()` and `piecewise_preview_cost()`) makes the engine apply every move, score it and undo the rejected ones. The scores stay right, but the search is slower.
- **Allocate nothing in `cost()`.** Size buffers in `on_reset()`, which runs a few times in a solve, and clear them after each call.
- **Keep raw costs whole numbers**, so sums stay exact.

## 5. Turn it on by default

Do this when every solve should use the constraint. `op_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 10.0;`. It must be a whole number. The full recompute reads it through `kSoftWeight<OrderRevisitCost>` (`common.hpp`), which does not compile for a fractional weight or another level.

**2. The full recompute**, in `cpp/op/score/calculation/`:

- `score_calculator.hpp`: a member `orderRevisitCost` in `ConstraintTotals`, subtracted in `toScore()`.
- `score_calculator.cpp`: `kRevisitWeight = kSoftWeight<OrderRevisitCost>` next to the other weights, and the term at the end of `ScoreCalculator::calculateTotals()`:

```cpp
    // --- soft: orderRevisitCost, picks back on an order the trolley left --
    std::vector<char> left(static_cast<std::size_t>(orderCount), 0);
    for (const Trolley& trolley : solution.trolleys) {
        int previous = -1;
        for (int pickIndex : trolley.pickTaskIndices) {
            const int order = solution.pickTasks[pickIndex].orderIndex;
            if (order == previous) continue;
            if (left[order]) totals.orderRevisitCost += kRevisitWeight;
            if (previous >= 0) left[previous] = 1;
            previous = order;
        }
        std::fill(left.begin(), left.end(), 0);
    }
```

It counts the returns as they are defined, not as runs minus orders, so the test also checks step 4.

**3. What states a default score**, and changes with it

- The row in `verifyCatalog()` and in `test_constraint_info_reports_the_cpp_defaults`, and the weights in `test_weight_none_means_the_component_default`.
- `op_test`: the exact scores on the one-way loop of named locations.
- The constraint table and the score text in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings, and `CHANGELOG.md`.
- The CP-SAT model, `external_solver.order_picking` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/order-picking`](../../../benchmarks/order-picking). Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.order_picking as op
from optimaru.order_picking.constraints import get_constraints

steps = 3_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    solution = op.generate_demo_data(trolleys_count=10, orders_count=24)  # solve() works in place
    config = op.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    op.solve(solution, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  {solution.score}")
```

Both lines must end on the same score.

Measured on this instance (24 orders, 304 picks, 10 trolleys; optimaru 0.20.0, one thread of an Apple M4 Max, CPU time, median of seven runs). Differences of a few percent are noise.

| Assembly | Million steps per second |
| --- | --- |
| four constraints, default or picked | 0.83 |
| + the example at weight 0 | 0.84 |
| + the example of step 2 at weight 10 | 0.61 |
| + the example of step 4 at weight 10 | 0.70 |
| five constraints by default (step 5) | 0.70 |

Compare two rates only when both solves end on the same score, as steps 2 and 4 do. Other rows visit other plans.

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    solution = op.generate_demo_data(trolleys_count=10, orders_count=24)
    op.solve(solution, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = op.constraint_costs(solution, picks)
    print(seed, solution.score, sum(raw["order_revisit_cost"]["costs"]))
```

For a constraint that is on by default, `./build/order_picking/op_demo` solves the demo warehouse for 10 s: compare a build from before the change with one from after it. Against CP-SAT: `uv run order-picking-compare --seconds 10 --workers 8` in `benchmarks/order-picking/cpsat` ([README](../../../benchmarks/order-picking/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/op/score/constraint/<subject>_cost.hpp` | new | | base, `of()` | weight |
| `cpp/op/score/constraint/trolley_loads.hpp` | | | the field and its terms | |
| `cpp/op/constraints.hpp` | include, `emplace` | | | |
| `_constraints/order_revisit_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | the default in the text |
| `tests/order_picking/cpp/op_plugin_test.cpp` | | case, catalog row, count | | catalog row |
| `tests/order_picking/test_constraint_specs.py` | | lists | | catalog list, default weights |
| `docs/use-cases/order-picking/README.md`, `python.md`, `cpp.md`, `_core.pyi`, the notebook | | table row, counts | | defaults, score text |
| `cpp/op/score/calculation/score_calculator.hpp`, `cpp/op/score/calculation/score_calculator.cpp` | | | | `ConstraintTotals` member, the term |
| external-solver, `benchmarks/order-picking` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
