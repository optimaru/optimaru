# Bin packing: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its four
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | hand cases in the C++ test, the reference scorer, the counts and lists in the tests |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `loadBalanceCost` measures how far each occupied bin falls short of an
even share of the load. The even share is the total item weight divided by the fewest bins
that could hold it. The constraint evens out the loads of the bins in use. Every snippet below
was compiled and run, and every figure measured, on optimaru 0.4.3. Steps 3 and 5 and every
steps-per-second figure are from 0.20.0, the first release with a single scoring path. Timing
results may vary with the solver version.

## How a packing is scored

An item is assigned a bin. There are as many bins as items, all alike. The score is
kept per **unit**: one bin, with the items assigned to it as its **members**. A
change moves one item and a swap two, so only the bins they leave and join are
scored again. The macro moves of the domain (`EmptyBinMove`, `RepackMove` and
`TradeMove`) move several items in one step.

Every solve searches on an assembly of components, one per constraint, in
`cpp/bp/score/constraint/`:

| | `bp.solve(problem)` | `bp.solve(problem, constraints=[...])` |
| --- | --- | --- |
| Assembly | the default one, `defaultConstraints()`: the four, at their defaults | the ones you list, with your settings |
| Final score | the full recompute, `ScoreCalculator::score()` in `cpp/bp/score/calculation/score_calculator.cpp` | your assembly's |
| Steps per second | 0.97 million | 0.99 million with the four defaults (the same assembly) |
| Steps per second, macro moves off | 7.35 million | 7.33 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The full recompute is the four defaults written out by hand. `bp_plugin_test` checks that it
and the default assembly give the same score on 500 random assignments.

The speeds are a generated instance of 120 items ("sq1" of the benchmark, 43 bins at
best), one thread of an Apple M4 Max; [step 6](#6-measure) has the script. In the
default search the macro moves take most of a step. With them off (`custom_moves.empty_bin`,
`custom_moves.repack`, `custom_moves.trade`, and `acceptance.fill_tie_break`, which follows
every step in a copy of the loads) a step is a change or a swap and scoring is most of it.
That search is the worse one, though: it ends on 46 bins after 10 million steps where the
default search reaches 43 in 2 million. Steps 1 to 4 add a constraint to the default assembly
at weight 0; step 5 gives it a weight and adds it to the full recompute.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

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
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/bin_packing/constraints.py).
Stop here if the constraint you need is one of the four.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

