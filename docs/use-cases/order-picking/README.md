# Order picking

Put order items on trolleys and find each trolley's walk through the warehouse: short walks, no trolley short of buckets, and orders split over as few trolleys as possible.

Derived from the Timefold Quickstarts `order-picking` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import order_picking as op
from optimaru.order_picking.models import LocationModel, OrderModel, OrderPickingRequest, ProductModel, TrolleyModel

def at(column, shelving_row, side, row):
    return LocationModel(column=column, shelving_row=shelving_row, side=side, row=row)

request = OrderPickingRequest(
    trolleys=[TrolleyModel(id=name, bucket_count=4, bucket_capacity=48000, location=at("A", 1, "LEFT", 0))
              for name in ("T1", "T2")],
    orders=[
        OrderModel(id="order1", items=[ProductModel(id="milk", volume=1232, location=at("D", 1, "RIGHT", 4)),
                                       ProductModel(id="rice", volume=1500, location=at("B", 2, "LEFT", 7))]),
        OrderModel(id="order2", items=[ProductModel(id="soap", volume=900, location=at("E", 3, "RIGHT", 2))]),
    ],
)
solution = op.solve(request, time_limit_seconds=2, random_seed=0)       # an OrderPickingResponse
print(solution.score, solution.total_distance)
print({trolley: [stop.pick_task_id for stop in stops] for trolley, stops in solution.routes.items()})
```

`op.generate_demo_data()` builds a demo warehouse to try. The keywords of `solve` are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides, for each trolley, which items it picks and in which order. Every item gets a trolley. A trolley that has too few buckets is a hard cost, not a refused item.

| Field | Meaning |
|---|---|
| trolley `id`, `bucket_count` (>= 0), `bucket_capacity` (> 0, cm3) | its buckets. Two orders never share a bucket |
| trolley `location` | where its walk starts and ends |
| order `id`, `items` (at least one) | the items to pick |
| item `id`, `volume` (> 0, cm3), `location`, `name` (None) | one indivisible product |
| `warehouse`, or `locations` and `distances` | the layout, below; without either, the default grid |

One item is one **pick task**, with the id `<order id>-<item position>`. Trolley ids and order ids must be unique.

## Warehouse layout

A request uses one of two kinds of layout. Mixing them is refused with a message.

**A grid of shelvings.** `warehouse` sizes it:

| `warehouse` field | Default | Range | Meaning |
| --- | --- | --- | --- |
| `column_count` | 5 | 1..18278 | shelving columns, `A`..`E` by default |
| `shelving_row_count` | 3 | 1..10000 | shelving rows, from 1 |
| `shelving_width` | 2 | 1..1000 | meters between the two sides of a shelving |
| `shelving_height` | 10 | 1..1000 | meters along a side; a side has the rows `0`..`shelving_height` |
| `shelving_padding` | 3 | 1..1000 | meters of corridor between neighboring shelvings, both ways |

A location is a shelving (`column`, `shelving_row`), its `side` (`LEFT` or `RIGHT`) and a `row` along that side, in meters from the shelving's top edge. Columns are letters as in a spreadsheet: `A`..`Z`, then `AA`, ... up to `ZZZ`. A location outside the grid is refused.

```python
from optimaru.order_picking.models import (
    LocationModel, OrderModel, OrderPickingRequest, ProductModel, TrolleyModel, WarehouseModel, solve_request,
)

