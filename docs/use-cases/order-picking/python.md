# optimaru.order_picking (Python)

How to call the order-picking solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a request

The request holds the problem and the settings of the solve:

```python
from optimaru import order_picking as op
from optimaru.order_picking.models import OrderPickingRequest, solve_request

request = OrderPickingRequest.model_validate(data)       # data: the request as JSON
solution = solve_request(request)                        # an OrderPickingResponse
solution = op.solve(request, time_limit_seconds=2)       # the same, with keywords over the request's settings
print(solution.score, solution.feasible, solution.distance_by_trolley)
```

| Response field | Meaning |
|---|---|
| `routes` | trolley id -> its stops in order (`pick_task_id`, `order_id`, `product_name`, `volume`, `location`) |
| `total_distance`, `distance_by_trolley` | meters, the way back included |
| `order_split_count` | (order, trolley) pairs: the trolleys each order is on, summed |
| `score`, `feasible` | the score as text; whether hard is 0 |
| `unassigned` | pick task ids on no trolley |

- **hard** = `-(buckets short)`. 0 means every trolley has room.
- **soft** = `-(meters walked + 1000 x (order, trolley) pairs)`.

`on_new_best` is refused with a request. [One way to solve](../README.md#one-way-to-solve) lists the settings of a request.

## The engine object

`to_solution(request)` gives the compiled problem, which `solve` solves in place:

```python
from optimaru.order_picking.models import to_solution

plan = to_solution(request)                 # or op.generate_demo_data(trolleys_count=5, orders_count=8)
op.solve(plan, time_limit_seconds=2, random_seed=0)
print(plan.score, plan.routes())            # {trolley id: [pick task id, ...]}
```

- The decision is `Trolley.pick_task_indices`, the picks of a trolley in order.
- `PickTask.trolley_index`, `previous_pick_task` and `next_pick_task` are derived from it by `solve` and `calculate_score`.
- Two orders, trolleys or pick tasks with one id raise `ValueError`.
- Do not read or solve one compiled problem from two threads at a time.
- With an API key set, only a request can be solved ([Solving on the optimaru API](../README.md#solving-on-the-optimaru-api)).

## Layouts

In a request the layout is `warehouse`, or `locations` and `distances` ([Warehouse layout](README.md#warehouse-layout)). A compiled problem takes a `Warehouse`: `OrderPickingSolution(orders, trolleys, pick_tasks, warehouse=None)`, where None is the default grid.

```python
# A grid of another size: 30 columns x 4 shelving rows, shelvings 2 m x 20 m, 3 m apart.
warehouse = op.Warehouse(column_count=30, shelving_row_count=4, shelving_height=20)
start = op.WarehouseLocation(column=0, shelving_row=0, side=op.Side.LEFT, row=0)
far = op.WarehouseLocation(column=27, shelving_row=3, side=op.Side.RIGHT, row=17)   # (AB,4)
solution = op.OrderPickingSolution(
    [op.Order("order1")], [op.Trolley("1", 4, 48000, start)], [op.PickTask("order1-0", 0, 1232, far)], warehouse
)
print(op.calculate_distance(start, far, warehouse), far.shelving_id)

# Named locations: distances[i][j] is the whole meters from location_ids[i] to location_ids[j].
warehouse = op.Warehouse.from_distances(["dock", "aisle-1", "aisle-2"], [[0, 12, 20], [12, 0, 9], [20, 9, 0]])
dock, aisle = warehouse.location("dock"), warehouse.location("aisle-2")
solution = op.OrderPickingSolution(
    [op.Order("order1")], [op.Trolley("1", 4, 48000, dock)], [op.PickTask("order1-0", 0, 1232, aisle)], warehouse
)
op.solve(solution, time_limit_seconds=1.0)
print(op.distance_to_travel(solution, 0))   # 40: there and back
```

- **Grid**: `Warehouse(column_count=5, shelving_row_count=3, shelving_width=2, shelving_height=10, shelving_padding=3)`. A `WarehouseLocation` counts columns and shelving rows from 0. Whether it is inside the grid is checked when the problem is built and on every solve and score.
- **Named**: `Warehouse.from_distances(location_ids, distances)` takes a square table of whole meters, up to 4,096 ids (`Warehouse.MAX_LOCATIONS`). `warehouse.location(id)` gives the location and `warehouse.location_id(location)` its id. A named location belongs to the warehouse that made it.
- `calculate_distance(start, end, warehouse=None)` measures in the default grid without a warehouse.

What does not fit raises `ValueError`.

## Choose and weigh constraints

```python
from optimaru.order_picking.constraints import OrderSplitByTrolleyCost, get_constraints, score

op.constraint_info()      # every constraint with its default level and weight
picks = [OrderSplitByTrolleyCost(weight=100) if spec.name == "order_split_by_trolley_cost" else spec
         for spec in get_constraints()]
op.solve(plan, time_limit_seconds=1.0, constraints=picks)

raw = op.constraint_costs(plan)      # {name: {"costs": [one per trolley], "weight": ..., "level": ..., ...}}
score(raw, picks)                    # the score of those costs with any picks, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`op.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = op.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
op.solve(plan, config=config)
```

The default time limit is 30 seconds, and it still applies next to a step limit. `time_limit_seconds=0` returns the construction, or the complete solution you started from, unchanged. [`_core.pyi`](../../../optimaru/order_picking/_core.pyi) lists every setting.

## Parameters and their costs

No field of this use case acts only through a cost, so no request is refused for the constraints it leaves out ([Parameters and their costs](../README.md#parameters-and-their-costs)).
