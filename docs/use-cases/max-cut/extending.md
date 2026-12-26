# Max-cut: adding a constraint, step by step

Add a constraint to max-cut in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its six constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | the raw total in the full recompute, C++ test cases, the lists of constraints in the tests, the reference scorer |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `uncutEdgesCost`: the number of edges a side keeps inside, whatever their weight. The cut weight values the heavy edges; this constraint counts every uncut edge the same.

## How a partition is scored

- The score is kept per **unit**. A unit is one side; its **members** are the vertices on it. A move flips one vertex or swaps two.
- Four of the six constraints are a sum of one term per side. The imbalance and the cut are **global**: one number for the whole partition, from totals they keep themselves.
- Every solve searches on an **assembly**, one component per constraint (`cpp/mc/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator` in `cpp/mc/score/calculation/score_calculator.cpp`: the six written out by hand. Tests check that both give the same score and the same raw costs.

## 1. Change a constraint that exists

```python
import random

from optimaru import max_cut
from optimaru.max_cut.constraints import CutWeightCost, PartitionImbalanceCost, get_constraints
from optimaru.max_cut.models import EdgeModel, MaxCutProblemModel

rng = random.Random(5)  # g400 of the benchmark
vertices = [f"V{v}" for v in range(400)]
edges = [
    EdgeModel(source=vertices[a], target=vertices[b], weight=rng.randint(1, 10))
    for a in range(400)
    for b in range(a + 1, 400)
    if rng.random() < 0.03
]
problem = MaxCutProblemModel(vertices=vertices, edges=edges)

changed = {"cut_weight_cost", "partition_imbalance_cost", "partition_size_bounds_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    CutWeightCost(weight=2),                                           # heavier (default 1)
    PartitionImbalanceCost(weight=1, level="hard"),                    # soft and off by default
]                                                                      # partition_size_bounds_cost: dropped
result = max_cut.solve(problem, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished partition with other picks:

```python
from optimaru.max_cut.constraints import score

raw = max_cut.constraint_costs(result, picks)  # raw cost of every constraint, per side or as one total
print(score(raw, picks))                       # the score those picks give this partition
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/common.hpp) by what the cost is:

| The cost is | Base | You write |
| --- | --- | --- |
| a sum of one term per side | `McUnitConstraint` | `cost(problem, side, members)` |
| one number for the whole partition | `detail::MemberChangeConstraint` | `reset()`, `on_member_changed()` and `cost()` |

**1. The component**, `optimaru/max_cut/cpp/mc/score/constraint/uncut_edges_cost.hpp`:

```cpp
#ifndef MC_SCORE_CONSTRAINT_UNCUT_EDGES_COST_HPP
#define MC_SCORE_CONSTRAINT_UNCUT_EDGES_COST_HPP

#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Soft, off by default (weight 0): uncutEdgesCost — the edges a side keeps
// inside, counted whatever their weight. Raw cost per side u = the edges
// between two different vertices that are both on side u, so 0 = every edge
// is cut. The two sides sum to the count of uncut edges. A self-loop never
// counts (no partition cuts it); parallel edges count once each; an edge with
// an unassigned endpoint is inside no side.
struct UncutEdgesCost final : McUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UncutEdgesCost(double weight = kDefaultWeight)
        : McUnitConstraint("uncutEdgesCost", weight, kDefaultLevel) {}

    double cost(const MaxCutProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        const std::vector<char> in = detail::memberFlags(problem, members);
        double total = 0.0;
        for (const Edge& edge : problem.edges) {
            if (edge.source != edge.target && in[edge.source] && in[edge.target]) total += 1.0;
        }
        return total;
    }
};

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_UNCUT_EDGES_COST_HPP
```

Rules for the component:

- `cost()` reads only the facts, the side and its members. An unassigned vertex (-1, during ruin and recreate) is a member of neither side.
- The name is the struct name with a lower-case first letter. Python derives `uncut_edges_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`: this use case has no medium level.
- A hard constraint returns whole numbers: hard contributions are rounded per side.
- A reward, such as `cutWeightCost`, returns a raw cost of 0 or less and sets `reward = true; level_flippable = false;` in its constructor. It can never be hard.

**2. The assembly**, `cpp/mc/constraints.hpp`: include the header and add one line to `defaultConstraints()`, after `PartitionSizeBoundsCost` (the per-side constraints come first, the globals after them):

```cpp
    assembly.emplace<UncutEdgesCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score and costs a move nothing.

**3. The Python spec**, `optimaru/max_cut/_constraints/uncut_edges_cost.py`:

```python
from ..._constraint import Constraint


