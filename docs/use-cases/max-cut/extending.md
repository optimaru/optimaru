# Max-cut: adding a constraint, step by step

Add a constraint to max-cut in six steps, from a change in Python to one that every solve uses by default.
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

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `uncutEdgesCost`: the number of edges a side keeps inside, whatever their weight. The cut weight values the heavy edges; this constraint counts every uncut edge the same.

## How a partition is scored

- The score is kept per **unit**. A unit is one side; its **members** are the vertices on it. A move flips one vertex or swaps two.
- Most constraints are a sum of one term per side. The imbalance and the cut are **global**: one number for the whole partition, from totals they keep themselves.
- Every solve searches on an **assembly**, one component per constraint (`cpp/mc/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/max_cut/cpp/mc/score/calculation/score_calculator.cpp), scores a finished partition with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/common.hpp) by what the constraint is:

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

// Off by default (weight 0). Uncut edges, whatever their weight. Per side: the edges between two
// different vertices on it. Parallel edges count once each, a self-loop never, nor an edge with an
// unassigned end.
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

**2. The Python spec**, `optimaru/max_cut/_constraints/uncut_edges_cost.py`:

```python
from ..._constraint import Constraint


class UncutEdgesCost(Constraint):
    """Edges with both ends on one side, whatever their weight. Default: soft, weight 0 (off)."""

    name = "uncut_edges_cost"
    label_en = "Uncut edges"
    label_ko = "잘리지 않은 간선"
    description_en = (
        "Per side, the number of edges between two different vertices of that side, whatever their weight. "
        "One unit of cost is one edge left inside a side; 0 means every edge is cut. "
        "Off by default (weight 0)."
    )
    description_ko = (
        "양 끝 정점이 같은 쪽에 있는 간선의 수입니다. 간선의 가중치는 반영하지 않고, "
        "정점 하나를 자신과 잇는 간선은 제외합니다. 간선 하나가 비용 1이며, 0이면 모든 간선이 잘린 상태입니다. "
        "기본 가중치가 0이라 가중치를 지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and costs a move nothing.

Build and use it:

```sh
export OPTIMARU_USE_CASES=max_cut
uv sync                                    # rebuilds optimaru.max_cut._core
```

The build also rewrites `optimaru/max_cut/_catalog.py`, which imports the class and makes its instance `uncut_edges_cost`. Commit that file with yours.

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

The engine calls `cost()` for a side whenever a vertex joins or leaves it. That is correct but slow, because the function reads every edge of the graph. Step 4 changes that.

## 3. Check it

**A test file of its own**, `tests/max_cut/test_uncut_edges_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""uncut_edges_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

from optimaru import max_cut
from optimaru.max_cut.constraints import UncutEdgesCost, get_constraints
from optimaru.max_cut.models import EdgeModel, MaxCutProblemModel

OTHERS = [spec for spec in get_constraints() if spec.name != "uncut_edges_cost"]


def graph(sides, edges=(("A", "B", 2), ("B", "C", 3), ("C", "D", 4))):
    """The path A - B - C - D unless told otherwise."""
    return MaxCutProblemModel(
        vertices=list("ABCD"),
        edges=[EdgeModel(source=a, target=b, weight=w) for a, b, w in edges],
        partition=dict(zip("ABCD", sides, strict=True)),
    )


@pytest.mark.parametrize(
    ("problem", "costs"),
    [
        (graph([0, 1, 1, 1]), [0, 2]),  # B-C and C-D on side 1
        (graph([1, 1, 0, 0]), [1, 1]),
        (graph([0, 1, 0, 1]), [0, 0]),  # every edge cut
        (graph([1, 1, 0, 0], [("A", "A", 5), ("A", "B", 1), ("B", "A", 2)]), [0, 2]),  # parallel edges, a self-loop
    ],
)
def test_the_cost_by_hand(problem, costs):
    assert max_cut.constraint_costs(problem)["uncut_edges_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    problem = graph([0, 1, 1, 1])  # the cut is 2
    assert max_cut.calculate_score(problem, get_constraints()) == (0, 2)
    assert max_cut.calculate_score(problem, [*OTHERS, UncutEdgesCost(weight=3)]) == (0, 2 - 3 * 2)


def test_a_solve_keeps_the_score_right():
    config = max_cut.SolverConfig()
    config.stop.step_limit = 5_000
    picks = [*OTHERS, UncutEdgesCost(weight=2)]
    solved = max_cut.solve(graph([0, 0, 0, 0]), config=config, constraints=picks, full_assert=True)
    assert (solved.score_hard, solved.score_soft) == (0, 9)  # every edge cut
```

```sh
uv run pytest -q tests/max_cut tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=max_cut && cmake --build build -j
ctest --test-dir build --output-on-failure        # mc_test and mc_plugin_test
```

The other tests find the new constraint by themselves. `mc_plugin_test` walks at random with every constraint at a weight and compares each side's cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `max_cut.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/max_cut/reference_max_cut.py`, after your pull request.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
max_cut.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong score would not show.

## 4. Make it cheaper per move

For every constraint, a move costs one call for the side a vertex leaves and one for the side it joins. What that call costs depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per vertex of the side | `McUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | one lookup | [`fixed_partition_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/fixed_partition_cost.hpp) |
| a sum over pairs or edges inside a side | the same, with `delta_cost()` over the vertex's list | the vertex's pairs or edges | this step |
| a function of the side's size | `McUnitConstraint` with `cost()` and a `delta_cost()` that compares the size with and without the vertex | two evaluations of the function | [`partition_size_bounds_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/partition_size_bounds_cost.hpp) |
| one number across both sides | `detail::MemberChangeConstraint`: keep your own totals in `on_member_changed()`, and a flip in one `on_member_moved()` when the leave and the join share a pass | what your update costs | [`cut_weight_cost.hpp`](../../../optimaru/max_cut/cpp/mc/score/constraint/cut_weight_cost.hpp) |

With `cost()` alone the engine recomputes the whole side on every change. `delta_cost()` returns what one vertex adds given the others: exactly `cost(with the vertex) - cost(without it)`, which `full_assert` checks ([the other functions](../../adding-a-cost.md#2-the-component)). Add to the component of step 2:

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

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `mc_test.cpp`, `mc_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off.
- The independent scorer, `tests/max_cut/reference_max_cut.py`, which the tests compare the default score with.
- The table in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/max-cut`](../../../benchmarks/max-cut) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Both lines must end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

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
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/max_cut/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/max-cut/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/max_cut/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/max-cut` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