There is no base that asks for one term per item: the bins are alike, so nothing
depends on one item and its bin alone. The bases are the engine's two, under the
aliases of
[`score/constraint/common.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/common.hpp).
Pick the base by what the constraint is:

| The constraint is | Base | You write |
| --- | --- | --- |
| a cost per bin, read off the items in it | `BpUnitConstraint` | `cost(problem, bin, members)` |
| one number for the whole packing (a count of bins) | `BpGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` |

The exponent, offset and clip of a pick shape each bin's cost for the first kind and
the one total for the second. That is why `usedBinsCost` is a global: its exponent
shapes the bin count.

The example is a cost per bin, so it is one function. Four edits:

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

The name passed to the base, `"loadBalanceCost"`, is the struct name with a
lower-case first letter. Python derives `load_balance_cost` from it. `on_reset()` is
the line every component here has: it refuses a problem that
`ScoreCalculator::prepare()` has not checked (capacity and weights above 0).

The defaults live in the two constants and nowhere else; Python reads them through
`bp.constraint_info()`. `kDefaultLevel` is `Hard` or `Soft`: bin packing has no
medium level (its `Score` in `domain.hpp` is the engine's two-level score), and a
pick with `level="medium"` raises `ValueError`. A hard constraint returns whole numbers,
because a hard contribution is rounded per bin; every constraint here counts weight, items
or bins, so return `static_cast<double>` of an integer.

**2. The assembly**, `cpp/bp/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<LoadBalanceCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/bin_packing/_constraints/load_balance_cost.py`:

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

**4. Its default instance**, in `optimaru/bin_packing/constraints.py`: the import `from ._constraints.load_balance_cost import LoadBalanceCost`, `load_balance_cost =
LoadBalanceCost()` with the other instances, that instance in `_DEFAULTS` before
`used_bins_cost` (the catalog lists the per-bin constraints first, the global last), and
both names in `__all__`.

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

On the demo instance that sum is 4, with bin loads from 91 to 97. A default solve of
the same length (`constraints=None`) leaves it at 22, with loads from 84 to 100.
Both use 8 bins.

What the engine does with the component: it keeps the constraint's raw cost of every bin,
and when an item moves it calls `cost()` again for the bin the item leaves and the
bin it joins. The constraint is already incremental per bin.

## 3. Check it

**Cases worked out by hand**, in `tests/bin_packing/cpp/bp_plugin_test.cpp`, with
the other raw costs in `verifyRawCostsByHand()`: two positive cases and a zero case.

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

A fourth case after them scores the first packing twice: the default assembly gives
-5hard/-2soft, the constraint at weight 2 gives -5hard/-12soft.

```sh
cmake -B build -DOPTIMARU_USE_CASES=bin_packing && cmake --build build -j
ctest --test-dir build --output-on-failure        # bp_test and bp_plugin_test
uv run pytest -q tests/bin_packing tests/test_constraints_contract.py
```

**The counts.** A fifth constraint fails two checks of `bp_plugin_test` that count or
list the catalog, every comparison of raw totals with the full recompute in `bp_test` and
`bp_plugin_test`, and 26 Python tests. Update them:

- `bp_plugin_test.cpp`, the catalog: `constraint_totals().size() == 4`, and
  `rows.size() == 4` in `verifyCatalog()`. The new row is `rows[3]`, before
  `usedBinsCost`. `rowIs()` expects a constraint that is on by default, so check the new
  row's fields directly (`!rows[3].default_enabled`);
- the comparison with the full recompute: `rawTotals()` in
  `tests/bin_packing/cpp/bp_fixtures.hpp` lists every component's raw total, and both tests
  compare it with the full recompute's `RawCosts` through `asList()`, on 500 random
  assignments and after every move of their walks. The full recompute gets the raw total
  too, though nothing weighs it yet: a field `loadBalance` in `RawCosts`
  (`score_calculator.hpp`, and its `operator==`) before `usedBins`, and its sum in
  `ScoreCalculator::rawCosts()`:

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

  stored in `raw.loadBalance`. Then add the field to `asList()` and the name to
  `kConstraintNames` in `bp_fixtures.hpp`, both at the constraint's place in the catalog.
  The walks then check its raw total after every move, and that it is non-zero at some
  step;
- `tests/bin_packing/test_constraint_specs.py`: `NAMES`, the instance lists in
  `test_get_constraints_defaults_to_the_full_set` and
  `test_module_level_instances_keep_every_default`, the rows of
  `test_constraint_info_reports_the_cpp_defaults`, and the raw costs of
  `test_the_hand_instance`.

**The reference scorer.** `tests/bin_packing/reference_bin_packing.py` is a second
implementation in plain Python, and `test_reference_parity.py` compares every
constraint's total with it on samples and on 600 random assignments. Add the constraint
there, written independently: its name in `REFERENCE_NAMES` and `ENGINE_NAME`, its
entry in `constraint_costs()` with a default weight of 0, and its spec in `SPEC_OF`
of the parity test.

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
bp.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

`bp_plugin_test` does the same for the default assembly, which now holds the constraint:
5,000 random moves and two walks of the macro moves, every bin's cost against a
fresh assembly after each.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `bp.constraint_info()`; add the row. The notebook
`examples/bin-packing.ipynb` prints the constraint list.

## 4. Make it cheaper per move

On the assembly a move costs, for every constraint, one call for the bin an item leaves
and one for the bin it joins. What that call is depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| read off the whole bin (a clamp, a threshold) | `BpUnitConstraint` with `cost()` | one pass over the items of the bin | [`bin_capacity_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/bin_capacity_cost.hpp), step 2 |
| a sum of terms per item or per pair of items in one bin | the same, with `supports_delta()` and `delta_cost()` | one pass over the bin's other items, for the moved item only | [`color_conflict_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/color_conflict_cost.hpp), [`item_conflict_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/item_conflict_cost.hpp) |
| one number across bins | `BpGlobalConstraint` with `supports_member_change()` and `on_member_changed()`: keep your own totals | what your update costs | [`used_bins_cost.hpp`](../../../optimaru/bin_packing/cpp/bp/score/constraint/used_bins_cost.hpp) |

