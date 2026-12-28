# Bin packing

Pack items into as few identical bins as possible: one-dimensional bin packing, with optional colours that must not share a bin and pairs of items to keep apart.

## Usage

```python
from optimaru import bin_packing as bp

problem = bp.BinPackingProblem(
    10,
    [bp.Item("A", 8, color="red"), bp.Item("B", 7), bp.Item("C", 3, color="red"), bp.Item("D", 2)],
    conflicts=[("A", "D")],
)
bp.solve(problem, time_limit_seconds=1.0, random_seed=42)       # solved in place
print(problem.score, problem.bins_used())                       # 0hard/-3soft 3
print(problem.assignment(), problem.bin_loads())
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../README.md#one-way-to-solve). [python.md](python.md) has the rest of the Python API, with JSON models.

## Model

The solver decides one thing per item: `bin`, a position from 0. There are as many bins as items, all alike.

| Field | Meaning |
|---|---|
| `bin_capacity` (> 0) | the most a bin may hold |
| item `id`, `weight` (> 0) | whole units; all weights together at most 2^53 |
| item `color` (None) | two items of one colour should not share a bin |
| item `bin` (-1) | the result; -1 = not packed. A plain solve ignores what you put here |
| `conflicts` | pairs of item ids that should not share a bin; a pair listed twice counts twice |
| `warm_start` (False) | start from the items' bins ([below](#starting-from-an-existing-solution)); every solve clears it |

- `ValueError` is raised for a capacity or weight that is not positive, a repeated id, a conflict with an unknown item or with itself, and a bin outside -1 to items - 1.
- **After a search the bins are renumbered** 0, 1, 2, ... in the order the items first use them, so `bin_loads` has no gaps. They keep their numbers after a [warm start](#starting-from-an-existing-solution), and when a constraint compares the numbers (`disruption_cost`, `allowed_bin_cost`, `bin_price_cost`).

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `bin_capacity_cost` | `BinCapacityCost` | hard | 1 | per bin: `max(0, load - bin_capacity)` |
| `color_conflict_cost` | `ColorConflictCost` | hard | 1 | per bin: every item beyond the first of its colour (`sum over colours of max(0, n_c - 1)`) |
| `item_conflict_cost` | `ItemConflictCost` | hard | 1 | per bin: the listed conflict pairs with both items in it |
| `load_balance_cost` | `LoadBalanceCost` | soft | 0 (opt-in) | per bin in use: how far its load is below the even share, `max(0, share - load)`; the share is the total weight divided by the fewest bins that could hold it, rounded down |
| `used_bins_cost` | `UsedBinsCost` | soft | 1 | one total: the number of bins holding at least one item |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per bin: items the reference plan packed there that are now in another bin or unpacked ([Replanning](../README.md#replanning-with-minimal-disruption)) |

- All are on by default except `disruption_cost`, and `load_balance_cost` is in the default set at weight 0: it scores nothing until you give it a weight. None is a reward.
- Each can be `level="hard"` or `level="soft"`. There is no medium level: `level="medium"` raises `ValueError`.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../README.md#constraints-names-and-knobs). They shape the cost of each bin, and the bin count for `used_bins_cost`. With `clip=False` and an offset, an empty bin counts too.

```python
from optimaru.bin_packing.constraints import UsedBinsCost, get_constraints

