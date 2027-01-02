# Container loading

Pack boxes into containers in three dimensions: pallets, rack bays, trucks loaded in stop order, or cartons from a catalog. You get the position and orientation of every box. Original to optimaru; boxes are placed with the extreme-point method of Crainic, Perboli and Tadei (2008).

## Usage

```python
from optimaru import container_loading as cl

problem = cl.ContainerLoadingProblem(
    containers=[cl.Container(f"pallet-{c + 1}", 1200, 800, 1500, max_weight=600_000) for c in range(3)],
    items=[cl.Item(f"carton-{i + 1}", 400, 300, 300, weight=6000) for i in range(60)],
)
cl.solve(problem, time_limit_seconds=2.0, random_seed=0)                # solved in place
print(problem.score, problem.containers_used(), problem.unplaced_items())   # 0hard/-2soft 2 []
for item in problem.items[:3]:
    print(item.id, problem.containers[item.container].id, (item.x, item.y, item.z),
          (item.placed_length, item.placed_width, item.placed_height))
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). `cl.generate_demo_data()` builds a demo: 40 boxes for three stores on four pallets. [python.md](python.md) has the rest of the Python API.

## What it can do

The solver always uses as few containers as it can. Every other feature is off until you set its fields.

| You want | Set | Cost that watches it |
|---|---|---|
| as few containers as possible, or the cheapest | container `cost`, `quantity` | `used_container_cost` |
| a weight limit | container `max_weight` | `container_weight_cost` |
| boxes that must stay upright | item `rotations` | none: always holds |
| a box always on the floor, a low load | item `bottom_only`, container `max_stack_height` | none: always holds |
| fragile boxes | item `max_load_on_top` | `stacking_load_cost` |
| "stack no more than n high", no chemicals on food | item `max_stack_layers`, `stack_group`; `stacking_rules` | `stacking_rule_cost` |
| a truck unloaded stop by stop | item `unload_order` | `unloading_order_cost` |
| crews that reach past or lift off a box | `unloading_policy`, `reach_length`; item `manual_unload` | `unloading_order_cost` |
| a part of the floor per stop | `stop_zones` | `stop_zone_cost` |
| axle limits | container `axle_groups`, `tare_weight` | `axle_load_cost` |
| a load near the middle | container `max_offset_length`, `max_offset_width` | `balance_limit_cost`, or `load_balance_cost` as a wish |
| a short load (loading metres) | a weight on the cost | `used_length_cost` |
| chilled goods only in reefers | item `allowed_containers`, container `tags` | none: always holds |
| hazardous goods away from food | item `segregation_class`; `segregation_rules` | `segregation_cost` |
| choosing what to leave behind | item `priority`, `optional` | `unplaced_item_cost`, `optional_item_cost` |
| an order kept together | item `group` | `group_split_cost` |
| an order whole or not at all, in one container | `group_rules` | `incomplete_group_cost`, `single_container_cost` |
| the cheapest freight | container `dim_divisor`, `zone`; `rate_tables` | `shipping_cost` |

## How boxes are placed

The solver decides one thing: each container's **loading order**. A decoder places the items in that order and computes where they stand.

- `x` runs along the length, from the closed end (0) to the door; `y` along the width; `z` up. An item's `x, y, z` is its corner nearest the origin.
- An item goes to the first free corner where it fits: from the closed end towards the door, then up, then across. It must be inside, overlap nothing, and rest with at least `min_support_ratio` of its base on the floor or on other items.
- Of the orientations that fit there, it takes the one that fills the room in full rows.
- An item that fits nowhere is **unplaced**. It keeps its place in the order and counts in `unplaced_item_cost`.
- An `optional` item that would push the load above `max_weight` is left out.
- The decoder first looks for a place that breaks no unloading order, load limit, stacking rule or segregation distance. It does not look at axle loads, balance or groups; the search does.

**When every place breaks something**, it takes the cheapest of three: the first place that only blocks another stop's items, the first that breaks a stacking limit or a distance, or leaving the item out. It prices them with the weights of your constraints:

- At the default weights an item blocks one earlier item rather than stay out. It stays out rather than block two, or put more than one unit of weight too much on a box.
- One broken stacking rule, layer limit or distance costs as much as leaving the item out, so the item is placed.
- With `UnplacedItemCost(weight=1000)` and `UnloadingOrderCost(weight=10)` it blocks up to 100 pairs rather than stay out.

These weights are not part of the JSON model. A model solved with your own constraints must be placed again with the same ones: `solve(..., constraints=picks, time_limit_seconds=0)`, not `calculate_score`.

## The JSON model

The models are in `optimaru.container_loading.models`. Lengths and weights are whole numbers in any unit; the examples use mm and g. An unknown field, a repeated id and a name that nothing has raise `ValueError`.

```json
{
  "time_limit_seconds": 5,
  "model_input": {
    "containers": [{"id": "van-1", "length": 3000, "width": 1700, "height": 1800, "max_weight": 1200000}],
    "items": [
      {"id": "stop1-glass", "length": 600, "width": 400, "height": 300, "weight": 8000,
       "rotations": "upright", "max_load_on_top": 0, "unload_order": 1, "group": "stop-1"},
      {"id": "stop3-pallet", "length": 1200, "width": 800, "height": 1000, "weight": 300000,
       "rotations": "upright", "max_load_on_top": 50000, "unload_order": 3, "group": "stop-3"}
    ]
  }
}
```

[`van_route.json`](../../../tests/container_loading/fixtures/van_route.json) is the whole problem: ten parcels for three stops in one van.

**The problem**, `ContainerLoadingProblemModel`

| Field | Default | Meaning |
|---|---|---|
| `containers`, `items` | | the spaces (at least one) and the boxes |
| `min_support_ratio` | 0.8 | share of an item's base that must be supported, above 0 to 1 |
| `stacking_rules` | [] | `{"top": "chemicals", "bottom": "food"}`: no item of stack group `top` on one of `bottom`. The other way round stays allowed |
| `segregation_rules` | [] | `{"a": "hazmat", "b": "food"}`: not in one container. With `"distance": 1000`, at least 1000 apart on the floor instead. `a` may equal `b` |
| `group_rules` | [] | `{"id": "order-17", "all_or_none": true, "single_container": true}`; `id` is some item's `group` |
| `unloading_policy` | `"strict"` | `"reach"`: a worker can reach `reach_length` past an item |
| `reach_length` | none | required with `"reach"`, refused without it |
| `stop_zones` | [] | `{"unload_order": 1, "length": 1200}`: one zone per stop, from the door inwards. The last reaches the closed end whatever its length |
| `rate_tables` | [] | `{"zone": "east", "breaks": [{"max_weight": 2000, "price": 3000}, ...]}`: [Shipping cost](#what-each-cost-counts) |

**A container**, `ContainerModel`

| Field | Default | Meaning |
|---|---|---|
| `id` | | unique |
| `length`, `width`, `height` | | inner size, 1 to 1,000,000 |
| `max_weight` | none | the weight it may hold |
| `cost` | 1 | what using it costs; 1 = count containers |
| `quantity` | 1 | how many of this type, up to 10,000; `null` = as many as needed ([below](#container-types-with-a-quantity)) |
| `max_stack_height` | none | how high the load may reach |
| `tags` | [] | names that `allowed_containers` may use besides the id; not a container's id |
| `max_offset_length`, `max_offset_width` | none | how far the centre of gravity may lie from the centre, as a share (0 to 1) of half the length or width |
| `axle_groups` | [] | two, front first, or none: `{"id": "front", "position": -1200, "max_load": 8000000, "empty_load": null}`. `position` is along x; negative = ahead of the closed end |
| `tare_weight` | none | the empty weight, taken at the middle of the cargo space. Not together with `empty_load` |
| `dim_divisor` | none | divisor of the dimensional weight, for the freight |
| `zone` | none | which rate table prices it; needs `rate_tables` |
| `initial_items`, `initial_instances` | [] | the loading order to start from; `initial_instances` for a `quantity` other than 1 |

**An item**, `ItemModel`

| Field | Default | Meaning |
|---|---|---|
| `id` | | unique |
| `length`, `width`, `height` | | size before any rotation, 1 to 1,000,000 |
| `weight` | 0 | 0 to 1,000,000,000 |
| `rotations` | `"all"` | `"all"` six orientations; `"upright"` the height stays vertical; `"fixed"` as given |
| `max_load_on_top` | none | the weight it can carry; 0 = nothing on top |
| `bottom_only` | false | only on the floor; others may stand on it |
| `max_stack_layers` | none | the most items in a column through it, itself included |
| `stack_group`, `segregation_class` | none | the names the rules use |
| `unload_order` | none | its stop; lower leaves first |
| `manual_unload` | false | light enough to lift off: on top of an earlier stop's item it does not count as in the way |
| `group` | none | items that belong together, such as an order |
| `priority` | 1 | what leaving it out costs, 1 to 1,000,000 |
| `optional` | false | loaded where there is room. Left out, it costs `optional_item_cost` (soft), and its weight does not count |
| `allowed_containers` | [] | ids or tags; [] = any |

**What a solve fills in**

| On | Fields |
|---|---|
| the problem | `score_hard` (0 = every hard rule holds), `score_soft`, `containers_used`, `unplaced_items`, `shipping_cost` |
| an item | `container` (`null` = not placed), `sequence` (place in the loading order, from 0), `x`, `y`, `z`, `placed_length`, `placed_width`, `placed_height` |
| a container | `items` (placed, in loading order), `unplaced_items`, `loaded_weight`, `loaded_volume`, `fill_ratio`, `used_length` |
| a container with the feature | `axle_loads` (at departure and after each stop), `billed_weight`, `shipping_cost`, and `unloading_violations`: each `item` in the way of `blocks`, by the `"door"` or on `"top"` |
| a container with a `quantity` other than 1 | `instances`: the containers used, each with the fields above |

### Container types with a quantity

List each carton size or vehicle type once and give it a `quantity`:

- `n` = up to n alike. `null` = as many as needed, by a rule of thumb: about twice what the volume and the weight need. Give a number when you know it: every copy makes the search larger.
- The copies are called `"<id>#1"`, `"<id>#2"`, ... Those that got items are in the type's `instances`, and an item's `container` is the copy's id. Unused copies cost nothing.
- `allowed_containers` may name the type.
- A compiled problem (`cl.Container`) has no quantity: list the copies yourself.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `unplaced_item_cost` | `UnplacedItemCost` | hard | 1 | per container: the priorities of the items of its list the decoder could not place, optional ones aside (the count while every priority is 1) |
| `container_weight_cost` | `ContainerWeightCost` | hard | 1 | per container: the weight of its list above `max_weight` (0 without a limit) |
| `stacking_load_cost` | `StackingLoadCost` | hard | 1 | per container: over its placed items with `max_load_on_top`, the weight resting on the item above that limit, rounded up per item |
| `stacking_rule_cost` | `StackingRuleCost` | hard | 1 | per container: the pairs (a, b) of placed items where a stands on b and a stacking rule forbids a's `stack_group` on b's, plus, over the placed items with `max_stack_layers`, the layers the tallest column through the item has beyond that limit |
| `unloading_order_cost` | `UnloadingOrderCost` | hard | 1 | per container: the pairs (a, b) of placed items with `unload_order(a) < unload_order(b)` where b blocks a |
| `stop_zone_cost` | `StopZoneCost` | hard | 1 | per container: the placed items whose stop has a zone in `stop_zones` and that reach outside it along the length |
| `balance_limit_cost` | `BalanceLimitCost` | hard | 1 | per container: how far the placed items' centre of gravity lies from the container's centre beyond `max_offset_length` (in percent of half the length) plus beyond `max_offset_width` (in percent of half the width), each rounded up to a whole percent |
| `segregation_cost` | `SegregationCost` | hard | 1 | per container: the pairs of its placed items whose classes a rule keeps out of one container, plus the pairs whose classes must keep a distance and stand closer than it |
| `axle_load_cost` | `AxleLoadCost` | hard | 1 | per container with axle groups: at the worst stage (departure, or after a stop's items are off), what the two groups carry above their `max_load`, each rounded up, added; 0 for one with no placed item |
| `used_container_cost` | `UsedContainerCost` | soft | 1 | per container: its `cost` when it holds a placed item |
| `optional_item_cost` | `OptionalItemCost` | soft | 1 | per container: the priorities of the optional items of its list that found no place |
| `used_length_cost` | `UsedLengthCost` | soft | 0 (opt-in) | per container: `used_length`, the largest `x + placed_length` |
| `load_balance_cost` | `LoadBalanceCost` | soft | 0 (opt-in) | per container: the distance of the load's centre of gravity from the container's centre in the x-y plane, in thousandths of the half-diagonal |
| `shipping_cost` | `ShippingCost` | soft | 0 (opt-in) | per container holding a placed item: the price, in the rate table of its zone, of its billed weight, max(`loaded_weight` + `tare_weight`, ceil(volume / `dim_divisor`)); 0 without rate tables |
| `group_split_cost` | `GroupSplitCost` (global) | soft | 1 | over the groups: the containers whose list holds one of its items, beyond the first |
| `incomplete_group_cost` | `IncompleteGroupCost` (global) | hard | 1 | over the groups whose rule sets `all_or_none`: the smaller of the items placed and the items left out |
| `single_container_cost` | `SingleContainerCost` (global) | hard | 1 | over the groups whose rule sets `single_container`: the containers holding a placed item of the group, beyond the first |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per container: items the reference plan loaded there that are now in another container's list or in none, plus `predecessor_weight` per item whose predecessor in its loading order changed (see [Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- Every constraint is flippable (`level="hard"` / `level="soft"`) and none is a reward. There is no medium level.
- **The hard costs are in different units**: items, pairs, percent and weight units. At the default weights one gram too much weighs as much as one unplaced item, so a solve leaves boxes out rather than overload a container. To trade differently, pick for example `UnplacedItemCost(weight=1000)`.

A selection gives the opt-in costs a weight:

```python
from optimaru.container_loading.constraints import UsedLengthCost, get_constraints

