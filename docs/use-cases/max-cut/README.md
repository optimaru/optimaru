# Max-cut

Split the vertices of a graph into two sides, so that the edges between the sides weigh as much as possible. Vertices can be fixed to a side, pairs can be kept together or apart, and the size of the sides can be bounded.

## Usage

```python
from optimaru import max_cut
from optimaru.max_cut.models import EdgeModel, MaxCutProblemModel

problem = MaxCutProblemModel(
    vertices=["A", "B", "C"],
    edges=[EdgeModel(source="A", target="B", weight=2), EdgeModel(source="B", target="C", weight=3),
           EdgeModel(source="A", target="C", weight=4)],
)
result = max_cut.solve(problem, time_limit_seconds=1.0, random_seed=42)   # a new, solved model
print(result.partition, result.cut_weight)                                # cut weight 7
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per vertex: its side, 0 or 1. The answer is `partition`, a side per vertex id.

| Field | Meaning |
|---|---|
| `vertices` | the vertex ids |
| `edges` | `source`, `target` and `weight` (1), a whole number of 0 or more. The direction does not matter, parallel edges add up, and an edge from a vertex to itself is never cut |
| `fixed_partition` ({}) | side per vertex id. These vertices are pinned: the solver never moves them |
| `same_partition_pairs` ([]) | `first` and `second` belong on one side |
| `different_partition_pairs` ([]) | `first` and `second` belong on different sides |
| `min_partition_size`, `max_partition_size` (none) | bounds on the number of vertices of **each** side, both inclusive |

A pair listed twice counts twice. A solved model also has `cut_weight`, `score_hard` and `score_soft`. These raise `ValueError`:

- a repeated or unknown vertex id, or a side other than 0 and 1;
- a negative edge weight;
- a minimum size above the maximum, or a maximum above the number of vertices;
- scoring a `partition` that leaves a vertex out. `solve` fills it in.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `fixed_partition_cost` | `FixedPartitionCost` | hard | 1 | per side: fixed vertices on that side that belong on the other one |
| `same_partition_pairs_cost` | `SamePartitionPairsCost` | hard | 1 | per side: same-side pairs split, each charged to its first vertex's side |
| `different_partition_pairs_cost` | `DifferentPartitionPairsCost` | hard | 1 | per side: different-side pairs with both vertices on that side |
| `partition_size_bounds_cost` | `PartitionSizeBoundsCost` | hard | 1 | per side: `max(0, min - n) + max(0, n - max)`, `n` = the side's size |
| `partition_imbalance_cost` | `PartitionImbalanceCost` | soft | **0** (off) | one total: `abs(n0 - n1)` |
| `cut_weight_cost` | `CutWeightCost` | soft | 1 | **reward**, one total: `-(cut weight)`, always <= 0, so the soft score is `+cut weight` |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per side: vertices the reference plan put there that are now on the other side ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `partition_imbalance_cost` and `disruption_cost`. Any of them can be hard or soft, except `cut_weight_cost`: it is a reward and always soft, so `level="hard"` raises `ValueError`. There is no medium level.

`disruption_cost` compares the sides as they are. The same cut with its sides swapped moves every vertex.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each side, or the one total of the imbalance and the cut:

```python
from optimaru.max_cut.constraints import PartitionImbalanceCost, get_constraints

result = max_cut.solve(problem, time_limit_seconds=1.0, constraints=[
    *get_constraints(),
    PartitionImbalanceCost(weight=1),                          # |n0 - n1|
    PartitionImbalanceCost(weight=5, exponent=2, offset=2),    # + 5 x (imbalance beyond 2)^2
])
```

- The exponent applies per side, not per vertex: three fixed vertices off their side cost 3^2 = 9 at `exponent=2`.
- Hard costs are rounded per side, and `clip=False` with an offset is refused on a hard constraint.
- On `cut_weight_cost`, `offset=5` rewards only the cut beyond 5. With `clip=False` it adds 5 to the reward instead.

## How it searches

- **Start**: the vertices go to side 0 and side 1 in turn; a fixed vertex goes to its side.
- **Moves**: flip a vertex (`moves.change_weight`, 0.8), swap two of different sides (`moves.swap_weight`, 0.2), ruin and recreate. There is no move of its own.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 8 x the number of vertices, between 400 and 3,200. The search runs [in stages](../../solving.md#late-acceptance-in-stages), and this is the first stage's.

**Exact sizes.** When `min_partition_size` equals `max_partition_size`, the search only swaps, whatever the settings say, so the sides keep the sizes of the start. If fixed vertices give the start the wrong sizes, the result stays infeasible even when a feasible partition exists. Start from a partition of the right sizes instead, with `with_initial_solution`.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). A vertex the solution leaves out takes its side of the usual start. A side that contradicts `fixed_partition` raises `ValueError`. With exact sizes the solution's sizes are kept, right or wrong.

```python
from optimaru.max_cut import with_initial_solution

warm = max_cut.solve(with_initial_solution(problem, result), time_limit_seconds=1.0)
```

`recommend_placements` scores a vertex on each side, and `explain_placements` breaks a score down by vertex: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/max_cut/cpp/mc/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: a side per vertex) |
| `score/constraint/` | one component per constraint, and their bases in `common.hpp` |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the score of a finished partition built from nothing, and `prepare()`, which builds the lists of neighbours and pairs |
| `move/custom/` | not there yet: a move of your own goes here, one per file `<subject>_move.hpp`. The build registers it and gives it a switch in `custom_moves` ([Adding a move](../../adding-a-move.md)) |
| `solver.cpp` | the start (`construct()`; tests compare it with a Python reference) and the engine setup |

With exact sizes a move must keep the sizes of the sides. Its `from(context)` can read the problem, and returns null where the move should stay out.

Build and test:

```sh
OPTIMARU_USE_CASES=max_cut uv sync && uv run pytest -q tests/max_cut
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=max_cut && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

`./build/max_cut/mc_demo 2` solves a small demo for 2 seconds and prints each constraint's cost.

## Benchmark

[`benchmarks/max-cut`](../../../benchmarks/max-cut/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 9, CP-SAT on 1, and 10 were ties.