bp.solve(problem, time_limit_seconds=1.0, constraints=[
    *get_constraints(),                    # the defaults
    UsedBinsCost(weight=100, offset=10),   # + 100 per bin beyond the tenth
])
```

## Search

- **Start**: best fit, the heaviest items first.
- **Moves**: give one item another bin, swap two, ruin and recreate, and the moves below. They change several items at once, because a bin stops costing only when its last item leaves.

| Setting | Default | What the move does |
|---|---|---|
| `custom_moves.empty_bin` | on | empties one light bin into the other bins. It checks the capacity only |
| `custom_moves.repack` | on | empties one light bin and up to `repack_partner_bins` (2) others, and packs their items again without a capacity, colour or conflict violation |
| `custom_moves.trade` | on | trades up to two items of one bin for up to two of another, so that the fuller bin gets fuller. It checks the capacity only |

- `custom_moves.empty_bin_candidates` (3) is how many of the lightest bins count as light.
- **`acceptance.fill_tie_break`** (on) is for steps that keep the number of bins. One that lowers the sum of the squared bin loads is taken only one time in eight. Otherwise the small moves undo what the trades gain. The score does not change.

Leave all of them on. On 24 of Falkenauer's instances (two seeds, 10 s, 2026-11-12) all 48 runs ended on the capacity bound; without the trades 40 of 48 did not, and without the tie-break 7 did not. With colours or conflicts, repack and trade save one to three bins.

## Enterprise constraints

These 9 constraints belong to the optimaru Enterprise edition. `optimaru.bin_packing.constraints` declares them (`enterprise_constraints()` lists them), so you can pick them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level is the one they get with `level=None`, and indices are positions in the problem's lists. [Enterprise constraints](../README.md#enterprise-constraints) has the rest.

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `bin_load_balance_cost` | soft | none | The gap between the heaviest and the lightest used bin, so that the load is shared evenly (pallets, trucks, machines). One unit of cost is one unit of weight; 0 means every used bin carries as much. |
| `item_group_split_cost` | soft | `groups` | For every group in groups (items sharing a label, such as one customer's order), the number of bins beyond one that hold its items. One unit of cost is one extra bin; 0 means every group is in one bin. |
| `max_items_per_bin_cost` | hard | `value` | Items a bin holds beyond value, such as slots or handling limits. One unit of cost is one item too many; 0 means no bin holds more than value items. |
| `bin_extra_capacity_cost` | hard | `amounts`, `limit`, `per_bin` | The sum of a second measure of a bin's items (volume, pieces, the weight of one ingredient) beyond the bin's limit: limit, or the bin's own entry in per_bin. amounts gives each item's amount; an item without an entry adds nothing, and a bin without a limit is never counted. Pick it once per extra measure. One unit of cost is one unit of that measure over; 0 means every bin is within its limit. |
| `max_distinct_classes_per_bin_cost` | hard | `classes`, `value` | Distinct classes among a bin's items beyond value. classes gives each item one class label, such as its product, its order or its department; an item without a class is never counted. One unit of cost is one class too many in one bin; 0 means no bin holds more than value classes. |
| `ship_alone_cost` | hard | `items` | For every item in items that is in a bin, the other items in that bin, for goods that must have a bin to themselves. Two listed items in one bin count each other. One unit of cost is one item sharing a bin with a listed item; 0 means every listed item is alone in its bin. |
| `allowed_bin_cost` | hard | `allowed` | Items placed in a bin that is not among their allowed bins. allowed lists (item, bin) pairs, the bin being its position among the bins (0 is the first); an item with no pair may go in any bin. One unit of cost is one such item; 0 means every item is in a bin it may use. |
| `bin_price_cost` | soft | `prices`, `price` | The price of every bin that holds an item: the bin's entry in prices, or price for a bin without one, the bin being its position among the bins (0 is the first). One unit of cost is one unit of price; 0 means only free bins are in use. |
| `min_bin_fill_cost` | soft | `min_ratio` | For every bin that holds an item, the weight its load falls short of min_ratio times the bin capacity, so that no bin ships mostly empty. An empty bin is never counted. One unit of cost is one unit of weight missing; 0 means every used bin is filled to min_ratio at least. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` takes JSON models and starts the search from a solved one ([the shared contract](../README.md#starting-from-an-existing-solution)):

```python
from optimaru.bin_packing import with_initial_solution
from optimaru.bin_packing.models import BinPackingProblemModel

solved = BinPackingProblemModel.from_core(problem)
again = bp.solve(with_initial_solution(solved, solved), time_limit_seconds=1.0, random_seed=42)
print(again.bins_used, again.bin_loads)
```

- Items are matched by id. The construction packs only the items the solution leaves out.
- With `time_limit_seconds=0` a complete solution comes back unchanged, gaps between the bins included.
- `ValueError`: an unknown or repeated id, or a bin outside the item count.
- A search from an existing solution keeps its bin numbers, so a bin it empties below the highest one in use stays in `bin_loads` with 0, and `disruption` counts only the items that changed bins.

`recommend_placements` ranks the bins for an item and `explain_placements` breaks the score down: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/bin_packing/cpp/bp/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the bin of each item) |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases |
| `constraints.hpp` | the default set, `defaultConstraints()` |
| `score/calculation/score_calculator.cpp` | the input checks, and the full recompute the components are checked against |
| `construct/construction.cpp` | best fit, heaviest first; parallel start *i* > 0 shuffles items of equal weight |
| `move/custom/` | `EmptyBinMove`, `RepackMove` and `TradeMove`; copy one for a move of your own |
| `accept/fill_late_acceptance.hpp` | late acceptance with the fill tie-break |
| `solver.cpp` | the engine setup; register a move in `registerMoves`, and give it a walk in `bp_test` |

`tests/bin_packing/reference_bin_packing.py` is an independent scorer and construction in Python; tests compare both with the C++ ones.

Build and test:

```sh
OPTIMARU_USE_CASES=bin_packing uv sync && uv run pytest -q tests/bin_packing
cmake -B build -DOPTIMARU_USE_CASES=bin_packing && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/bin_packing/bp_demo 2     # 20 items with colours and conflicts, 2 s; checks hard 0
```

## Benchmark

[`benchmarks/bin-packing`](../../../benchmarks/bin-packing/README.md) runs this use case and OR-Tools CP-SAT on Falkenauer's public instances. The engine reached the best known bin count or one bin less on all 24 sampled instances (30 s), and on all 160 in 10 s (2026-12-27).