request = OrderPickingRequest(
    time_limit_seconds=2,
    warehouse=WarehouseModel(column_count=30, shelving_row_count=4, shelving_height=20),
    trolleys=[TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000,
                           location=LocationModel(column="A", shelving_row=1, side="LEFT", row=0))],
    orders=[OrderModel(id="order1", items=[
        ProductModel(id="p0", volume=1232, location=LocationModel(column="AB", shelving_row=4, side="RIGHT", row=17)),
    ])],
)
```

**Named locations with a distance table.** For any other building, `locations` lists the ids of its places and `distances` the walk between them. The `location` of a trolley or an item is then one of the ids.

```python
request = OrderPickingRequest(
    time_limit_seconds=2,
    locations=["dock", "aisle-1", "aisle-2"],
    distances={"dock": {"aisle-1": 12, "aisle-2": 20}, "aisle-1": {"aisle-2": 9}},
    trolleys=[TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000, location="dock")],
    orders=[OrderModel(id="order1", items=[ProductModel(id="p0", volume=1232, location="aisle-2")])],
)
```

- Distances are whole meters, 0..1000000, as `{from id: {to id: meters}}`.
- A pair given one way only is as long the other way. Give both ways for a one-way aisle.
- Every pair of `locations` needs a distance, also the places nothing is at. Nothing is derived through a third location.
- A location is 0 from itself. An id that is not in `locations` is refused.
- At most 2,048 `locations`. The table grows with their square (2,048 are a body of about 34 MB), so list only the places this request uses. `op.Warehouse.from_distances` takes a matrix of up to 4,096 ([python.md](python.md#layouts)).
- `order_split_by_trolley_cost` prices one more trolley on an order at 1000 of these distance units.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per trolley (0 = no violation) |
|---|---|---|---|---|
| `trolley_capacity_cost` | `TrolleyCapacityCost` | hard | 1 | buckets short: `max(0, sum over its orders of ceil(order volume / bucket capacity) - bucket count)` |
| `distance_from_previous_pick_task_cost` | `DistanceFromPreviousPickTaskCost` | soft | 1 | meters start -> first pick -> ... -> last pick |
| `distance_from_last_pick_task_to_path_origin_cost` | `DistanceFromLastPickTaskToPathOriginCost` | soft | 1 | meters from the last pick back to the start; 0 for an empty trolley |
| `order_split_by_trolley_cost` | `OrderSplitByTrolleyCost` | soft | 1000 | orders with a pick on the trolley. **Not** 0 for an unsplit order: the least possible total is the number of orders |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | pick tasks the reference plan put on the trolley that are now on another trolley or unassigned, plus `predecessor_weight` per pick task whose predecessor changed ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard or soft (`level=`). There is no medium level: `level="medium"` raises `ValueError`. None is a reward.

Weights, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here the knobs shape each trolley's cost. With `clip=False` an empty trolley counts too.

```python
from optimaru.order_picking.constraints import DistanceFromPreviousPickTaskCost, get_constraints

solution = op.solve(request, time_limit_seconds=2, constraints=[
    *get_constraints(),                                                     # the defaults, as they are
    DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),   # + 0.1 x (meters beyond 100)^2
])
```

## How it searches

- **Start**: each item goes where it adds the least cost, one after the other. An initial solution is kept, and only the rest is placed.
- **Moves**: relocate an item, swap two, reverse a stretch (2-opt), move a short segment (Or-opt), swap the tails of two routes, and `OrderConsolidateMove`. Half of the partners are drawn from the 24 nearest items.
- **`OrderConsolidateMove`** (`custom_moves.order_consolidate`, on by default) gathers a split order onto one trolley, and moves or swaps whole orders once none is split. It needs at least one of the default constraints in your picks.
- **When it stalls**: after 50,000 steps without progress (`perturbation.unimproved_steps`; the wait doubles from one time to the next, [up to a limit](../../how-it-solves.md#4-search-stalled)), a large part of the plan is taken out and placed again.

## Enterprise constraints

These 13 constraints belong to the optimaru Enterprise edition. You can name them here, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level below is the one with `level=None`. Indices are positions in the problem's lists. More: [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `max_orders_per_trolley_cost` | hard | `value` | Orders a trolley picks for beyond value, such as the slots of a sorting wall. One unit of cost is one order too many; 0 means no trolley holds more than value orders. |
| `max_picks_per_trolley_cost` | hard | `value` | Pick tasks a trolley does beyond value, the most lines one tour should hold. One unit of cost is one pick task too many; 0 means no trolley does more than value pick tasks. |
| `max_trolley_distance_cost` | hard | `max_distance` | Distance a trolley's path runs beyond max_distance, the most one picker should walk in one tour. One unit of cost is one unit of distance over; 0 means every path is within the limit. |
| `max_trolley_duration_cost` | hard | `max_seconds`, `speed`, `handling_seconds` | Seconds a trolley's tour takes beyond max_seconds. The tour takes its path length (out from the parking spot, through its picks and back) divided by speed (distance per second), plus handling_seconds per pick task. One unit of cost is one second over; 0 means every tour is within the limit, or no limit is set. |
| `min_trolley_load_cost` | soft | `min_picks` | Pick tasks a trolley that picks anything falls short of min_picks, so that no tour is started for a handful of lines. A trolley without picks is never counted. One unit of cost is one missing pick task; 0 means every used trolley does at least min_picks pick tasks. |
| `order_completion_time_cost` | soft | `orders`, `speed`, `handling_seconds` | The seconds until each order is complete, summed over the orders (orders lists them; left unset, every order). An order is complete when the last of the trolleys that pick for it is back at its parking spot; a tour takes its path length divided by speed (distance per second) plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of cost is one second of one order; lower means orders are ready sooner. |
| `order_deadline_cost` | soft | `due_seconds`, `start_seconds`, `speed`, `handling_seconds` | For every order in due_seconds, the seconds by which it is complete after its due time. An order is complete when the last of the trolleys that pick for it is back at its parking spot; a trolley leaves at start_seconds and its tour takes its path length divided by speed (distance per second) plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of cost is one second late; 0 means every listed order is complete by its due time. |
| `pick_precedence_cost` | soft | `ranks` | Pick tasks on a trolley that are followed, later on the same trolley, by a task of a higher rank, so that heavy or sturdy goods go in first and light or crushable goods on top. ranks gives each pick task's rank (higher = earlier); a task without a rank is never counted. One unit of cost is one pick task picked too early; 0 means every trolley picks in descending rank. |
| `pick_zone_cost` | hard | `task_zones`, `trolley_zones` | Pick tasks done by a trolley whose zones do not include the task's zone, for pickers who may enter only some areas (cold store, high-value cage). A task without a zone, or a trolley without zones, is never counted. One unit of cost is one such pick; 0 means every trolley stays in its zones. |
| `priority_order_cost` | soft | `priorities` | For every order in priorities, the distance its trolley travels from the start of its path to the order's last pick, times the order's priority, so that urgent orders are completed early in a wave. One unit of cost is one weighted unit of distance; 0 means no priority order is listed. |
| `trolley_mixing_cost` | hard | `order_labels`, `max_distinct` | Distinct labels among the orders a trolley picks for, beyond max_distinct. order_labels gives each order one label, such as its carrier, its route or its shipping date; an order without a label is never counted. One unit of cost is one label too many on one trolley; 0 means no trolley mixes more than max_distinct kinds of order. |
| `trolley_weight_cost` | hard | `weights`, `max_weight`, `per_trolley` | Weight of the pick tasks on a trolley beyond its limit: max_weight, or the trolley's own entry in per_trolley. weights gives each pick task's weight; a task without an entry weighs nothing, and a trolley without a limit is never counted. One unit of cost is one unit of weight over; 0 means every trolley carries no more than it may. |
| `trolley_workload_balance_cost` | soft | none | The gap between the longest and the shortest path of the trolleys that pick anything, so that every picker walks about as far. One unit of cost is one unit of distance; 0 means every used trolley travels as far. |

## Starting from an existing solution

`with_initial_solution(request, solution)` starts the search from a response or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.order_picking.models import solve_request, with_initial_solution

better = solve_request(with_initial_solution(request, solution))
```