class UncutEdgesCost(Constraint):
    """Edges with both endpoints on one side, counted. Opt-in: soft, weight 0."""

    name = "uncut_edges_cost"
    label_en = "Uncut edges"
    label_ko = "잘리지 않은 간선"
    description_en = (
        "Per side, the number of edges between two different vertices of that side, whatever their weight. "
        "One unit of cost is one edge left inside a side; 0 means every edge is cut. Its default weight is 0, "
        "so it only counts once you give it a weight."
    )
    description_ko = (
        "각 쪽에서 서로 다른 두 정점을 잇는 간선 가운데 양 끝이 모두 그 쪽에 놓인 간선의 수이며, 가중치는 세지 않습니다. "
        "한쪽 안에 남은 간선 하나가 비용 1이며, 0이면 모든 간선이 잘린 것입니다. "
        "기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
```

**4. Its default instance**, in `optimaru/max_cut/constraints.py`: the import `from ._constraints.uncut_edges_cost import UncutEdgesCost`, `uncut_edges_cost = UncutEdgesCost()` with the other instances, that instance in `_DEFAULTS` after `partition_size_bounds_cost`, and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=max_cut
uv sync                                    # rebuilds optimaru.max_cut._core
```

```python
from optimaru.max_cut.constraints import UncutEdgesCost

others = [spec for spec in get_constraints() if spec.name != "uncut_edges_cost"]
picks = [*others, UncutEdgesCost(weight=2)]
config = max_cut.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = max_cut.solve(problem, config=config, constraints=picks)
print(max_cut.constraint_costs(result, picks)["uncut_edges_cost"]["costs"], result.cut_weight)
```

On g400 this prints `[383.0, 330.0] 9619`: 713 uncut edges. A default solve of the same length leaves 766, at a cut weight of 9,627 (0.20.0).

The engine calls `cost()` for a side whenever a vertex joins or leaves it. That is correct and slow, because the function reads every edge of the graph. Step 4 changes that.

## 3. Check it

**The raw total in the full recompute.** Tests compare the raw costs of every constraint, on or off, with `RawCosts` (`cpp/mc/score/calculation/score_calculator.hpp`). Add a field after `size`, and `uncutTotal()` for the sum of the two sides:

```cpp
    std::int64_t uncut[kSideCount] = {0, 0};      // uncutEdgesCost
```

and the count in `ScoreCalculator::rawCosts()` in `score_calculator.cpp`, before the imbalance:

```cpp
    // uncutEdgesCost: an edge between two different vertices of one side.
    for (const Edge& edge : problem.edges) {
        const int a = problem.sideOf(edge.source);
        if (edge.source != edge.target && a >= 0 && problem.sideOf(edge.target) == a)
            ++raw.uncut[a];
    }
```

In `tests/max_cut/cpp/mc_fixtures.hpp`, add the name after `"partitionSizeBoundsCost"` in `kConstraintNames`, and `sides(raw.uncut)` in the same place in `expectedUnitCosts()`. The random walks of both C++ tests then check the constraint after every move.

**Cases worked out by hand**, in `verifyRawCostsByHand()` of `tests/max_cut/cpp/mc_plugin_test.cpp`:

```cpp
    {
        // uncutEdgesCost: the edges inside each side, counted. It is opt-in,
        // so it scores at a weight.
        MaxCutProblem p = fixtureH();
        p.side = {0, 1, 1, 1};  // B-C and C-D inside side 1; A-B cut
        check(rawCosts(p, "uncutEdgesCost") == Costs({0.0, 2.0}),
              "uncutEdgesCost: [0, 2] (B-C, C-D on side 1)");
        DecomposedCalculator calculator;
        defaultConstraints().weight("uncutEdgesCost", 3).into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{-5, 2.0 - 6.0}),
              "uncutEdgesCost at weight 3: 3 x 2 soft off the cut 2");
        p.side = {0, 1, 0, 1};  // every edge cut
        check(rawCosts(p, "uncutEdgesCost") == Costs({0.0, 0.0}), "uncutEdgesCost: zero");
        MaxCutProblem q = graph({"A", "B", "C"}, {{0, 0, 5}, {0, 1, 1}, {1, 0, 2}, {1, 2, 3}});
        q.side = {1, 1, kUnassigned};  // a self-loop, A-B twice, B-C to nowhere
        check(rawCosts(q, "uncutEdgesCost") == Costs({0.0, 2.0}),
              "uncutEdgesCost: [0, 2] (no self-loop, both parallel edges, no -1 endpoint)");
    }
```

`verifyHandCalculated()` in `mc_test.cpp` checks the full recompute by hand. Add a pair there on fixture H: `[0, 2]` on the partition 0, 1, 1, 1 and `[1, 1]` on 1, 1, 0, 0.

```sh
cmake -B build -DOPTIMARU_USE_CASES=max_cut && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the seventh:

| File | What to add |
| --- | --- |
| `tests/max_cut/cpp/mc_plugin_test.cpp` | the names in `verifyConstraintTotals()`; `rows.size() == 6`, the row and `names()` in `verifyCatalog()`, where the check that the imbalance is off moves from `rows[4]` to `rows[5]` |
| `tests/max_cut/test_constraint_specs.py` | `NAMES`, the instances, the `constraint_info()` rows, the raw costs in `test_constraint_costs_match_the_hand_calculation`, the constraints at weight 0 in `test_weight_none_means_the_component_default`; a case with the constraint picked, soft and hard, in `test_levels_by_hand_on_both_paths` |
| [README.md](README.md) | the row in the constraint table, equal to `max_cut.constraint_info()` |

**The reference scorer.** `tests/max_cut/reference_max_cut.py` is a second implementation in plain Python, and `test_reference_parity.py` compares the engine with it. Add the name to `REFERENCE_NAMES` and `ENGINE_NAME`, the default `(False, 0.0)` to `REFERENCE_DEFAULTS`, and the terms to `constraint_costs()`, one per edge:

```python
        "uncut_edges": [
            int(edge["source"] != edge["target"] and partition.get(edge["source"]) == partition.get(edge["target"]))
            for edge in edges
        ],
```

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
max_cut.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a wrong score would not show.

**The CP-SAT model.** `external_solver.max_cut` in [external-solver](https://github.com/optimaru/external-solver) has one plugin per constraint, and its parity test fails for a constraint without one, on or off by default. Add the constraint there with an exact encoding.

## 4. Make it cheaper per move

For every constraint, a move costs one call for the side a vertex leaves and one for the side it joins. What that call costs depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per vertex of the side | `McUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | one lookup | [`fixed_partition_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/fixed_partition_cost.hpp) |
| a sum over pairs or edges inside a side | the same, with `delta_cost()` over the vertex's list | the vertex's pairs or edges | this step |
| a function of the side's size | `McUnitConstraint` with `cost()` and a `delta_cost()` that compares the size with and without the vertex | two evaluations of the function | [`partition_size_bounds_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/partition_size_bounds_cost.hpp) |
| one number across both sides | `detail::MemberChangeConstraint`: keep your own totals in `on_member_changed()`, and a flip in one `on_member_moved()` when the leave and the join share a pass | what your update costs | [`cut_weight_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/cut_weight_cost.hpp) |

With `cost()` alone the engine recomputes the whole side on every change. `delta_cost()` returns what one vertex adds given the others. It must equal `cost(with the vertex) - cost(without it)` exactly, and `full_assert` checks it. Add to the component of step 2:

```cpp
    void on_reset(const MaxCutProblem& problem) override { detail::requirePrepared(problem); }
```

```cpp
    bool supports_delta() const override { return true; }
    double delta_cost(const MaxCutProblem& problem, int unit, const std::vector<int>& /*members*/,
                      int vertex) const override {
        double delta = 0.0;
        for (int k = problem.adjStart[vertex]; k < problem.adjStart[vertex + 1]; ++k) {
            if (problem.side[problem.adjVertex[k]] == unit) delta += 1.0;
        }
        return delta;
    }
```

This took the example at weight 2 from 0.24 to 5.20 million steps per second on g400, with the same result.

- **Read the indexes that are built once.** `ScoreCalculator::prepare()` builds the neighbours of every vertex (`adjStart`, `adjVertex`, `adjWeight`, without self-loops) and the pair lists (`sameAsFirst*`, `sameAsSecond*`, `diff*`), described in [`domain.hpp`](../../../optimaru/max_cut/cpp/mc/model/domain.hpp). An index of your own belongs in `on_reset()`, which runs at the start and for the final score, not per move.
- **In `delta_cost()`, read the other vertices' sides from `problem.side`.** The engine reports changes one vertex at a time, also inside a swap. `cost()` must not do that: it reads only its members.
- **The moved vertex's own side is the new one.** `delta_cost()` is called after the change is written, so the vertex is already on the side it joins and no longer on the one it leaves.
- **Give every constraint that scores a delta, even a cheap one.** While one constraint with a weight has `cost()` alone, the engine copies the cached costs of every side a move touches, to restore them after a rejected move.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of a count, or add `1.0`.

## 5. Put it on the default path

Do this when every solve should use the constraint. `mc_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`. The comment above the struct and the Python spec say weight 0; change them with it.

**2. The term**, in `cpp/mc/score/calculation/score_calculator.cpp`. The raw costs are there since step 3. Include the header, read the weight off the component (`kUncutWeight`), add it to the first `static_assert` and its level to the second, and weigh the total in `scoreOf()`:

```cpp
    score.soft = static_cast<double>(kCutWeight * raw.cut - kImbalanceWeight * raw.imbalance -
                                     kUncutWeight * raw.uncutTotal());
```

**3. The checks that work out a score.** The walk of `mc_plugin_test` with the imbalance on subtracts `raw.uncutTotal()` too. The row in `verifyCatalog()` and in `test_constraint_info_reports_the_cpp_defaults` gets the weight 1, and `REFERENCE_DEFAULTS` gets `(False, 1.0)`.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `mc_test.cpp`, in `mc_plugin_test.cpp` (`verifyPartialAssemblies()`, `verifyOverrides()`, `verifyAssemblyBuilder()`) and in the Python tests.
- The table and counts in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings.
- The weight in the CP-SAT model, and then the published results of [`benchmarks/max-cut`](../../../benchmarks/max-cut) and `CHANGELOG.md`. Until the model has the same weight, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, on the g400 of step 1.

```python
import time

steps = 10_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    core = problem.to_core()
    config = max_cut.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.process_time()  # CPU time: one thread, so other work on the machine counts less
    max_cut.solve(core, config=config, constraints=picked)
    seconds = time.process_time() - start
    print(f"{label:14s} {steps / seconds / 1e6:5.2f} M steps/s  {core.score}")
```

Both lines must end on the same score: they make the same moves. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on g400 (400 vertices, 2,392 edges; optimaru 0.20.0, one thread of an Apple M4 Max, 10 million steps, median of five runs). With the example on, the solve makes other moves, so compare those rows loosely.

| Assembly | Million steps per second |
| --- | --- |
| default solve, six constraints | 6.84 |
| picks, `get_constraints()` (the six) | 6.69 |
| picks, the five with a weight and the example at weight 0 | 6.89 |
| picks, the five and the example of step 2 at weight 2 | 0.24 |
| picks, the five and the example with `delta_cost()` (step 4) at weight 2 | 5.20 |
| default solve, seven constraints (step 5) | 5.22 |

**What it buys**: compare the results at the same budget over several seeds, with and without the constraint.

```python
for seed in range(1, 6):
    config = max_cut.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = seed
    for picked in (others, picks):
        result = max_cut.solve(problem, config=config, constraints=picked)
        uncut = sum(max_cut.constraint_costs(result, picks)["uncut_edges_cost"]["costs"])
        print(seed, result.cut_weight, uncut)
```

Each line is the cut weight and the number of uncut edges. On g400 (0.20.0) the constraint left fewer edges uncut on all five seeds (737 to 766 without it, 705 to 726 with it), and the cut weight moved between 59 less and 20 more.

Against CP-SAT: `uv run max-cut-compare --seconds 10 --workers 8` in `benchmarks/max-cut/cpsat` ([README](../../../benchmarks/max-cut/README.md)). It uses the default constraints, so it measures a constraint after step 5.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/mc/score/constraint/<subject>_cost.hpp` | new | | `on_reset`, delta | weight |
| `cpp/mc/constraints.hpp` | include, `emplace` | | | |
| `_constraints/uncut_edges_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | the spec's text, counts |
| `cpp/mc/score/calculation/score_calculator.hpp`, `score_calculator.cpp` | | the field, the raw costs | | the weight, the term |
| `tests/max_cut/cpp/mc_fixtures.hpp` | | names, unit costs | | |
| `tests/max_cut/cpp/mc_plugin_test.cpp` | | case, names, catalog | | walk, row, expected scores |
| `tests/max_cut/cpp/mc_test.cpp` | | a case by hand | | expected scores |
| `tests/max_cut/test_constraint_specs.py` | | lists, cases | | row, expected scores |
| `tests/max_cut/reference_max_cut.py` | | the constraint, weight 0 | | weight |
| `docs/use-cases/max-cut/README.md`, `python.md` | | table row | | defaults |
| external-solver, `benchmarks/max-cut` | | the same constraint | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
