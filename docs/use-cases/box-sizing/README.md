# Box sizing

Which box sizes should a warehouse stock? From the parcels it shipped and a list of candidate boxes, pick the box each parcel ships in, so that few sizes are in use and little air is shipped. Original to optimaru.

A **parcel** is the packed size of one shipment and how many shipments had it. It fits a box when its sorted sides are each at most the box's sorted sides, so it may be turned any way. How the items lie inside the box is another problem.

## Usage

```python
from optimaru import box_sizing as bs
from optimaru.box_sizing.models import BoxModel, BoxSizingProblemModel, ParcelModel

problem = BoxSizingProblemModel(
    boxes=[                                                    # the candidates, inner sizes in mm
        BoxModel(id="S", length=200, width=150, height=100),
        BoxModel(id="M", length=300, width=200, height=150),
        BoxModel(id="L", length=400, width=300, height=200, max_weight=20_000),
        BoxModel(id="XL", length=600, width=400, height=400, max_weight=30_000),
    ],
    parcels=[                                                  # what was shipped, weights in g
        ParcelModel(id="P1", length=180, width=140, height=60, weight=400, quantity=320),
        ParcelModel(id="P2", length=150, width=280, height=120, weight=900, quantity=210),
        ParcelModel(id="P3", length=380, width=250, height=180, weight=4_500, quantity=45),
        ParcelModel(id="P4", length=550, width=350, height=300, weight=12_000, quantity=8),
    ],
    max_box_types=3,                                           # room on the shelf for three sizes
)
solved = bs.solve(problem, time_limit_seconds=2.0, random_seed=42)   # a new model; `problem` is unchanged
print(solved.score_hard, solved.box_types_used, solved.fill_ratio)   # 0 3 0.4191...
print({parcel.id: parcel.box for parcel in solved.parcels})          # {'P1': 'M', 'P2': 'M', 'P3': 'L', 'P4': 'XL'}
print({box.id: box.parcels for box in solved.boxes})                 # {'S': 0, 'M': 530, 'L': 45, 'XL': 8}
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). `bs.generate_demo_data()` builds an instance with 24 candidate sizes and 120 parcel sizes. [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per parcel: the `box` it ships in.

| Field | Meaning |
|---|---|
| box `length`, `width`, `height` | the inner size, 1 to 2,000,000 |
| box `max_weight` (none) | the heaviest parcel it carries, 0 to 10^12 |
| box `cost` (0) | what one box costs |
| box `required` (`False`) | already stocked and staying: it counts as in use even when it is empty |
| box `dim_divisor` (none) | for [shipping prices](#shipping-prices) |
| parcel `length`, `width`, `height`, `weight` (0) | the packed size and weight |
| parcel `quantity` (1) | shipments of that size; they all go in one box size |
| parcel `zone` (none) | which rate table prices it |
| parcel `box` (`null`) | the result, a box id. A plain solve ignores what you put here |
| `max_box_types` (none) | how many sizes may be in use, the required ones included |
| `rate_tables` (`[]`) | the shipping prices, one table per zone |
| `warm_start` (`False`) | start from the parcels' boxes ([below](#starting-from-an-existing-solution)) |

`ValueError` is raised for a parcel that fits no candidate box, by size or by weight, and for more required boxes than `max_box_types`.

The solved model reports:

| Field | Meaning |
|---|---|
| `box_types_used` | the sizes in use |
| `void_volume` | the air shipped: `quantity x (box volume - parcel volume)`, summed |
| `fill_ratio` | parcel volume / box volume, over all shipments |
| `board_area` | the board of all boxes shipped |
| `shipping_cost` | the price of all shipments; needs `rate_tables` |
| box `parcels` | the shipments in it |
| box `billed_weight` | what they bill; needs a `dim_divisor` or `rate_tables` |
| box `shipping_cost` | what they cost; needs `rate_tables` |

They are reported whatever the constraints weigh. A parcel larger than its box counts as filling it.

### Units

Lengths and weights are whole numbers in any unit; the examples use mm and g. The numbers must stay exact, so a solve refuses:

- summed quantities x the largest box volume of 2^53 (about 9 x 10^15) or more. In mm that is 9 million shipments in a box of 1 m³; use cm beyond that;
- summed quantities x the heaviest billed weight of 2^53 or more.

Use whole costs. A fractional `cost` next to a void of 10^12 can make `full_assert` report a difference that is only rounding.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `parcel_fit_cost` | `ParcelFitCost` | hard | 1 | per box: over its parcels, the length by which the parcel exceeds the box, summed over the three sorted sides |
| `box_weight_cost` | `BoxWeightCost` | hard | 1 | per box: over its parcels, the parcel's weight above the box's `max_weight` |
| `void_volume_cost` | `VoidVolumeCost` | soft | 1 | per box: over its parcels, `quantity x (box volume - parcel volume)` |
| `box_cost` | `BoxCost` | soft | 1 | per box: over its parcels, `quantity x` the box's `cost` |
| `board_area_cost` | `BoardAreaCost` | soft | 0 (opt-in) | per box: over its parcels, `quantity x 2 (lw + lh + wh)`: the board of the boxes shipped |
| `shipping_cost` | `ShippingCost` | soft | 0 (opt-in) | per box: over its parcels, `quantity x` the price of a shipment's billed weight in the rate table of its zone; 0 without rate tables |
| `box_type_limit_cost` | `BoxTypeLimitCost` | hard | 1 | the distinct boxes in use (the required ones included) above `max_box_types`: one number |
| `box_type_cost` | `BoxTypeCost` | soft | 0 (opt-in) | the distinct boxes in use (the required ones included): one number |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per box: parcels the reference plan shipped in it that are now in another box or none, 1 each whatever the quantity (see [Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- Every constraint is flippable (`level="hard"` / `level="soft"`) and none is a reward.
- The two hard per-box costs do not count the quantity. The weights of a box's parcels are not added up: each parcel is a shipment of its own.

The soft costs are added up, so a weight says how much air (volume) one unit of the other cost is worth:

| Pick | What its weight means, in mm |
|---|---|
| `BoxTypeCost(weight=2_000_000)` | one more size must save at least 2 litres of air. Works with or without `max_box_types` |
| `BoxCost(weight=...)` | the air one unit of `cost` is worth. At the default 1, a cost in money hardly counts next to mm³ |
| `BoardAreaCost(weight=50)` | a square metre of board costs as much as 50 litres of air |
| `ShippingCost(weight=...)` | the air one unit of money is worth |

```python
from optimaru.box_sizing.constraints import BoxCost, BoxTypeCost, get_constraints