- It returns a new request whose trolleys carry `initial_route`, a list of pick task ids. You can also write it yourself.
- Items in no route are placed by the construction. A trolley the solution leaves out starts empty.
- An unknown id or an item routed twice raises `ValueError`.
- Keep the order of each order's `items`: an item that moved gets another pick task id.

To replan with few changes, pick `DisruptionCost(reference=solution)` next to the other constraints. `disruption(request, new_solution, solution)` counts the items that left their trolley: [Replanning](../../solving.md#replanning-with-minimal-disruption).

`recommend_placements` and `explain_placements` say where an item would fit best and what each one costs. They take the compiled problem, `request.to_core()`: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/order_picking/cpp/op/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem, `Warehouse`, `calculateDistance(warehouse, start, end)` and the `optimaru::SolutionTraits` (**sequence** shape: a trolley's `pickTaskIndices` is the decision) |
| `model/layout.hpp` | `makeGridWarehouse` and `makeNamedWarehouse`, which check their numbers; `checkLayout`; `ActiveDistances`, the distance table a solve reads (on a grid up to 2,048 distinct locations; beyond that distances are computed) |
| `model/demo_data.cpp` | the demo warehouse (seed 37: 37 products, 8 orders, 5 trolleys of 4 buckets of 48,000 cm3) |
| `score/constraint/` | one component per constraint. `trolley_loads.hpp` holds `TrolleyLoads`, the walk and the orders of every trolley, which the default ones read together |
| `constraints.hpp` | `defaultConstraints()`: the default set, made from these files, which is also the `constraint_info()` catalog |
| `score/calculation/score_calculator.cpp` | the score of a finished plan built from nothing, and the derived fields of a pick task |
| `move/custom/` | one move per file, each with its switch in `custom_moves`. Copy `order_consolidate_move.hpp` for a move of your own: the build registers it, and `op_plugin_test` checks its scores |
| `solver.cpp` | the engine setup. To place items in another order than their index, set `engineConfig.construction.difficulty` in `buildEngineConfig` |

`Solver::solve(solution, calculator)` solves with an assembly of your own. It runs one start: `parallel_solver_count` does not apply.

Build and test:

```sh
OPTIMARU_USE_CASES=order_picking uv sync && uv run pytest -q tests/order_picking
cmake -B build -DOPTIMARU_USE_CASES=order_picking && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/order_picking/op_demo      # the demo warehouse, 10 s
```

## Benchmark

[`benchmarks/order-picking`](../../../benchmarks/order-picking/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. In the run of 2026-12-27 (30 s per solver, 20 instances of 10 to 235 picks) it was better on 11, equal on 8 and worse on 1. All are in the default grid, the only layout the CP-SAT model knows.
