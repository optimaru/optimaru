# Order picking

Derived from the Timefold Quickstarts `order-picking` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

Domain model, constraints and API details: [`python.md`](python.md) and [`optimaru/order_picking/cpp/`](cpp.md).

## Usage

```sh
OPTIMARU_USE_CASES=order_picking uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/order_picking
```

```python
from optimaru import order_picking as op

solution = op.generate_demo_data()
solution = op.solve(solution, time_limit_seconds=5.0, random_seed=0)
print(solution.score)
```

`solve` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`order_picking.SolverConfig`) and `constraints` (see below). The C++ side builds and tests with:

```sh
cmake -B build -DOPTIMARU_USE_CASES=order_picking && cmake --build build -j
ctest --test-dir build
```

## Warehouse layout

The layout is input. A request, or a compiled solution, uses one of two kinds; without
either it has the default grid, and solves as it did before the layout was input.

**A grid of shelvings.** Columns `A`, `B`, ... by shelving rows `1`, `2`, ...; a location is a
shelving, its `LEFT` or `RIGHT` side and a row along that side, in meters from the shelving's
top edge. `warehouse` on the request sizes it:

| `warehouse` field | Default | Range | Meaning |
| --- | --- | --- | --- |
| `column_count` | 5 | 1..18278 | shelving columns, `A`..`E` by default |
| `shelving_row_count` | 3 | 1..10000 | shelving rows, from 1 |
| `shelving_width` | 2 | 1..1000 | meters between the two sides of a shelving |
| `shelving_height` | 10 | 1..1000 | meters along a side; a side has the rows `0`..`shelving_height` |
| `shelving_padding` | 3 | 1..1000 | meters of corridor between neighboring shelvings, both ways |

A location's `column` is written in letters as a spreadsheet writes its columns: `A`..`Z`, then
`AA`, `AB`, ... up to `ZZZ`. A location outside the grid is refused, naming the trolley or the
order item.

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

**Named locations with a distance table.** For a building that is not such a grid, `locations`
lists the ids of its places (at most 2048) and `distances` the walk between them, `{from id: {to id: meters}}`
in whole meters (0..1000000). The `location` of a trolley or an order item is then one of the
ids, and the response's stops name them the same way.

```python
request = OrderPickingRequest(
    time_limit_seconds=2,
    locations=["dock", "aisle-1", "aisle-2"],
    distances={"dock": {"aisle-1": 12, "aisle-2": 20}, "aisle-1": {"aisle-2": 9}},
    trolleys=[TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000, location="dock")],
    orders=[OrderModel(id="order1", items=[ProductModel(id="p0", volume=1232, location="aisle-2")])],
)
```

- A location is 0 meters from itself (a distance given for it must be 0).
- The table may be asymmetric (a one-way aisle): `distances["a"]["b"]` and `distances["b"]["a"]`
  are read separately when both are given.
- A pair given one way only is as long the other way, so a symmetric table needs each pair once.
- A pair of `locations` given neither way is refused: the table has to say how far every
  location is from every other one, also those no trolley or item is at. Nothing is derived by
  walking through a third location, and the distances given are used as they are.
- An id in `distances` that is not in `locations` is refused.
- The table is one number for every pair, so it grows with the square of `locations`. With
  each pair given once, 1,000 locations are a body of 8 MB that the request model reads and
  lays out in about 0.2 s, and 2,048, the most a request takes, 34 MB and about 1.2 s (one
  thread of an Apple M4 Max); it also has to fit the body an API accepts. `locations` needs
  only the places the request's trolleys and items are at, not the whole building. A caller
  that already has the table as a matrix can skip the dict: `op.Warehouse.from_distances`
  takes it as it is, up to 4,096 locations.

The distances are in the unit the score counts in. The default weight of
`order_split_by_trolley_cost`, 1000, prices one more trolley on an order at 1000 of them.

**One kind per request.** `warehouse` together with `locations`, a grid location in a request
with `locations`, or an id in a request without them is refused with a message that says so.

On the compiled side the layout is `OrderPickingSolution.warehouse`: `op.Warehouse(column_count,
shelving_row_count, shelving_width, shelving_height, shelving_padding)` for a grid,
`op.Warehouse.from_distances(location_ids, distances)` (a square list of lists) for named
locations, whose locations come from `warehouse.location(id)`; see [`python.md`](python.md).

While a solve runs, every distance is a lookup in one table, for both kinds: on a grid the
solver fills it for the locations in use (up to 2048 distinct ones; beyond that it computes
each distance as it goes, which is what it did for every solve before).

