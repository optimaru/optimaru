# Order picking: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its four
constraints are in the [guide](README.md), [python.md](python.md) and [cpp.md](cpp.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | one C++ test case, a catalog row, a count, three lists in the tests |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header, one field of the shared walk |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `orderRevisitCost` counts how often a trolley returns to an order after
switching to another. Orders never share a bucket, so a picker who jumps from order to order
and back has to find the right bucket again. The four constraints price the walk, the buckets
and the splits; none prices the order the picks come in. Every snippet below was compiled and
run, and every figure measured, on 0.20.0, the first release with a single scoring path.
Timing results may vary with the solver version.

## How a plan is scored

A pick task is given a place on a trolley's pick list. The score is kept per
**unit**: one trolley, with the pick tasks of its list, in picking order, as its
**members**. There is no pool: after construction every pick is on some trolley. A
move changes one or two lists, so only those are scored again. All four constraints are
sums of one term per trolley (the order split counts the orders on each trolley), so
the assembly has no global constraint.

Every solve scores on an **assembly**: one component per constraint, `cpp/op/score/constraint/`.

| | `op.solve(solution)` | `op.solve(solution, constraints=[...])` |
| --- | --- | --- |
| Constraints | the four, at their defaults | the ones you list, with your settings |
| Steps per second | 0.83 million | 0.83 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The speeds are the demo warehouse made larger, `op.generate_demo_data(trolleys_count=10,
orders_count=24)` (24 orders, 304 picks, 10 trolleys of 4 buckets), 3 million steps, one thread of an
Apple M4 Max; [step 6](#6-measure) has the script. With one seed and a step limit the two make the
same moves and end on the same plan.

The four read one shared context, `TrolleyLoads`
([`trolley_loads.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp)).
For every trolley it keeps the meters walked after each pick, in both directions, and for every
order on it the volume and the number of picks. Before a move is made, the engine asks what the
changed trolleys would cost (a **move preview**) and hands over each candidate list as pieces of the
lists that exist. The context joins the pieces: the walk of a piece is one subtraction, and only the
orders of the picks that leave or join the trolley are counted again. A move that is rejected is
never written. `OrderConsolidateMove`, which gathers a split order onto one trolley, reads the same
tables, so it also runs in a solve with picks, unless none of the four is picked.

`ScoreCalculator` (`cpp/op/score/calculation/score_calculator.cpp`) computes the default score from
nothing. It gives `calculate_score` and the final score of a default solve, and `op_plugin_test`
checks the default assembly against it on 300 random list layouts and over 2,000 random list moves.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.order_picking as op
from optimaru.order_picking.constraints import OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints

solution = op.generate_demo_data(trolleys_count=10, orders_count=24)
changed = {"order_split_by_trolley_cost", "trolley_capacity_cost", "distance_from_last_pick_task_to_path_origin_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/order_picking/constraints.py).
The domain has two levels: `level="medium"` raises `ValueError`. Stop here if the constraint
you need is one of the four.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

Every constraint here derives from `OpUnitConstraint`
([`score/constraint/common.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/common.hpp)),
and you write one function, `cost(solution, unit, members)`: the raw cost of trolley
`unit` picking `members` in that order. It reads the solution's facts and its
arguments, and never the derived fields of a `PickTask` (`trolleyIndex`,
`previousPickTask`, `nextPickTask`): those describe the lists as they were last
scored, and a preview asks about lists that do not exist yet. A pick knows its
order (`PickTask::orderIndex`), its volume and its location;
`calculateDistance(solution.warehouse, a, b)` in `domain.hpp` gives the distance between two
locations in the solution's layout. A constraint that does not
decompose per trolley is a `OpGlobalConstraint`; [step 4](#4-make-it-cheaper-per-move)
says what that costs the assembly.

The example reads one list, so it is one function. Four edits:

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

The name passed to the base, `"orderRevisitCost"`, is the struct name with a
lower-case first letter. Python derives `order_revisit_cost` from it.

The defaults live in these two constants and nowhere else; Python reads them through
`op.constraint_info()`. `kDefaultLevel` is `Hard` or `Soft` (the score is the engine's
`Score` as it is: hard buckets short, soft meters and order splits), and the weight is
in units of that level. A hard constraint returns whole numbers, because a hard contribution
is rounded per trolley.

**2. The assembly**, `cpp/op/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<OrderRevisitCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/order_picking/_constraints/order_revisit_cost.py`:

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

**4. Its default instance**, in `optimaru/order_picking/constraints.py`: the import `from ._constraints.order_revisit_cost import OrderRevisitCost`, `order_revisit_cost = OrderRevisitCost()`
with the other instances, that instance at the end of `_DEFAULTS` (the
`list_constraints()` order), and both names in `__all__`.

Build and use it:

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

On the larger demo that prints 43 returns and 2,054 m of walking. The same solve with
the constraint at weight 0 (`constraints=get_constraints()`) leaves 206 returns and walks
1,422 m: at weight 10 the pickers walk 44% more to come back to an order 79% less
often.

What the engine does with the one function: for a move preview it writes out each changed trolley's
candidate list and calls `cost()` on it; when the move is made it calls `cost()` again for the
trolleys it changed and replaces what they contributed. Nothing else is asked of the constraint, and
`constraint_costs()` reports it per trolley.

## 3. Check it

**A case worked out by hand**, in `tests/order_picking/cpp/op_plugin_test.cpp`, next
to the other cases of `verifyRawCostsByHand()`. They build a solution with
`makeBase()`, `addTrolley()` and `addPick()` and read the raw cost of each trolley
off the default assembly with `rawCosts()`:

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

**The counts.** A fifth constraint fails two checks of `op_plugin_test` and three Python
tests. Update them:

- `op_plugin_test.cpp`: `constraint_totals().size() == 4` in
  `verifyConstraintTotals()`, and `rows.size() == 4` in `verifyCatalog()`. `rowIs()`
  there expects a constraint that is on by default, so check the new row's fields directly
  (`rows[4].name == "orderRevisitCost"`, `!rows[4].default_enabled`, ...);
- `tests/order_picking/test_constraint_specs.py`: the lists in
  `test_list_constraints_matches_the_spec_names`,
  `test_default_instance_carries_no_overrides` (the module-level instances, so the new
  one is imported there) and `test_constraint_info_reports_the_cpp_defaults`.

**Incremental against full.** Solve with every score checked against a full recompute, and every
preview of a move against the score after the move. It raises `RuntimeError` ("Score corruption:
...", the engine's `ScoreMismatchError`) if they differ:

```python
op.solve(solution, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

`op_plugin_test` does the same for the default assembly, which now holds the constraint,
but at weight 0, and a constraint at weight 0 is not asked on a move, previewed or applied.
The solve above, with the constraint picked, is what checks it.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `op.constraint_info()`; add the row. The constraints are
also counted or listed in "all four are scored by default" under the README table, in
[cpp.md](cpp.md), in the docstrings of `constraints.py` and `_core.pyi`, in the
comments of `common.hpp` and `constraints.hpp`, and the notebook
`examples/order-picking.ipynb` prints the constraint list.

## 4. Make it cheaper per move

The component of step 2 has each candidate list written out for it, walks it from the first pick and
allocates a flag per order, while the other four join a few pieces. Measured with the constraint at
weight 10 (million steps per second):

| The constraint as | larger demo |
| --- | --- |
| step 2: a walk of its own | 0.61 |
| a field of the shared walk, below | 0.70 |
| the four constraints without it, for reference | 0.83 |

A solve with another constraint visits other plans, so the last row is a reference, not a baseline.
The first two make the same moves and end on the same score. Most of a step here is
`OrderConsolidateMove`, which edits whole routes, so the constraints are the smaller part of the time
and the difference between the rows is all scoring.

**Look for a sum that can be joined.** "Picked earlier on this trolley" looks back over the whole
list, which pieces cannot answer. But count the **runs**, the stretches of picks of one order: the
first run of an order is its start and every further run is a return, so the returns are the runs
minus the distinct orders. The shared context has the orders already. The runs are a sum along the
walk, one for every pick whose order is not the order before it, and they join like the meters do.

**Sum it in the shared walk**,
[`trolley_loads.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp).
`TrolleyLoads::Sums` holds what adds up along the walk, `leg()` what one more pick adds, and
`takeUp()` keeps the sums after every pick of a list that changed. So the runs are one more field
of `Sums`, in its two operators and in the two functions that give a leg, where the first pick
always opens a run:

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

`TrolleyLoads::Totals` gets the figure the component reads, and `takeUp()` sets it next to
`state.totals.outbound`:

```cpp
        std::int64_t runs = 0;  // stretches of picks of one order on it
```

```cpp
        state.totals.runs = along.back().runs;
```

`holding()` walks a list of its own, and adds before `previous` moves on. The start of the walk is a
pick of no order, so the first pick needs no case of its own:

```cpp
            totals.runs += previous->order != picks_[pick].order;
```

`candidate()` joins the pieces. It starts from the figures the trolley has now, so it clears the runs
where it clears `totals.outbound`; a detached pick is one more pick, and a piece opens a run unless it
goes on with the order before it. Inside, a piece has as many runs whichever way it is walked:

```cpp
        totals.runs = 0;
```

```cpp
                totals.runs += previous->order != picks_[piece.begin].order;
```

```cpp
            totals.runs += (previous->order != first.order) + inside.runs;
```

The component then reads the field. Its base becomes
`detail::TrolleyLoadsConstraint<OrderRevisitCost>`, in the struct and in the constructor, and
`cost()` gives way to:

```cpp
    static std::int64_t of(const Trolley& /*trolley*/, const detail::TrolleyLoads::Totals& totals) {
        return totals.runs - totals.orders;
    }
```

The base answers both `cost()` and the preview from it. The walk now adds the term in every solve,
also where the constraint is not picked: one comparison per pick. A term that costs more
than that is better left in a component of its own.

What each kind of constraint costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a function of the whole list | `OpUnitConstraint` with `cost()` over `members` | each changed list written out, and one walk of it | step 2 |
| a sum along the walk | `TrolleyLoadsConstraint` and a field of `TrolleyLoads` | one subtraction per piece | [`distance_from_previous_pick_task_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/distance_from_previous_pick_task_cost.hpp), the example above |
| a sum over the orders on a trolley | the same, in `takeChanges()` of `candidate()` | one term per order that leaves or joins | [`order_split_by_trolley_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/order_split_by_trolley_cost.hpp), [`trolley_capacity_cost.hpp`](../../../optimaru/order_picking/cpp/op/score/constraint/trolley_capacity_cost.hpp) |
| anything across trolleys | `OpGlobalConstraint` with `supports_preview()` and `preview_cost()` | what your preview costs | none here; food packaging's [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |

**Answer the preview in a global.** The engine prices a move before it is made only when every global
constraint in the assembly says what its total would be: `supports_preview()` and `preview_cost()`,
or, without writing the candidate lists out, `supports_piecewise_preview()` and
`piecewise_preview_cost()`. One global that does not answer sends the whole assembly back to
applying every move, scoring it and undoing the rejected ones. The scores stay right; the speed does
not.

**Allocate nothing in `cost()`.** Where the walk of step 2 has to stay, size its flags in
`on_reset()` and clear them after each call: `on_reset()` runs when the score is rebuilt, which is a
few times in a whole solve here.

**Keep raw costs whole numbers.** Meters, buckets and counts keep sums exact, and a hard total is
never rounded. Return an integer from `of()`, or `static_cast<double>` of one from `cost()`.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search follows
the weight by itself, since it scores on the assembly. The full recompute must follow too:
`op_plugin_test` compares the two on random list layouts and over random list moves, so it fails from
the moment the weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 10.0;`.
It must be a whole number: the full recompute adds in `int64` and reads it
through `kSoftWeight<OrderRevisitCost>` (`common.hpp`), which fails to compile on a
fractional weight or another level.

**2. The full recompute**, `cpp/op/score/calculation/score_calculator.hpp` and
`cpp/op/score/calculation/score_calculator.cpp`. A member `orderRevisitCost` in `ConstraintTotals`
(named after the registry name, at the default weight), subtracted in `toScore()`;
`kRevisitWeight = kSoftWeight<OrderRevisitCost>` next to the other weights; and the
term at the end of `ScoreCalculator::calculateTotals()`:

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

It counts the returns as they are defined, not as runs minus orders, so the comparison also checks
that step 4 counts the same thing.

The default solve ran at 0.70 million steps per second with the fifth constraint in it, against 0.83
with four: it visits other plans, so the two speeds are not the cost of the term.

**3. What else moves.** A constraint that is on by default changes every default score.
With the example at weight 10 these failed, and are expected to:

- the catalog checks of step 3 again: the row's weight and `default_enabled` in
  `verifyCatalog()`, and the list in `test_constraint_info_reports_the_cpp_defaults`;
- `test_weight_none_means_the_component_default`, which spells out the default weights
  of the four constraints and so leaves the fifth out;
- two checks of `op_test` on a one-way loop of named locations, which expect the exact score of the
  best plan: with returns priced, another plan is the best one;
- the constraint tables and the score text ("soft = -(travel distance + 1000 x (order,
  trolley) pairs)") in [README.md](README.md), [python.md](python.md),
  [cpp.md](cpp.md), `constraints.py`, `_core.pyi`, `domain.hpp`,
  `score_calculator.hpp`, `common.hpp`, `constraints.hpp`, and `CHANGELOG.md`;
- the CP-SAT model, `external_solver.order_picking` in
  [external-solver](https://github.com/optimaru/external-solver): a plugin
  subclassing the spec, defaults from `constraint_info()`. The benchmark,
  [`benchmarks/order-picking`](../../../benchmarks/order-picking), rescores both answers with this use
  case's evaluator, so without the same constraint in the CP-SAT model it no longer compares
  one objective, and its published results change.

## 6. Measure

**Steps per second.** The same number of steps with one seed, on the larger demo:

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

Both lines end on the same score: same seed, same steps, same scoring.

| Measured, median of seven runs, by CPU time (million steps per second) | Larger demo |
| --- | --- |
| default solve, four constraints | 0.83 |
| picks, four constraints | 0.83 |
| picks, four + the constraint of step 2 at weight 0 (`get_constraints()`) | 0.84 |
| picks, four + the constraint of step 2 at weight 10 | 0.61 |
| picks, four + the constraint of step 4 at weight 10 | 0.70 |
| default solve, five constraints (step 5) | 0.70 |

All rows were taken in one session on a machine that was not idle, which is why they count CPU time
and not the wall time the script prints; read a difference of a few percent as noise. Compare two
rates only when the two solves end on the same score: then they made the same moves, and the
difference is the scoring.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
plans at the same budget over several seeds, before and after: the score, and the raw
totals the constraint trades against each other.

```python
for seed in range(1, 6):
    solution = op.generate_demo_data(trolleys_count=10, orders_count=24)
    op.solve(solution, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = op.constraint_costs(solution, picks)
    print(seed, solution.score, sum(raw["order_revisit_cost"]["costs"]))
```

For a constraint that is on by default (step 5), `./build/order_picking/op_demo` solves the
demo warehouse for 10 s: build the tree before and after the change into
two build directories and run the two binaries in turn. Against CP-SAT,
`uv run order-picking-compare --seconds 10 --workers 8` in
`benchmarks/order-picking/cpsat` ([README](../../../benchmarks/order-picking/README.md)).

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