picks = [
    BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec   # a size must save 2 litres
    for spec in get_constraints()
]
bs.solve(problem, time_limit_seconds=2.0, constraints=picks)
```

`exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the cost of each box, and the one count for `box_type_limit_cost` and `box_type_cost`.

## Shipping prices

Give the problem rate tables, and `shipping_cost` reports and prices what the parcels cost to send.

- **Billed weight**: the larger of the parcel's weight and the box's dimensional weight, `ceil(box volume / dim_divisor)`. In mm and g a divisor of 5000 is 1 kg per 5 litres.
- **Price**: the first break of the table whose `max_weight` covers the billed weight.
- **Zone**: a parcel's `zone` picks its table. A parcel without one uses the table without a zone.

```json
"rate_tables": [
  {"breaks": [{"max_weight": 2000, "price": 4.0}, {"max_weight": 5000, "price": 5.5},
              {"max_weight": 30000, "price": 11.0}]},
  {"zone": "remote", "breaks": [{"max_weight": 5000, "price": 9.0}, {"max_weight": 30000, "price": 18.0}]}
]
```

`ValueError` is raised for a repeated zone, breaks that are not ascending, a parcel whose zone has no table, and a billed weight above the last break. End each table with a break that covers the heaviest billed weight. These checks run even when `shipping_cost` weighs 0.