The CP-SAT reference of the [benchmark](#benchmark) knows the default grid only, so a request
with `warehouse`, or with `locations` and `distances`, solves on the engine only until the
reference model follows.

## Constraints

The score is the engine's `Score` type as it is, with no mapping.

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per trolley (0 = no violation) |
|---|---|---|---|---|
| `trolley_capacity_cost` | `TrolleyCapacityCost` | hard | 1 | buckets short: `max(0, sum over its orders of ceil(order volume / bucket capacity) - bucket count)` (orders never share a bucket) |
| `distance_from_previous_pick_task_cost` | `DistanceFromPreviousPickTaskCost` | soft | 1 | warehouse distance (m) start -> first pick -> ... -> last pick |
| `distance_from_last_pick_task_to_path_origin_cost` | `DistanceFromLastPickTaskToPathOriginCost` | soft | 1 | warehouse distance (m) from the last pick back to the start; 0 for an empty trolley |
| `order_split_by_trolley_cost` | `OrderSplitByTrolleyCost` | soft | 1000 | distinct orders with a pick on the trolley — summed, the (order, trolley) pairs. **Not** 0 for an unsplit order: an order on one trolley counts 1, so the minimum is the number of orders with assigned picks |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | pick tasks the reference plan put on the trolley that are now on another trolley or unassigned, plus `predecessor_weight` per pick task whose predecessor changed (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

Every constraint is flippable (`level="hard"` / `level="soft"`, or `Level.HARD` /
`Level.SOFT`; `level="medium"` raises `ValueError`, the domain has no medium level),
none is a reward and all four are scored by default (`default_enabled`);
`order_picking.constraint_info()` reports exactly this table from the C++ components (`kDefaultLevel` /
`kDefaultWeight`). `order_picking.constraint_costs(solution)` is the only
per-constraint surface: the travel distance is the sum of the two distance entries,
the (order, trolley) pair count the sum of `order_split_by_trolley_cost`
(`models.solve_request` fills `total_distance` / `order_split_count` from it).

`order_split_by_trolley_cost`'s raw cost is the (order, trolley) pair count; its default
weight is 1000.

Besides `weight`, `level` and `exponent`, every constraint takes `offset` and `clip`
(keyword-only), and may be picked several times. Each trolley's raw cost `x` is shaped as
`sign(x) * max(0, |x| - offset) ** exponent` (`clip=True`, the default) or
`(x - offset) ** exponent`, sign-preserving (`clip=False`, which lowers the penalty of
every trolley below the offset, an empty one included); `offset=0` is the plain shaping.
Both apply per trolley, not to the total. `clip=False` with an offset is refused on hard
(`trolley_capacity_cost` by default), because hard 0 must mean no violation. Each pick is
its own instance with its own knobs, and the instances add up:

```python
from optimaru.order_picking.constraints import (
    DistanceFromLastPickTaskToPathOriginCost, DistanceFromPreviousPickTaskCost,
    OrderSplitByTrolleyCost, TrolleyCapacityCost,
)

op.solve(solution, constraints=[
    TrolleyCapacityCost(),
    DistanceFromPreviousPickTaskCost(),                                     # meters walked
    DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),   # + 0.1 x (meters beyond 100)^2
    DistanceFromLastPickTaskToPathOriginCost(),
    OrderSplitByTrolleyCost(),
])
```

`op.constraint_costs(solution, picks)` keys the second pick
`distance_from_previous_pick_task_cost#2`. The CP-SAT reference takes integral offsets.


## Enterprise constraints

These 13 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.order_picking.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `priority_order_cost` | soft | `priorities` | For every order in priorities, the distance its trolley travels from the start of its path to the order's last pick, times the order's priority, so that urgent orders are completed early in a wave. One unit of cost is one weighted unit of distance; 0 means no priority order is listed. |
| `trolley_workload_balance_cost` | soft | none | The gap between the longest and the shortest path of the trolleys that pick anything, so that every picker walks about as far. One unit of cost is one unit of distance; 0 means every used trolley travels as far. |
| `max_trolley_distance_cost` | hard | `max_distance` | Distance a trolley's path runs beyond max_distance, the most one picker should walk in one tour. One unit of cost is one unit of distance over; 0 means every path is within the limit. |
| `pick_zone_cost` | hard | `task_zones`, `trolley_zones` | Pick tasks done by a trolley whose zones do not include the task's zone, for pickers who may enter only some areas (cold store, high-value cage). A task without a zone, or a trolley without zones, is never counted. One unit of cost is one such pick; 0 means every trolley stays in its zones. |
| `max_orders_per_trolley_cost` | hard | `value` | Orders a trolley picks for beyond value, such as the slots of a sorting wall. One unit of cost is one order too many; 0 means no trolley holds more than value orders. |
| `trolley_weight_cost` | hard | `weights`, `max_weight`, `per_trolley` | Weight of the pick tasks on a trolley beyond its limit: max_weight, or the trolley's own entry in per_trolley. weights gives each pick task's weight; a task without an entry weighs nothing, and a trolley without a limit is never counted. One unit of cost is one unit of weight over; 0 means every trolley carries no more than it may. |
| `max_picks_per_trolley_cost` | hard | `value` | Pick tasks a trolley does beyond value, the most lines one tour should hold. One unit of cost is one pick task too many; 0 means no trolley does more than value pick tasks. |
| `trolley_mixing_cost` | hard | `order_labels`, `max_distinct` | Distinct labels among the orders a trolley picks for, beyond max_distinct. order_labels gives each order one label, such as its carrier, its route or its shipping date; an order without a label is never counted. One unit of cost is one label too many on one trolley; 0 means no trolley mixes more than max_distinct kinds of order. |
| `pick_precedence_cost` | soft | `ranks` | Pick tasks on a trolley that are followed, later on the same trolley, by a task of a higher rank, so that heavy or sturdy goods go in first and light or crushable goods on top. ranks gives each pick task's rank (higher = earlier); a task without a rank is never counted. One unit of cost is one pick task picked too early; 0 means every trolley picks in descending rank. |
| `max_trolley_duration_cost` | hard | `max_seconds`, `speed`, `handling_seconds` | Seconds a trolley's tour takes beyond max_seconds. The tour takes its path length (out from the parking spot, through its picks and back) divided by speed (distance per second), plus handling_seconds per pick task. One unit of cost is one second over; 0 means every tour is within the limit, or no limit is set. |
| `min_trolley_load_cost` | soft | `min_picks` | Pick tasks a trolley that picks anything falls short of min_picks, so that no tour is started for a handful of lines. A trolley without picks is never counted. One unit of cost is one missing pick task; 0 means every used trolley does at least min_picks pick tasks. |
| `order_deadline_cost` | soft | `due_seconds`, `start_seconds`, `speed`, `handling_seconds` | For every order in due_seconds, the seconds by which it is complete after its due time. An order is complete when the last of the trolleys that pick for it is back at its parking spot; a trolley leaves at start_seconds and its tour takes its path length divided by speed (distance per second) plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of cost is one second late; 0 means every listed order is complete by its due time. |
| `order_completion_time_cost` | soft | `orders`, `speed`, `handling_seconds` | The seconds until each order is complete, summed over the orders (orders lists them; left unset, every order). An order is complete when the last of the trolleys that pick for it is back at its parking spot; a tour takes its path length divided by speed (distance per second) plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of cost is one second of one order; lower means orders are ready sooner. |

## Starting from an existing solution

```python
from optimaru.order_picking.models import solve_request, with_initial_solution

solution = solve_request(request)                        # request: an OrderPickingRequest
next_request = with_initial_solution(request, solution)  # or solution.model_dump(mode="json")
better = solve_request(next_request)
```

`with_initial_solution` returns a new request whose trolleys carry `initial_route`, a list of pick task ids. The solve keeps those routes as its starting point and construction places only the tasks in no route, so a partial solution works. With `time_limit_seconds=0` a complete solution comes back as it went in. An unknown id or a task routed twice raises `ValueError`.

A pick task id is `<order id>-<item position>`, so keep each order's `items` in the order they were solved in: moved, the same id names a different item.

To replan with as few changes as possible, pick `DisruptionCost(reference=solution)` next to the other constraints; `disruption(request, new_solution, solution)` reports the pick tasks that left their trolley, by trolley id, and how many changed predecessor. See [Replanning](../README.md#replanning-with-minimal-disruption).

`recommend_placements` scores a pick task (by id) at each position of each trolley and ranks the best; `explain_placements` breaks the solution's score down by placement and by constraint. Both are local and read-only: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **sequence** shape; the domain solver that configures the
engine is `optimaru/order_picking/cpp/op/solver.hpp` + `optimaru/order_picking/cpp/op/solver.cpp`.

**Adding a move.** The engine already mixes relocate / swap / 2-opt / Or-opt / 2-opt\* tail swap moves
(weights in `Solver::Config`). `OrderConsolidateMove` (pulls an order's items onto one trolley) is defined in `optimaru/order_picking/cpp/op/solver.cpp` and registered there when `custom_moves.order_consolidate` is on — use it as the template. A new move is a
`optimaru::MoveOperator<…>` registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/order_picking/cpp/op/solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** Elements are placed by cheapest insertion in index order. Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, moved to the default fast path and measured.

## Benchmark

[`benchmarks/order-picking`](../../../benchmarks/order-picking) compares this use case with OR-Tools CP-SAT on the same instances.