cl.solve(problem, constraints=[
    *get_constraints(),                        # the defaults
    UsedLengthCost(weight=0.01, offset=1000),  # + 0.01 per mm a load reaches beyond 1 m
])
```

`exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the cost of each container, and the one total of the three global constraints.

### What each cost counts

**Weight and containers**

- `container_weight_cost` counts the unplaced items of the container's list too, except optional ones. `loaded_weight` counts placed items only.
- A container that holds only unplaced items is not in use and costs nothing.

**Stacking**

- **Load**: an item passes its weight and the load on it to the items right under it, shared by contact area. Two boxes side by side under one of 9 kg carry 4.5 kg each.
- **Rules**: every pair counts where an item stands on one it may not stand on, however small the overlap.
- **Layers**: the layers of the tallest column through the item beyond its limit. Three boxes in a column cost 1 when the bottom one allows 2.

**Unloading order**

- An item is in the way when it leaves later and stands between an earlier item and the door, or above it. Items of one stop never block each other, and items without an `unload_order` never count.
- With `unloading_policy="reach"`, an item that lies wholly within `reach_length` of the earlier item's door side is not in the way.
- **Stop zones**: a placed item costs 1 when it is not wholly inside its stop's zone. Stops without a zone cost nothing.

**Axle loads**