The problem of [Usage](#usage) with prices, and the shipping cost as the only objective:

```python
from optimaru.box_sizing.constraints import ShippingCost, get_constraints
from optimaru.box_sizing.models import RateBreakModel, RateTableModel

priced = problem.model_copy(deep=True)
for box in priced.boxes:
    box.dim_divisor = 5000                              # S bills at least 600 g, M 1,800, L 4,800, XL 19,200
priced.rate_tables = [RateTableModel(breaks=[
    RateBreakModel(max_weight=w, price=p) for w, p in [(1000, 4.0), (2000, 5.5), (5000, 7.0), (20_000, 12.0), (30_000, 15.0)]
])]
shipping_only = [                                       # what the parcels cost to send, nothing else
    ShippingCost(weight=1) if spec.name == "shipping_cost" else spec
    for spec in get_constraints()
    if spec.name not in ("void_volume_cost", "box_cost")
]
cheap = bs.solve(priced, time_limit_seconds=2.0, random_seed=42, constraints=shipping_only)
print({parcel.id: parcel.box for parcel in cheap.parcels})   # {'P1': 'S', 'P2': 'M', 'P3': 'XL', 'P4': 'XL'}
print(cheap.shipping_cost)                                   # 3071.0 (3326.0 for the plan of the least air)
print({box.id: box.billed_weight for box in cheap.boxes})    # {'S': 192000, 'M': 378000, 'L': 0, 'XL': 1017600}
```

The light `P1` bills 600 g in `S` and 1,800 g in `M`, so `S` takes a place on the shelf and `L` loses it.

## Search

- **Start**: a greedy choice of sizes. It opens the required boxes, then sizes until every parcel fits, then the size that saves the most, one at a time, up to `max_box_types`. `time_limit_seconds=0` returns this.
- **Moves**: the search changes the set of sizes in use, and puts every parcel in its cheapest open box in the same step. Moving one parcel at a time finds nothing.

| Setting | Default | What it does |
|---|---|---|
| `custom_moves.close_box` | on | closes one size; its parcels go to the cheapest size left |
| `custom_moves.open_box` | on | opens one size; not at `max_box_types` |
| `custom_moves.swap_box` | on | opens one size and closes another: the only way to another set at the limit |
| `custom_moves.share` | 1.0 | how often these moves are drawn instead of the engine's built-in ones |
| `acceptance.reheat` | on | after a stall, lets the search walk through solutions 0.5% to 8% worse. It never gives up feasibility |
| `perturbation.enabled` | off | ruin and recreate; it gained nothing here |

The start and the moves price a size by the weights you pick for `void_volume_cost`, `box_cost`, `board_area_cost`, `shipping_cost` and `box_type_cost`. They ignore a changed level, exponent or offset; the score does not.

The greedy start can need one size more than `max_box_types` when the candidates do not nest. The search then closes it.

### How good, how fast

On the 20 instances of the benchmark, one thread of an Apple M4 Max, 2026-11-28 (CP-SAT on 4 workers):

- **Against the exact optimum**: CP-SAT proves the optimum of the eight smallest (up to 300 parcel sizes). The search finds it on all eight, within 2 ms. The greedy start alone finds four, and ships up to 5% more air on the others.
- **Time**: 2 s gives the result of 30 s on 19 of the 20.
- **With board and shipping prices**: ahead of CP-SAT's 30 s result or equal to it on all 20.

| Air shipped above the search's result | Greedy start | CP-SAT, 30 s | Without the three moves (2 s) | Without `swap_box` (2 s) |
|---|---:|---:|---:|---:|
| 1,000 parcel sizes, 80 candidates, 8 sizes | +1.1% | +1.5% | +1.06% | +1.06% |
| 3,000 parcel sizes, 150 candidates, 10 sizes | +2.1% | +8.6% | +2.08% | +1.32% |
| 8,000 parcel sizes, 300 candidates, 12 sizes | +3.6% | +29.6% | +3.50% | +3.42% |

A step reads every parcel: 0.88 million steps per second on the demo instance, 127 thousand on 1,000 parcel sizes, 16 thousand on 8,000 (0.20.0). A weight on `shipping_cost` makes a step up to a third slower.

## Enterprise constraints

These 3 constraints belong to the optimaru Enterprise edition. `optimaru.box_sizing.constraints` declares them (`enterprise_constraints()` lists them), so you can pick them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level is the one they get with `level=None`, and indices are positions in the problem's lists. [Enterprise constraints](../../constraints.md#enterprise-constraints) has the rest.

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `allowed_box_cost` | hard | `allowed` | Parcels that ship in a box that is not among their allowed boxes, such as goods that need a reinforced or an insulated box. allowed lists (parcel, box) pairs, both positions in the problem's lists; a parcel with no pair may use any box. One unit of cost is one shipment (the parcel's quantity) in such a box; 0 means every parcel ships in a box it may use. |
| `min_box_fill_cost` | soft | `min_ratio` | For every parcel in a box, quantity x (min_ratio x box volume - parcel volume) when that is positive, so that nothing ships in a box that is mostly air. One unit of cost is one unit of volume missing in one shipment; 0 means every shipment fills min_ratio of its box at least. |
| `parcel_clearance_cost` | hard | `clearance`, `parcels` | For every listed parcel in a box, the length by which the box's sides fall short of the parcel's sides plus clearance, compared side by side from the shortest to the longest, so that fragile goods have room for cushioning. clearance is the room added to each of the three sides in total (both faces together). parcels lists positions in the problem's parcels; empty means every parcel. One unit of cost is one unit of length missing, counted once per parcel whatever its quantity; 0 means every listed parcel has clearance to spare on each side. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model ([the shared contract](../../solving.md#starting-from-an-existing-solution)). For example, last quarter's sizes with this quarter's parcels:

```python
restart = bs.with_initial_solution(problem, solved)        # sets warm_start on the copy
again = bs.solve(restart, time_limit_seconds=2.0, random_seed=43)
```

- Parcels are matched by id. The construction places the parcels the solution leaves out, with the solution's sizes already open.
- `ValueError`: an unknown or repeated parcel id, or a `box` that is not a candidate.

`recommend_placements` ranks the boxes for a parcel and `explain_placements` breaks the score down: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/box_sizing/cpp/bs/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the box of each parcel) |
| `model/pricing.hpp` | what a box costs a parcel, for the start and the moves |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases |
| `constraints.hpp` | makes the default set, `defaultConstraints()`, from these files |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished assignment built from nothing |
| `construct/construction.cpp` | the greedy start, `constructGreedy()`; it runs before the engine |
| `move/custom/` | one move per `*_move.hpp`, each with its switch in `custom_moves`, and the base `OpenSetMove` (`open_set.hpp`) |
| `accept/reheating_late_acceptance.hpp` | late acceptance with the reheating |
| `solver.cpp` | the engine setup |

**A new move** on the set of sizes is a new file in `move/custom/` and derives from `OpenSetMove`: read the solution with `census()`, change `planned_` and call `commit()`. Copy `open_box_move.hpp` for the rest. The build registers it, and `bs_plugin_test` checks its scores.

Build and test:

```sh
OPTIMARU_USE_CASES=box_sizing uv sync && uv run pytest -q tests/box_sizing
cmake -B build -DOPTIMARU_USE_CASES=box_sizing && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/box_sizing/bs_demo 2      # 2 s solve; prints the sizes to stock
```

## Benchmark

[`benchmarks/box-sizing`](../../../benchmarks/box-sizing/README.md) runs this use case and OR-Tools CP-SAT (8 workers) on the demo instance and 19 generated warehouses. After 30 s they tie on the 16 instances with up to 3,000 parcel sizes, and on one of the four with 8,000; the engine ships less air on the other three (2026-12-27).
