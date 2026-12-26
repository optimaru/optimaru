# Knapsack

Choose the items that maximize the total value while the selection fits the capacity: the 0/1 knapsack, with optional extra resources, mandatory and forbidden items, bounds per group of items and dependencies between items.

## Usage

```python
from optimaru import knapsack
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

problem = KnapsackProblemModel(
    capacity=10,
    items=[ItemModel(id="A", weight=6, value=9), ItemModel(id="B", weight=4, value=7),
           ItemModel(id="C", weight=5, value=8)],
)
solved = knapsack.solve(problem, time_limit_seconds=1.0, random_seed=42)
print(solved.score_hard, solved.score_soft)                              # 0 16.0
print([item.id for item in solved.items if item.selected], solved.total_value)   # ['A', 'B'] 16
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../README.md#one-way-to-solve). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per item: `selected`.

| Field | Meaning |
|---|---|
| `capacity` | the most the selected items may weigh |
| item `weight` (> 0), `value` (>= 0) | what an item weighs and is worth |
| `resource_capacities`, item `resource_usage` | further limits by name (volume, budget, ...) and what an item uses of each |
| `mandatory_items`, `forbidden_items` | ids that must, or must not, be selected; an id listed twice counts twice |
| `selection_groups` | groups of items with `min_selected` and `max_selected` (None = the group's size) |
| item `requires` | ids that must be selected if this item is |

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (one total; 0 = no violation) |
|---|---|---|---|---|
| `knapsack_capacity_cost` | `KnapsackCapacityCost` | hard | 1 | `max(0, selected weight - capacity)` |
| `resource_capacity_cost` | `ResourceCapacityCost` | hard | 1 | sum over declared resources of `max(0, selected usage - capacity)` (usage of an undeclared resource is ignored) |
| `mandatory_items_cost` | `MandatoryItemsCost` | hard | 1 | mandatory entries not selected |
| `forbidden_items_cost` | `ForbiddenItemsCost` | hard | 1 | forbidden entries selected |
| `selection_group_bounds_cost` | `SelectionGroupBoundsCost` | hard | 1 | per group `max(0, min_selected - n) + max(0, n - max_selected)`, `n` = selected members |
| `item_dependency_cost` | `ItemDependencyCost` | hard | 1 | `(item, required)` pairs with the item selected and the required item not (an item that requires itself never counts) |
| `selected_value_cost` | `SelectedValueCost` | soft | 1 | **reward**: `-(selected value)`, so the soft score is `+selected value` |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | items whose selection differs from the reference plan, counted per reference choice ([Replanning](../README.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. The six hard ones can be made soft with `level="soft"`. `selected_value_cost` is always soft, and there is no medium level: any other `level` raises `ValueError`.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../README.md#constraints-names-and-knobs). Here every constraint has one total, so the knobs shape that total: 3 missing mandatory items cost 9 with `exponent=2`. Hard contributions are rounded per constraint.

```python
from optimaru.knapsack.constraints import KnapsackCapacityCost, ResourceCapacityCost, SelectedValueCost

solved = knapsack.solve(problem, constraints=[
    KnapsackCapacityCost(),
    ResourceCapacityCost(),                         # the overflow
    ResourceCapacityCost(exponent=2, offset=10),    # + (overflow beyond 10 units)^2
    SelectedValueCost(),
])
```

## How it searches

- **Start**: a greedy selection by value per weight, looking at the capacity only.
- **Moves**: flip one item, swap a selected item for an unselected one, ruin and recreate, and `CoreRepackMove`.
- **`CoreRepackMove`** (`custom_moves.core_repack`, on by default) re-decides the items around the point where the greedy ran out of capacity. It solves that small knapsack exactly, by dynamic programming, so it finds exchanges of several items that flips and swaps cannot reach. It looks at the capacity only; the score judges the rest. When weights run into the hundreds of thousands its table grows too large and the move does not apply.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../README.md#starting-from-an-existing-solution)). `selected: false` is kept as a decision. Only items the solution leaves out are decided by the greedy.

```python
from optimaru.knapsack import with_initial_solution

again = knapsack.solve(with_initial_solution(problem, solved), time_limit_seconds=1.0)
```

`recommend_placements` and `explain_placements` say what selecting or dropping an item does to the score: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/knapsack/cpp/ks/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: `1` = selected, `0` = not, `-1` = undecided for a moment inside ruin and recreate) |
| `score/constraint/` | one component per constraint; `constraints.hpp` assembles the default set |
| `score/calculation/score_calculator.cpp` | the full recompute, the reference the components are checked against |
| `construct/construction.cpp` | the greedy; `tests/knapsack/reference_knapsack.py` holds the same rule, and tests compare them |
| `move/custom/moves.hpp` | `CoreRepackMove` |
| `solver.cpp` | the engine setup; register a move of your own in `registerMoves`. `custom_moves.share` is 0.001: the moves there cost much more than a flip |

Build and test:

```sh
OPTIMARU_USE_CASES=knapsack uv sync && uv run pytest -q tests/knapsack
cmake -B build -DOPTIMARU_USE_CASES=knapsack && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/knapsack/ks_demo 2      # the demo, a camping trip, explained per constraint
```

## Benchmark

[`benchmarks/knapsack`](../../../benchmarks/knapsack/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. In the latest run (30 s per solver, 20 instances) both reached the best score on all 20.