A unit constraint with `cost()` alone is correct: the engine then recomputes the
whole bin on every change. `delta_cost()` returns what one item adds given the
others, and must equal `cost(with the item) - cost(without it)` exactly;
`full_assert` (step 3) checks that it does. The example gains nothing from one: what
an item adds depends on the whole load, and a bin holds few items (2.8 on average on
the measured instance). What it can save is the part that does not depend on the bin.

**Compute once per solve.** The facts never change during a solve, so what reads
only facts can be computed once. `on_reset()` runs when the solve starts:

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

With the constraint at weight 1 and the macro moves off, the assembly went from 5.80 to 6.40
million steps per second, and the solve ended on the same score, as it must. In the
default search the same change is about the spread of the runs (0.92 to 0.93 million
before, 0.93 to 0.95 after): the macro moves take most of a step there. The full
recompute's loop of step 3 calls `LoadBalanceCost::evenShare(problem)` now, so the share
is written once. A solve calls
`on_reset()` twice, at its start and on its result. Under `full_assert` the engine
rebuilds at every score, so `on_reset()` runs at every step there; 20,000 checked steps
still take 0.03 seconds on the demo instance.

**A constraint at weight 0 costs a move nothing.** `get_constraints()` now returns five
picks, the new constraint at weight 0 among them. The assembly leaves a unit constraint
at weight 0 out of every move, and calls its `cost()` only at the two resets of a solve
and when `constraint_costs()` reports it: 7.39 million steps per second with the five,
7.29 million with the four others alone (macro moves off), the same speed within the
spread of the runs.

**Scratch buffers.** `ColorConflictCost` and `ItemConflictCost` size a `mutable`
buffer in `on_reset()` and leave it zeroed after every call, so no call allocates.

## 5. Put it on the default path

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`).
`bp.solve(problem)` searches on the default assembly, where the constraint already is, so
the weight turns it on; it reports the full recompute's score, so the recompute has to
weigh it too. `bp_plugin_test` compares the default assembly with the full recompute on
random assignments, so it fails from the moment the weight is not 0 until both sides
agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1.0;`.
It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/bp/score/calculation/score_calculator.cpp`. The raw total is there since
step 3; read the weight off the component, `kLoadBalanceWeight` next to the other weights
and in their `static_assert`, and weigh the total into the soft level in
`ScoreCalculator::score()`:

```cpp
    score.soft = static_cast<double>(
            -(kUsedBinsWeight * raw.usedBins + kLoadBalanceWeight * raw.loadBalance));