- The lever rule with two supports. A truck with axles at -2 and 8 and a load of 100 at 1 carries 70 on the front and 30 on the rear. Each axle adds its `empty_load`, or its share of `tare_weight`.
- The loads are checked at departure and after every stop; the worst moment counts.
- Model a tandem or tridem as one group at its middle. For a semitrailer the front group is the kingpin.
- 0 says that no axle is overloaded, not that the steer axle carries enough.

**Balance limit**

- Counted in percent beyond the limit, rounded up. A centre of gravity 0.5 off with a limit of 0.2 costs 30, along each axis.
- Boxes are loaded from the closed end, so a load that fills half the length always sits towards it. For part loads limit the width only, or use `load_balance_cost`.

**Segregation**

- The distance is the larger of the gaps along x and across. Stacked or touching items are 0 apart.
- Of two rules for one pair, the one without a distance holds, else the larger distance.

**Leaving items out**

- An unplaced item costs its `priority`. The search leaves an optional item out only by finding no room for it.
- `all_or_none` counts the smaller of the placed and the left-out items: 3 of 5 placed cost 2. It is a choice only for `optional` items.
- `group_split_cost` counts by the loading orders, placed or not; `single_container_cost` counts placed items.

**Shipping cost**

- A container in use bills the larger of its load plus `tare_weight` and its dimensional weight, `ceil(length x width x height / dim_divisor)`. In mm and g a divisor of 5000 is 1 kg per 5 litres.
- The price is the first break whose `max_weight` covers the billed weight. A `zone` picks the table; a container without one uses the table without a zone.
- Breaks must be ascending. A container that could bill more than the last break raises `ValueError`: give it a `max_weight` of at most the last break minus its tare.
- It shares the soft level with `used_container_cost`. With both in the same money, weight 1 minimises cost plus freight. [python.md](python.md#cartons-by-their-freight) has an example.

### Parameters and their costs

A field that acts only through a cost is refused with `ValueError` when your `constraints=` leave that cost out; a cost picked at weight 0 counts as present. The table under [What it can do](#what-it-can-do) names the cost of each field. Three more rules:

- `priority` needs `unplaced_item_cost` or `optional_item_cost`; `optional` needs `optional_item_cost`.
- `tare_weight` needs `axle_load_cost`, or `shipping_cost` with rate tables.
- Only the JSON model is checked. A compiled problem is solved as given.

## Search

- **Start**: largest first. Each box goes to the first container that takes it without breaking a rule. What leaves last goes in first. Optional and low-priority boxes, and boxes with a `max_load_on_top`, go in late. Groups stay together. `time_limit_seconds=0` returns this.
- **Moves**: the engine's moves on the loading orders, ruin and recreate, and the moves of this use case.

| Setting | Default | What it does |
|---|---|---|
| `custom_moves.empty_container` | on | empties one of the least filled containers into the others |
| `custom_moves.empty_container_candidates` | 3 | how many of them it chooses from |
| `custom_moves.repack` | on | loads the items of two containers again, group by group |
| `custom_moves.switch_container` | on | moves a load to cheaper empty containers. Only when the containers differ |
| `custom_moves.stop_order` | on | puts a load back in stop order with one change. Only when two items have an `unload_order` |
| `moves.relocate_weight`, `list_swap_weight`, `or_opt_weight`, `two_opt_weight` | 0.45, 0.35, 0.15, 0.05 | how often each built-in move is drawn |
| `selection.nearby_probability`, `nearby_size` | 0.8, 20 | prefer items of the same and the next stops. Only when half the items have an `unload_order` |
| `perturbation.*` (`max_ruin_count`, `polish_steps`), `ruin_recreate.*` | 12, 1000 | ruin and recreate |
| `construction.first_fit_decreasing` | on | off: the engine's cheapest insertion builds the start |
| `stop.time_limit_seconds`, `stop.step_limit` | 30, 0 | the limits; 0 steps = no step limit |

Every step places the changed containers again, so the number of items **per container** sets the speed: about 12,000 steps per second at 45 items per container, 1,500 at 180, 630 at 360. Give a trailer with hundreds of parcels more time, or group parcels into larger units.

### How good, how fast

One thread of an Apple M4 Max. The full tables are in the [benchmark](../../../benchmarks/container-loading/README.md).

**Fewest containers.** Containers cut into boxes, 10 s, three seeds (0.12.1, 2026-11-30):

| Cut into boxes | Fewest | Solve |
|---|---:|---:|
| 4 containers, full to the last unit | 4 | 5 |
| 10 containers, full to the last unit | 10 | 11 to 12 |
| 20 containers, full to the last unit | 20 | 21 |
| 10 containers, a tenth of the volume taken out | 9 to 10 | 10 to 11 |
| 40 containers, a tenth of the volume taken out | 36 to 37 | 37 |

Real loads are rarely full to the last unit.

**Trucks with many stops**, default weights, mean of three trucks (0.9.0 to 0.12.1, 30 s):

| Truck | Pairs in the way, 0.9.0 → 0.12.1 | Boxes left out | Trucks with every rule met |
|---|---:|---:|---:|
| 5 t, 15 stops, 200 boxes (10 s) | 1003 → 0 | 1.7 → 0 | 3 of 3 |
| 5 t, 20 stops, 250 boxes | 1401 → 0 | 13 → 5 | 0 of 3 |
| 5 t, 25 stops, 220 boxes | 1171 → 0 | 4 → 6.3 | 0 of 3 |
| 5 t, 20 stops, 300 boxes | 1269 → 0 | 41.7 → 29.7 | 0 of 3 |

When a truck cannot be loaded by the rules, boxes stay out. To keep them in and accept pairs in the way, weigh an unplaced item more, for example 1,000 against 10 per pair.

**Groups and fragile boxes cost containers.** The demo at three times its size needs 6 pallets, 5 without the stores or without the load limits, and 4 without both.

## Enterprise constraints

These 8 constraints belong to the optimaru Enterprise edition. `optimaru.container_loading.constraints` declares them (`enterprise_constraints()` lists them), so you can pick them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level is the one they get with `level=None`, and indices are positions in the problem's lists. [Enterprise constraints](../../constraints.md#enterprise-constraints) has the rest.

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `center_of_gravity_height_cost` | soft | `max_height_ratio` | Per used container, the height of the load's centre of gravity above max_height_ratio of the container's height (0 = count every millimetre), so that heavy items ride low. One unit of cost is one millimetre; 0 means every load's centre of gravity is low enough. |
| `heavy_on_top_cost` | soft | none | Weight by which an item outweighs the lightest item it rests on, for loads that should go heaviest first even where the stacking limits allow otherwise. One unit of cost is one unit of weight; 0 means no item rests on a lighter one. |
| `preferred_orientation_cost` | soft | `items` | Items in items placed rotated from their given orientation, for goods that may be turned but are better shipped as they are (labels facing out, upright). One unit of cost is one turned item; 0 means every listed item keeps its orientation. |
| `group_contiguity_cost` | soft | none | Per container and group (an item's group), the separate clusters of the group's placed items beyond one. Two items are in one cluster when they touch, face to face with a positive contact area, directly or through other items of the group, so that an order or a store aisle comes off the truck in one piece. One unit of cost is one extra cluster; 0 means every group stands together. |
| `group_mixing_cost` | hard | `max_distinct` | Per container, the distinct groups (an item's group) among its placed items beyond max_distinct (default 1: consignments are not mixed). Items without a group are not counted. One unit of cost is one group too many; 0 means no container mixes more than max_distinct groups. |
| `max_containers_cost` | hard | `value` | Containers that hold at least one placed item beyond value, for a fixed number of trucks or dock slots. One unit of cost is one container too many; 0 means at most value containers are in use. |
| `used_height_cost` | soft | none | Per used container, the highest point of the load: the largest top (z plus placed height) of its placed items, so that loads stay low and stable. One unit of cost is one millimetre; 0 only for an empty container. |
| `mixed_support_cost` | soft | none | Placed items above the floor that rest on more than one item (their base meets the tops of two or more items with a positive area), for column stacking: a stack that stands on one item does not shift when its neighbours settle. One unit of cost is one such item; 0 means every stacked item stands on a single item. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.container_loading import with_initial_solution
from optimaru.container_loading.models import ContainerLoadingProblemModel

model = ContainerLoadingProblemModel.from_core(cl.generate_demo_data())
solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
again = cl.solve(with_initial_solution(model, solved), time_limit_seconds=1.0, random_seed=1)
```

- Containers and items are matched by id. Items the solution left unplaced are placed afresh, in any container.
- `cl.solve(solved)` goes on from a solved model directly. There an unplaced item stays with its container and is tried again after the placed ones.
- A complete solution comes back unchanged with `time_limit_seconds=0`.
- `ValueError`: an unknown container or item, or an item listed twice.

`recommend_placements` ranks the places for an item and `explain_placements` breaks the score down: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/container_loading/cpp/cl/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**sequence** shape: each container's loading order) |
| `score/calculation/packing.hpp`, `.cpp` | the decoder, `decode()`, and the costs of one decoded container |
| `score/calculation/packing_cache.hpp` | `PackingCache`: a container is decoded once for all constraints |
| `score/calculation/score_calculator.cpp` | the input checks, the derived fields, and the score of a finished loading built from nothing |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases |
| `constraints.hpp` | `defaultConstraints()`: the default set, made from these files |
| `construct/construction.cpp` | the start: another order or rule goes here |
| `move/custom/` | one move per file, each with its switch in `custom_moves`. Copy one for a move of your own: the build registers it, and `cl_plugin_test` checks its scores |
| `solver.cpp` | the engine setup |

**Changing the placement rule.** `decode()` may depend only on the problem's facts, the container and the list, and item *k*'s place only on the items before it. `cl_test` checks both on random lists.

`tests/container_loading/reference_container_loading.py` checks a solved model in plain Python, without the decoder; tests compare it with the engine.

Build and test:

```sh
OPTIMARU_USE_CASES=container_loading uv sync && uv run pytest -q tests/container_loading
cmake -B build -DOPTIMARU_USE_CASES=container_loading && cmake --build build -j4
ctest --test-dir build --output-on-failure     # cl_test, cl_plugin_test
./build/container_loading/cl_demo              # 5 s solve; checks hard 0
```

## Benchmark

[`benchmarks/container-loading`](../../../benchmarks/container-loading/README.md) runs this use case and an OR-Tools CP-SAT model that places items freely, 30 s each (2026-12-27). Up to 15 items CP-SAT proves the optimum and the engine reaches it. With 32 items the engine uses 5, 5, 5 and 4 containers and CP-SAT 5 on each; 4 is the fewest.