```

The search does not read the recompute: with the macro moves off the default solve ran at
6.44 million steps per second with the fifth constraint at weight 1, as the assembly with it
at weight 1 did in step 4.

**3. The tests of both sides.** In the reference scorer the constraint's default weight
becomes 1. With that, the comparisons of both C++ tests and all of
`test_reference_parity.py` pass.

**4. What else moves.** A constraint that is on by default changes every default score:

- hand-computed scores: 13 checks of `tests/bin_packing/cpp/bp_test.cpp` (seven hand
  cases, the two 20-item samples, four of the macro moves by hand), 6 of
  `bp_plugin_test.cpp` (the partial assemblies and one override), and 8 Python tests
  that state the defaults or score or solve at them (`test_bin_packing.py`,
  `test_constraint_specs.py`, `test_solve.py`). The two checks of step 3 that say
  the constraint is off fail as well;
- `bp_test.cpp` checks every constraint by hand on both sides: give it a positive and a
  zero case in `verifyConstraintsByHand()`;
- the tables, the score formulas and the counts ("four", "the three per-bin
  constraints") in [README.md](README.md), [python.md](python.md), `constraints.py`,
  `__init__.py`, `_core.pyi`, `domain.hpp`, `score_calculator.hpp`,
  `constraints.hpp` and `score/constraint/common.hpp`;
- the CP-SAT model the benchmark compares against, `external_solver.bin_packing` in
  [external-solver](https://github.com/optimaru/external-solver): a plugin that
  subclasses the spec and takes its defaults from `constraint_info()`, and its place
  in `REGISTRY`. That repository's `tests/bin_packing/test_constraint_parity.py`
  pins assignments in CP-SAT and compares every name of `list_constraints()` with
  the engine's raw cost, so it asks for the plugin from step 2 on. Without the same
  constraint there, [`benchmarks/bin-packing`](../../../benchmarks/bin-packing) no longer
  compares one objective: CP-SAT then minimizes the bins alone;
- the published results in `benchmarks/bin-packing/README.md`, the recorded baseline
  of `bin_packing_cpsat/quality_bench.py`, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps on both paths, with one seed, once
with the default search and once with the macro moves off (run it with `uv run python`
in `benchmarks/bin-packing/cpsat`, whose package holds the generated instances):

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

The two lines of a search end on the same score: same seed, same steps, same
assembly. If they differ after a change, the default assembly and `get_constraints()`
no longer agree. The rows
of steps 2 and 4 pick the constraint at weight 1, `[*others, LoadBalanceCost(weight=1)]`
as in step 2: in `get_constraints()` it is at weight 0, where it costs a move nothing
(step 4).

| Measured on sq1, million steps per second | Default search, 2 million steps | Macro moves off, 10 million steps |
| --- | --- | --- |
| default path, four constraints | 0.97 | 7.35 |
| assembly, four constraints | 0.99 | 7.33 |
| assembly, four + the constraint of step 2 at weight 1 | 0.93 | 5.80 |
| assembly, four + the constraint with the share of step 4, at weight 1 | 0.94 | 6.40 |
| default path, five constraints (step 5) | 0.94 | 6.44 |

Each figure is the median of three runs, the builds taking turns so that the load of the
shared machine fell on all of them alike. The default path and the assembly of the same
constraints are one assembly, so the first two rows differ only by noise. Read what a constraint costs per move in the
right-hand column: in the left-hand one the macro moves cost more than scoring, and a
constraint with a weight changes which moves are taken.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
bins at the same budget over several seeds, before and after:

```sh
cd benchmarks/bin-packing/cpsat
export OPTIMARU_USE_CASES=bin_packing      # keep it set: uv rebuilds when it changes
uv sync
uv run bin-packing-quality-bench --seconds 2 --seeds 1,2,3    # bins per seed
uv run python -m bin_packing_cpsat.benchmark --seconds 1 --workers 2 --cpsat-grace 20
```

`bin-packing-quality-bench` solves generated instances on the default path only, so it measures
a constraint after step 5; `--check` fails when a run uses more bins than the recorded
baseline. With `loadBalanceCost` on by default its eight instances still ended on
their lower bounds. The last command is the comparison with CP-SAT on generated
instances, and `bin-packing-public-bench` the one on public instances
([README](../../../benchmarks/bin-packing/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/bp/score/constraint/<subject>_cost.hpp` | new | | `on_reset` | weight |
| `cpp/bp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/load_balance_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | docstring, counts in the text |
| `tests/bin_packing/cpp/bp_plugin_test.cpp` | | cases, counts | | expected scores |
| `tests/bin_packing/cpp/bp_fixtures.hpp` | | `asList()`, `kConstraintNames` | | |
| `tests/bin_packing/test_constraint_specs.py` | | lists | | expected scores |
| `tests/bin_packing/reference_bin_packing.py`, `test_reference_parity.py` | | the constraint, weight 0 | | weight |
| `docs/use-cases/bin-packing/README.md`, `python.md` | | table row | | defaults |
| `cpp/bp/score/calculation/score_calculator.cpp`, `cpp/bp/score/calculation/score_calculator.hpp` | | `RawCosts`, the raw total | `evenShare()` | the weight |
| `tests/bin_packing/cpp/bp_test.cpp`, `test_bin_packing.py`, `test_solve.py` | | | | expected scores, cases |
| external-solver, `benchmarks/bin-packing` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
