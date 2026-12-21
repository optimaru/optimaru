# Container loading

This use case packs boxes in three dimensions using the C++ engine (`core/optimaru/`).
It can load pallets and rack bays, arrange a route's parcels for unloading at its
stops, or minimise shipping carton cost using sizes from a catalog. The use case is
original to optimaru and uses the extreme-point placement method of Crainic, Perboli
and Tadei (2008).

The solver chooses the **loading order** for each container. A decoder places the
items in that order and computes their coordinates. Items that do not fit stay in the
loading order and contribute to `unplaced_item_cost` or `optional_item_cost`.

Python API details: [`python.md`](python.md).

## Usage

```sh
OPTIMARU_USE_CASES=container_loading uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/container_loading
```

```python
from optimaru import container_loading as cl

problem = cl.ContainerLoadingProblem(
    containers=[cl.Container(f"pallet-{c + 1}", 1200, 800, 1500, max_weight=600_000) for c in range(3)],
    items=[cl.Item(f"carton-{i + 1}", 400, 300, 300, weight=6000) for i in range(60)],
)
print(cl.solve(problem, time_limit_seconds=2.0, random_seed=0).score)   # 0hard/-2soft
print(problem.containers_used(), problem.unplaced_items())              # 2 []
for item in problem.items[:3]:
    print(item.id, problem.containers[item.container].id, (item.x, item.y, item.z),
          (item.placed_length, item.placed_width, item.placed_height))
```

`solve` returns the problem it was given, solved in place; the score is its `score`
(`.hard`, `.soft`). It takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`,
`stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config`
(`container_loading.SolverConfig`) and `constraints`:

```python
from optimaru.container_loading.constraints import UsedLengthCost, get_constraints, score

cl.constraint_info()                    # the catalog: name, default level / weight, flags
picks = [UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec for spec in get_constraints()]
cl.solve(problem, time_limit_seconds=1.0, constraints=picks)
raw = cl.constraint_costs(problem)      # raw per-container costs, re-priced in pure Python
score(raw), score(raw, picks)
```

`cl.recommend_placements(problem, item_id)` places an item at every position of every
container's loading order and reports the best; the decoder turns that order into the item's
place, as in a solve, so the scores are those of the decoded loads. `cl.explain_placements(problem)`
gives each loaded item the score with it unloaded and each unloaded one its best place.

`cl.generate_demo_data()` builds the demo: 40 boxes of six kinds (one fragile) for four
pallets, for three stores (the groups).

## The JSON model

`optimaru.container_loading.models` is the contract of the optimaru API for this use case
(slug `container-loading`): a request in, the same problem with its outputs filled in out.

Lengths and weights are whole numbers in whatever unit the caller uses; the examples here
use millimetres and grams. Coordinates: `x` runs along a container's `length`, from the
closed end (0) to the door (`x = length`); `y` along its `width`; `z` up. An item's
`x, y, z` is its corner nearest the origin.

**`ContainerLoadingRequest`**: `model_input` (the problem below) and the settings every
request has (`time_limit_seconds`, `random_seed`, `parallel_solver_count`,
`stop_at_first_feasible`, `full_assert`, `solver_parameters`; see
[One way to solve](../README.md#one-way-to-solve)).

**`ContainerLoadingProblemModel`**

| Field | Type, default | Meaning |
| --- | --- | --- |
| `containers` | list of `ContainerModel`, at least one | the spaces that may be used |
| `items` | list of `ItemModel` | the boxes |
| `min_support_ratio` | float in (0, 1], 0.8 | share of an item's base that must rest on the floor or on other items |
| `group_rules` | list of `GroupRuleModel`, [] | how the items of a group are loaded: `{"id": "order-17", "all_or_none": true, "single_container": true}` = every item whose `group` is `order-17` or none of them, and all in one container; `id` must be some item's `group`, each once |
| `segregation_rules` | list of `SegregationRuleModel`, [] | classes kept apart: `{"a": "hazmat", "b": "food"}` = items of the two classes not in one container; with `"distance": 1000`, at least 1000 apart in the floor plane instead; `a` may equal `b`; a class no item has is accepted and keeps nothing apart (a standing catalog of rules) |
| `stacking_rules` | list of `StackingRuleModel`, [] | pairs of stack groups: `{"top": "chemicals", "bottom": "food"}` = an item whose `stack_group` is `chemicals` may not stand on one whose `stack_group` is `food`; anything not listed may stand on anything |
| `unloading_policy` | `"strict"` or `"reach"`, `"strict"` | how `unloading_order_cost` reads "in the way" towards the door: strict = any item that leaves later between an item and the door; reach = not one that lies wholly within `reach_length` of the item's door-side face (a worker reaches past it) |
| `reach_length` | int or None, None | with `"reach"` (and only then, where it is required): how far past an item's door-side face a worker reaches |
| `stop_zones` | list of `StopZoneModel`, [] | one zone per stop along every container's length, door side first: `{"unload_order": 1, "length": 1200}` puts stop 1 in the 1,200 at the door, the next zone where that one starts, and so on; the last zone reaches back to the closed end whatever its length. Scored by `stop_zone_cost` |
| `rate_tables` | list of `RateTableModel`, [] | what a used container costs to ship by its billed weight, one table per zone: `{"zone": "east", "breaks": [{"max_weight": 2000, "price": 3000}, {"max_weight": 5000, "price": 4000}]}`, `max_weight` strictly ascending (0 to 2^62), `price` >= 0; a billed weight is priced by the first break that covers it; `zone` None = the table for the containers without one. Every container's zone needs its table. Scored by `shipping_cost` (opt-in) |
| `score_hard`, `score_soft` | output | the score (hard 0 = feasible) |
| `containers_used` | output, int | containers that hold a placed item |
| `unplaced_items` | output, list of ids | items that are not placed |
| `shipping_cost` | output, float or None | the containers' `shipping_cost` added up (with rate tables) |

**`ContainerModel`**: one physical space: a pallet, a rack bay, a cargo space, one carton.

| Field | Type, default | Meaning |
| --- | --- | --- |
| `id` | str | unique |
| `length`, `width`, `height` | int, 1 to 1,000,000 | inner size |
| `max_weight` | int or None, None | weight it may hold; None = no limit |
| `cost` | float >= 0, 1.0 | what using this container costs (1 = count containers) |
| `max_stack_height` | int or None, None | how high the load may reach (a hand's height): the decoder fills up to the lower of it and `height`; None = up to `height` |
| `tare_weight` | int >= 0 or None, None | the vehicle's empty weight, taken at the middle of the cargo space; not with `empty_load`s |
| `axle_groups` | list of `AxleGroupModel`, [] | two axle groups, front first, or none: `{"id": "front", "position": -1200, "max_load": 8000000, "empty_load": null}`, `position` along x from the closed end (negative = ahead of it: a cab's axle, a trailer's kingpin), `max_load` what it may carry, `empty_load` what it carries empty (both groups or neither, and then no `tare_weight`) |
| `tags` | list of non-empty str, [] | names an item's `allowed_containers` may use besides the id (`reefer`, a vehicle type); a tag may not be a container's id |
| `max_offset_length`, `max_offset_width` | float in [0, 1] or None, None | how far the placed load's centre of gravity may lie from the container's centre, as a share of half the length (width); None = no limit |
| `dim_divisor` | int 1 to 2^62 or None, None | dimensional-weight divisor: in use, it bills at least `ceil(length x width x height / dim_divisor)` (5000 in mm and g is 1 kg per 5 litres); None = its weight alone |
| `zone` | non-empty str or None, None | which rate table prices it; None = the table without a zone; needs `rate_tables` |
| `quantity` | int 1 to 10,000 or None, 1 | how many containers of this type: 1 = this one, as before; n = up to n alike; None = as many as needed (see below) |
| `initial_instances` | list of lists of item ids, [] | warm start for a quantity other than 1: one loading order per container of the type |
| `initial_items` | list of item ids, [] | warm start: the loading order to start from (quantity 1) |
| `items` | output, list of ids | the placed items, in loading order |
| `unplaced_items` | output, list of ids | items the solve gave to this container that found no place in it |
| `loaded_weight`, `loaded_volume` | output, int | weight and volume of the placed items (`container_weight_cost` counts the unplaced ones too) |
| `fill_ratio` | output, float | `loaded_volume` / the container's volume |
| `used_length` | output, int | largest `x + placed_length` of a placed item (0 when empty) |
| `instances` | output, list of `ContainerInstanceModel` or None | for a quantity other than 1: the containers of the type that were given items, each with its `id` (`"truck-5t#2"`), `items`, `unplaced_items`, `loaded_weight`, `loaded_volume`, `fill_ratio`, `used_length`, `axle_loads`, `unloading_violations`, `billed_weight` and `shipping_cost`; the type's own output fields above stay empty |
| `axle_loads` | output, list of `AxleLoadModel` or None | with axle groups: `{"after_stop": null, "loads": {"front": ..., "rear": ...}}` at departure, then one per stop after its items are off |
| `unloading_violations` | output, list of `{"item", "blocks", "kind"}` | the unloading pairs left, as `unloading_order_cost` counts them: `item` (it leaves later) stands in the way of `blocks`, between it and the door (`"door"`) or on top of it (`"top"`); for a worker's warning |
| `billed_weight` | output, int or None | what it bills holding a placed item: `loaded_weight` + `tare_weight`, or its dimensional weight when that is more; 0 when it holds none. Reported when it has a `dim_divisor` or there are rate tables |
| `shipping_cost` | output, float or None | the price of `billed_weight` in the rate table of its zone, as `shipping_cost` counts it (0 when it holds no placed item). Reported with rate tables |

**`ItemModel`**

| Field | Type, default | Meaning |
| --- | --- | --- |
| `id` | str | unique |
| `length`, `width`, `height` | int, 1 to 1,000,000 | size as given, before any rotation |
| `weight` | int, 0 to 1,000,000,000, 0 | |
| `rotations` | `"all"`, `"upright"` or `"fixed"`, `"all"` | all = the six axis-parallel orientations; upright = the height stays vertical (two); fixed = as given |
| `max_load_on_top` | int or None, None | weight this item can carry; 0 = nothing on top; None = no limit |
| `unload_order` | int or None, None | lower leaves first (a route's stop number); None = no order |
| `group` | non-empty str or None, None | items of one group belong in one container (the items of an order) |
| `bottom_only` | bool, false | only on the floor (`z = 0`); other items may still stand on it |
| `max_stack_layers` | int >= 1 or None, None | at most this many items in a column through this item, itself included (see [Constraints](#constraints)); None = no limit |
| `stack_group` | non-empty str or None, None | the group the problem's `stacking_rules` name |
| `priority` | int, 1 to 1,000,000, 1 | what leaving it out costs: an unplaced item counts its priority |
| `allowed_containers` | list of str, [] | the containers it may go in, by id or tag; [] = any; each name must be some container's id or tag |
| `segregation_class` | non-empty str or None, None | the class the problem's `segregation_rules` name |
| `optional` | bool, false | loaded where there is room: left out, it costs `optional_item_cost` (soft) instead of `unplaced_item_cost`, and its weight does not count against `max_weight` |
| `manual_unload` | bool, false | light enough to be lifted off by hand: on top of an item that leaves earlier, it is not counted in that item's way |
| `container` | output, id or None | the container it stands in; None = not placed |
| `sequence` | output, int | 0-based place in its container's loading order |
| `x`, `y`, `z` | output, int | its corner nearest the origin |
| `placed_length`, `placed_width`, `placed_height` | output, int | size along x, y and z after rotation |

An item that is not placed has `container: null` and no position, is listed in the
problem's `unplaced_items`, and counts in `score_hard`.

A request and what comes back, shortened
([`tests/container_loading/fixtures/van_route.json`](../../../tests/container_loading/fixtures/van_route.json)
is the whole problem: ten parcels for three stops in one van):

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

```json
{
  "containers": [{"id": "van-1", "items": ["stop3-pallet", "stop1-glass"], "unplaced_items": [],
                  "loaded_weight": 308000, "loaded_volume": 1032000000, "fill_ratio": 0.1124,
                  "used_length": 800, "...": "the inputs, unchanged"}],
  "items": [
    {"id": "stop1-glass", "container": "van-1", "sequence": 1, "x": 0, "y": 1200, "z": 0,
     "placed_length": 600, "placed_width": 400, "placed_height": 300, "...": "the inputs"},
    {"id": "stop3-pallet", "container": "van-1", "sequence": 0, "x": 0, "y": 0, "z": 0,
     "placed_length": 800, "placed_width": 1200, "placed_height": 1000, "...": "the inputs"}
  ],
  "score_hard": 0, "score_soft": -1.0, "containers_used": 1, "unplaced_items": []
}
```

### Container types with a quantity

A container with a `quantity` other than 1 is a type: the engine gets that many
containers alike (no more than there are items), `"<id>#1"`, `"<id>#2"`, ..., each tagged with the type's `id` (so an
item's `allowed_containers` may name the type), and the solved model reports the ones it
gave items to in the type's `instances`, in their order, with an item's `container` the
instance's id; the instances are numbered `#1`, `#2`, ... in their order, so a
re-solve keeps their ids. `quantity: null` gives as many as are needed: twice the containers the
volume of the items that fit the type needs, or twice those their weight needs against its
`max_weight`, whichever is more, plus one, at least the items that can share a container
with no other, and never more than one per such item (nor 10,000). Unused
copies cost nothing (`used_container_cost` counts containers holding a placed item), but
each is a list the search may move items into, so give a quantity where you know the
number: each `quantity: null` type adds up to one list per item it can hold. A solved
model goes on from its `instances` (`solve(solved)`), and `with_initial_solution` turns them
into `initial_instances`. The bound for `null` is a rule of thumb (it counts the full
height, not a `max_stack_height`). The quantity is the JSON
model's: a compiled problem (`cl.Container`) is the copies themselves.

### Ways to use it

- **Pallets and rack bays.** One container per pallet or bay, `max_weight` its load
  limit, `max_load_on_top` on what must not be crushed. The solve fills as few as it can.
- **A vehicle's cargo space, in stop order.** One container for the cargo space, the door
  at `x = length`, and each parcel's `unload_order` the number of its stop on the route.
  `unloading_order_cost` then keeps every parcel reachable when its stop comes: nothing
  that leaves later stands between it and the door, or on it. Give `used_length_cost` a
  weight to keep the load at the closed end (loading metres). Where the crew works that
  way, `unloading_policy="reach"` with a `reach_length` lets a later stop's box stand within
  reach in front of an earlier one, `manual_unload` lets a light parcel ride on top of an
  earlier stop's, and `stop_zones` give each stop a band of the floor; each container's
  `unloading_violations` lists the pairs still in the way, to warn the crew.
- **Stacking rules and balance.** `bottom_only` keeps a heavy or liquid item on the floor,
  `max_stack_layers` caps how many items stand in a column through an item (the "stack no
  more than n high" printed on a carton), `max_stack_height` keeps the load within a hand's
  reach, and `stacking_rules` forbid one kind of item on another (chemicals on food).
  `max_offset_length` and `max_offset_width` put a hard limit on how far a load's centre of
  gravity may lie off the centre, which `load_balance_cost` only prefers.
- **Axle loads.** Give a truck's cargo space its two `axle_groups` (and its `tare_weight`)
  and `axle_load_cost` keeps every group within its `max_load` at departure and after each
  stop's items are unloaded; `axle_loads` reports the loads stage by stage.
- **Which goods where.** `allowed_containers` sends chilled goods only to containers tagged
  `reefer` (or to named ones), and `segregation_rules` keep classes apart: hazardous goods
  and food not in one container, or a distance between them.
- **More than fits.** When not everything fits, `priority` says what to leave out first, and
  `optional` marks what may be left out at a soft cost (fillers, next-day goods). A
  `group_rules` entry keeps an order whole or out (`all_or_none`) and in one container
  (`single_container`).
- **Cartons from a catalog, a fleet of vehicle types.** List each carton size or vehicle
  type once with its `cost` and a `quantity`: None for as many as needed (a carton catalog),
  n for the vehicles of a type you have. Listing one container per carton, as before,
  still works. `used_container_cost` is then the price of the cartons
  chosen, and the solve returns the cheapest ones that hold the order. Several orders in
  one request: give each order's items a `group`, and `group_split_cost` keeps an order
  in one carton where it fits.
- **Cartons by their freight.** Give the cartons a `dim_divisor` (and a `tare_weight`, the
  carton's own weight), the problem the carrier's `rate_tables`, and pick `shipping_cost`
  with a weight: each carton in use then costs the price of what it bills, the weight
  packed in it or its size, whichever is more, and the solve weighs that exact freight
  against the cartons' `cost` (no estimate of the packed weight). Every carton reports
  its `billed_weight` and `shipping_cost`, the problem the total.

## Domain (sequence shape)

- `Container.items` is the only decision variable: the item indices in loading order.
  Every item is in exactly one container's list once a solve returns.
- The **decoder** turns a container and its list into positions. It keeps the corners an
  item may be put at ("points"; an empty container has one, its origin). The next item of
  the list goes to the first point, in (x, z, y) order (from the closed end towards the
  door, then up, then across), at which one of its allowed orientations is *feasible*:
  inside the container, overlapping no placed item, and with at least
  `min_support_ratio` of its base on the floor or on the tops of placed items. Of the
  orientations feasible there it takes the one that divides the free room best (the most
  axes along which the room up to the next item or wall is a whole multiple of the item's
  size, so equal items line up into full rows and layers); of equals, the lowest, then the
  one that reaches less far towards the door. A placed item covers some points and adds
  up to six: its three far corners, each slid back along the two other axes until it
  meets an item or a wall.
- An item for which no point works is **unplaced**. It stays in its list, changes nothing
  for the items after it, and `unplaced_item_cost` counts it. The search moves it to
  another container or to another place in the order.
- **Optional items and the weight limit.** An `optional` item whose weight would put the
  items placed so far in its container above `max_weight` is left out, wherever there is
  room: the only place where the decoder reads a weight limit.
- **Allowed containers.** An item in the list of a container its `allowed_containers`
  leave out finds no place there, and counts as unplaced (an `optional` one as an optional
  item left out: for it, the allowed containers or none).
- **Floor and height.** A `bottom_only` item is tried only at points on the floor, and
  nothing is placed above a container's `max_stack_height`: where there is no such room,
  the item is unplaced.
- **Unloading orders, load limits and stacking rules.** When items set an `unload_order`,
  a `max_load_on_top`, a `max_stack_layers` or a `stack_group` the `stacking_rules` name,
  a place is also judged by what it would break. It *blocks* when the item would stand in
  the way of a placed item that leaves earlier (between it and the door, or above it), or
  have a placed item that leaves later in its own way; it *breaks a stacking limit* when
  the item's weight, passed down through what it stands on, would put more on a placed
  item than its `max_load_on_top`, when it would stand on an item (or have one stand on
  it) against a stacking rule, when it would stand closer to a placed item than a
  segregation distance between their classes, or when it would make a column taller than its own
  `max_stack_layers` or that of an item under it (columns as the decode builds them: a
  box that ends under another's overhang is not seen carrying it, as for the load
  limits, while the cost counts it). The item goes to the first point where an
  orientation does neither. An item with an `unload_order` prefers, among those, a place
  within the depth its stop's items already reach (the largest x + length of a placed
  item of the same stop), so that a stop fills the cross-section it has started before it
  goes deeper; it also takes, of the orientations feasible at its point, the shallowest
  along x first (then the one that divides the room best), so that a stop builds a thin
  wall across the space and not a long row. So a list in stop blocks (what leaves last
  first) comes out with each stop in front of the later ones wherever the room allows.
- **When every place breaks something**, the decoder weighs it by the weights of the
  solve: the first place that only blocks costs `unloading_order_cost`'s weight per pair
  it adds (and `stop_zone_cost`'s if it lies outside the item's stop zone); the first that breaks a stacking limit costs `stacking_load_cost`'s weight per
  unit of weight over a `max_load_on_top`, `stacking_rule_cost`'s weight if it breaks a
  rule or a layer limit, `segregation_cost`'s if it stands too close to another class, and
  its pairs; leaving the item out costs `unplaced_item_cost`'s weight times its `priority`
  (`optional_item_cost`'s for an `optional` item, a soft cost, so an optional item stays
  out rather than break anything hard). The cheapest wins, level by level; of equal costs, blocking before a stacking
  limit before leaving out. At the default weights an item therefore blocks one earlier
  item rather than stay out, but stays out rather than block two or put more than one unit
  of weight over a `max_load_on_top`; a broken rule, layer limit or segregation distance
  costs as much as leaving the item out, so the item is placed; with the weights a warehouse system sends (an unplaced item
  1,000, a pair 10, 1 per gram) it blocks up to 100 pairs, or overloads by up to 1 kg,
  rather than stay out. A constraint left out of the selection weighs nothing; a rule,
  layer limit or segregation distance counts once per place, however many it breaks; and
  each pick counts as linear in its raw cost, whatever its exponent, offset or clip. The
  weights are those of the last solve (the defaults on a problem never solved), and
  `calculate_score` and `constraint_costs` keep them, whatever selection the latter is
  given. They are not part of the JSON model: `to_core()` starts from the defaults, so a
  model solved under other constraints is placed again as that solve placed it by a solve
  of no steps with the same constraints (`time_limit_seconds=0`), not by
  `calculate_score`. This follows the items' facts, whether or not
  `unloading_order_cost`, `stacking_load_cost` and `stacking_rule_cost` are in the
  selection; a model that sets one of their inputs without its cost is refused anyway
  ([Parameters and their costs](#parameters-and-their-costs)).
- The decode reads the sizes, the rotations, `min_support_ratio`, `max_stack_height`,
  `bottom_only`, the unloading orders, `manual_unload`, `reach_length`, `stop_zones`, the weights, the load limits, the layer limits and
  the stacking rules, `allowed_containers`, the segregation distances, `optional` and, for
  optional items, the containers' `max_weight`,
  and nothing of the balance limits or the groups. Whatever it does, every constraint is a cost computed on its result. So a hard
  cost of 0 means every one of them holds, and a solve that cannot reach 0 still returns a
  loading, with what is broken counted.

`calculate_score(problem)` decodes every container, scores at the default weights and
writes the derived fields (`update_placements(problem)` writes them without scoring): per item
`container` (an index, -1 = not placed), `sequence`, `x`, `y`, `z` and the placed size; per
container `placed_items`, `unplaced_items`, `loaded_weight`, `loaded_volume`,
`used_length`, `fill_ratio`, `axle_loads` and `unloading_violations`. Every solve leaves them current.

## Constraints

The score is the engine's `Score` type as it is, with no mapping.

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `unplaced_item_cost` | `UnplacedItemCost` | hard | 1 | per container: the priorities of the items of its list the decoder could not place, optional ones aside (the count while every priority is 1) |
| `container_weight_cost` | `ContainerWeightCost` | hard | 1 | per container: the weight of its list above `max_weight` (0 without a limit) |
| `stacking_load_cost` | `StackingLoadCost` | hard | 1 | per container: over its placed items with `max_load_on_top`, the weight resting on the item above that limit, rounded up per item |
| `stacking_rule_cost` | `StackingRuleCost` | hard | 1 | per container: the pairs (a, b) of placed items where a stands on b and a stacking rule forbids a's `stack_group` on b's, plus, over the placed items with `max_stack_layers`, the layers the tallest column through the item has beyond that limit |
| `unloading_order_cost` | `UnloadingOrderCost` | hard | 1 | per container: the pairs (a, b) of placed items with `unload_order(a) < unload_order(b)` where b blocks a |
| `stop_zone_cost` | `StopZoneCost` | hard | 1 | per container: the placed items whose stop has a zone in `stop_zones` and that reach outside it along the length |
| `axle_load_cost` | `AxleLoadCost` | hard | 1 | per container with axle groups: at the worst stage (departure, or after a stop's items are off), what the two groups carry above their `max_load`, each rounded up, added; 0 for one with no placed item |
| `segregation_cost` | `SegregationCost` | hard | 1 | per container: the pairs of its placed items whose classes a rule keeps out of one container, plus the pairs whose classes must keep a distance and stand closer than it |
| `balance_limit_cost` | `BalanceLimitCost` | hard | 1 | per container: how far the placed items' centre of gravity lies from the container's centre beyond `max_offset_length` (in percent of half the length) plus beyond `max_offset_width` (in percent of half the width), each rounded up to a whole percent |
| `used_container_cost` | `UsedContainerCost` | soft | 1 | per container: its `cost` when it holds a placed item |
| `optional_item_cost` | `OptionalItemCost` | soft | 1 | per container: the priorities of the optional items of its list that found no place |
| `used_length_cost` | `UsedLengthCost` | soft | 0 (opt-in) | per container: `used_length`, the largest `x + placed_length` |
| `load_balance_cost` | `LoadBalanceCost` | soft | 0 (opt-in) | per container: the distance of the load's centre of gravity from the container's centre in the x-y plane, in thousandths of the half-diagonal |
| `shipping_cost` | `ShippingCost` | soft | 0 (opt-in) | per container holding a placed item: the price, in the rate table of its zone, of its billed weight, max(`loaded_weight` + `tare_weight`, ceil(volume / `dim_divisor`)); 0 without rate tables |
| `group_split_cost` | `GroupSplitCost` (global) | soft | 1 | over the groups: the containers whose list holds one of its items, beyond the first |
| `incomplete_group_cost` | `IncompleteGroupCost` (global) | hard | 1 | over the groups whose rule sets `all_or_none`: the smaller of the items placed and the items left out |
| `single_container_cost` | `SingleContainerCost` (global) | hard | 1 | over the groups whose rule sets `single_container`: the containers holding a placed item of the group, beyond the first |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per container: items the reference plan loaded there that are now in another container's list or in none, plus `predecessor_weight` per item whose predecessor in its loading order changed (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

Every constraint is flippable (`level="hard"` / `level="soft"`, or `Level.HARD` /
`Level.SOFT`; `level="medium"` raises `ValueError`, the domain has no medium level), none
is a reward, and fourteen of the seventeen are scored by default (`default_enabled`):
`used_length_cost`, `load_balance_cost` and `shipping_cost` weigh 0 until a selection gives
them a weight. `disruption_cost`, last, is not one of the seventeen: it is in no default set
and is scored only when picked with a reference plan.
`container_loading.constraint_info()` reports exactly this table from the C++ components
(`kDefaultLevel` / `kDefaultWeight`). The unit constraints come first in
`list_constraints()`, the three globals last (`disruption_cost` is not in it). An item in no
list contributes nothing.

What the raw costs mean exactly:

- **Stacking load.** An item passes its own weight plus the load on it down to the items
  right under it, shared by contact area; an item on the floor passes it to the floor.
  The load on an item is what arrives from above. Two bases side by side under one box of
  9 kg carry 4.5 kg each. `max_load_on_top=0` means nothing may stand on the item.
- **Unloading order.** b blocks a when it stands between a and the door (at or beyond
  a's far end along x, overlapping a across and in height) or above a (at or above a's
  top, overlapping a in the floor plane). Items without `unload_order` are in nobody's
  way and wait for nobody; items of the same stop do not block each other. Under
  `unloading_policy="reach"`, b between a and the door does not count when it lies wholly
  within `reach_length` of a's far end (`b.x + b.placed_length <= a.x + a.placed_length +
  reach_length`); b above a does not count when b has `manual_unload`. Every pair that
  counts is listed in its container's `unloading_violations`.
- **Stop zones.** With `stop_zones`, every container's length is cut from the door inwards:
  the first zone listed is `[length - its length, length]`, the next ends where that one
  starts, and the last runs back to 0 whatever its length (so the decoder, which fills
  from the closed end, can always reach it; a zone that would start before 0 starts at
  0). A placed item whose `unload_order` has a zone costs 1 when its x-range is not inside
  that zone; items of stops without a zone cost nothing. The decoder treats a place outside
  the zone like one that blocks: it prefers a place inside, and weighs one outside by
  `stop_zone_cost`'s weight.
- **Stacking rules.** a *stands on* b when a's base is at b's top and the two overlap in the
  floor plane, however little. A rule `{"top": "chemicals", "bottom": "food"}` counts every
  such pair with a chemicals item on a food item, one each; an item on two forbidden items
  counts two. The direction is the one named: food on chemicals is allowed unless a rule
  says otherwise, and a group may be forbidden on itself. An item without a `stack_group`,
  or with one no rule names, breaks no rule.
- **Layers.** An item's layer is 1 on the floor, else one more than the highest layer of
  the items it stands on. The column through an item is its layer plus the tallest chain of
  items standing on it, one on the other: a box at layer 2 with two more stacked on it is
  in a column of 4. An item with `max_stack_layers` counts the layers of that column beyond
  its limit: 3 boxes in a column, the bottom one allowing 2, cost 1; the bottom one
  allowing 1 cost 2. An item across two others tops both columns.
- **Balance limit.** The centre of gravity is the placed items' weights times their centres
  in the floor plane, as for `load_balance_cost`. Along x its distance from the
  container's centre is taken as a share of half the length, across as a share of half the
  width; what lies beyond `max_offset_length` (`max_offset_width`) counts in percent,
  rounded up (a millionth of a percent over is not counted, so a limit such as 0.3,
  which is not exact in binary, holds where it is met exactly). One item of 400 x 400 in
  the corner of an 800 x 800 floor is 0.5 off along both axes: with `max_offset_length=0.2`
  it costs 30. The decoder loads from the closed end, so a load that reaches only part of
  the length sits towards it whatever the order: an even load over the first half of the
  length is 0.5 off along it. The search can move heavy items further in, not the load
  as a whole; for a part load, give the limit across only, or let `load_balance_cost`
  prefer the centre. One percent costs as much as an unplaced item at the default weights;
  give `BalanceLimitCost` a lower weight where the limit should give way to a box left
  out.
- **Axle loads.** The lever rule with two supports: a placed item of weight w whose middle
  along x is at x puts w (r - x) / (r - f) on the front group (at f) and the rest on the
  rear one (at r); an item behind the rear group lifts the front. Each group adds its
  `empty_load`, or its share of `tare_weight` taken at the middle of the cargo space (0
  without either; the two ways are not mixed, and a `tare_weight` without axle groups does
  nothing). A truck 10 long with groups at -2 and 8 and a
  load of 100 with its middle at 1 carries 70 on the front and 30 on the rear. The loads are
  checked at departure and after each stop in increasing `unload_order` (its items taken
  off; items without an order stay to the end), and the worst stage counts: the sum over the
  two groups of what lies above `max_load`, each rounded up to a whole weight unit (a load
  computed to exactly its limit is not counted over it: about 1e-11 of the numbers the loads
  come from is tolerated for rounding). A share that falls below 0 (a group lifted) or
  below what a steer axle needs is not a violation here: `axle_load_cost` 0 says no group is
  overloaded, not that the distribution is good. The groups are listed front first by
  convention; only the order of the loads in `axle_loads` follows it. A container
  with no placed item costs nothing. Exactly two groups or none: with three or more the
  loads are not fixed by statics alone (the springs share them), so model a tandem or tridem
  as one group at its middle with its combined limit. For a semitrailer the front group is
  the kingpin, the tractor's own axles left out. The decoder does not look at axle loads; the
  search moves heavy items in its loading orders, and only that, so a load far too heavy for
  the front group with nothing light to put before it stays over.
- **Segregation.** Two placed items in one container whose `segregation_class`es a rule
  without a `distance` names count one pair, whatever stands between them. With a
  `distance`, they count when the gap between their footprints is less than it: the larger
  of the gaps along x and across (two boxes in line 500 apart along x and overlapping
  across are 500 apart; stacked or touching, 0). Of two rules for one pair of classes, the
  one without a distance holds, else the larger distance. The decoder can steer only among
  the corners the placed items make, so a distance longer than an item it can stand next
  to is met by what goes between.
- **Priorities and optional items.** An unplaced item counts its `priority` in
  `unplaced_item_cost`, or in `optional_item_cost` when it is `optional`. Three items of
  priority 1, 1 and 5 for room for two cost 1 when the solve leaves out one of the first
  two. An optional item is left out where it finds no place or, the decoder's rule above,
  where its weight would take the placed load over `max_weight`; an item that fits is
  placed, so the search leaves one out by putting it where there is no room for it.
- **Group rules.** A group's items are *listed* where a container's list holds them and
  *placed* where they found a place. `incomplete_group_cost` counts, for an `all_or_none`
  group, the smaller of the placed and the left-out items: five items with three placed
  cost 2, with none or all placed 0. All or none is a choice only where the items are
  `optional` (others already count in `unplaced_item_cost`, and taking one more of them out
  only trades one hard cost for the other); the group is left out whole
  by listing it where there is no room, which needs a container that is full.
  `single_container_cost` counts, for a `single_container` group, the containers holding
  a placed item of it beyond the first; an item left out splits nothing. `group_split_cost`
  still counts every group's spread by the lists, softly. A rule with both flags false is
  accepted and does nothing.
- **Shipping cost.** A container that holds a placed item bills the weight of its placed
  items plus its `tare_weight` (the carton's own weight; 0 when unset), or its dimensional
  weight `ceil(length x width x height / dim_divisor)` when that is more (only the weight
  without a `dim_divisor`). The price is that of the first break of its zone's table whose
  `max_weight` is at least the billed weight: with breaks of 2,000 at 3,000 and 5,000 at
  4,000, a carton of 300 x 200 x 200 with a divisor of 6,000 (dimensional weight 2,000)
  bills 2,000 with 1,800 packed and a tare of 200, and costs 3,000; with 2,500 packed it
  bills 2,700 and costs 4,000. An unplaced item (an optional one left out too) is not
  packed and not billed. A container with no placed item costs nothing. **Above the top
  break**: the engine refuses a problem where a container could bill more than its table
  covers, before it solves: its dimensional weight, or the weight of the items allowed in
  it (at most its `max_weight`) plus its tare (`ValueError` naming the container and the
  `max_weight` that would do; give the cartons a `max_weight` of at most the top break
  minus their tare, or extend the table). Only a load above its `max_weight`, which
  `container_weight_cost` already counts, can then pass the top break; it is priced at the
  top break. `shipping_cost` shares the soft level with `used_container_cost`: its weight
  says what one unit of money is worth against one unit of `cost`, so with both in the
  same money, weight 1 minimises cost plus freight. The moves that compare containers
  (`SwitchContainerMove`, and the construction's order of the empty ones) weigh the two
  the same way once `shipping_cost` is picked with a weight and there are rate tables, and
  compare the `cost` alone otherwise.
- **Container weight** counts the whole list, an unplaced item included: what the solve
  gave to a container belongs to it. An unplaced `optional` item is the exception: it is
  out of the load, and its weight with it. `loaded_weight` is the weight of the placed items
  only, so a container whose `loaded_weight` is within `max_weight` can still cost here
  when it has `unplaced_items`. An item too large for every container therefore also
  adds its weight to the list that holds it.
- **Used container.** A container whose list holds only unplaced items is not in use.
- **The hard costs are in different units.** `unplaced_item_cost` counts items (times
  their priority), `incomplete_group_cost` items, `single_container_cost` containers,
  `unloading_order_cost` and `segregation_cost` count pairs, `axle_load_cost` weight units, `stacking_rule_cost` pairs and layers,
  `balance_limit_cost` percent, and `container_weight_cost` and `stacking_load_cost`
  count weight units (grams in the guide's examples). With the
  default weights one gram over a limit weighs as much as one unplaced item, and a 10 kg
  box on an item with `max_load_on_top=0` as much as 10,000 unplaced items. A solve that
  cannot reach hard 0 therefore leaves boxes out rather than overload a container or crush
  one. To trade differently, reweight in the `constraints` of `solve`: e.g.
  `UnplacedItemCost(weight=1000)` makes one unplaced item weigh as much as a kilogram over.
- **Group split** counts where the lists put the items, placed or not.

### Parameters and their costs

`max_weight`, `max_load_on_top`, `unload_order`, `group`, `max_stack_layers`,
`stack_group`, `stacking_rules`, `segregation_class`, `segregation_rules`, `axle_groups`,
`tare_weight` (`axle_load_cost`, or with rate tables `shipping_cost`), `manual_unload`,
`unloading_policy`, `stop_zones`, `rate_tables`, `dim_divisor`, `zone`,
`max_offset_length`, `max_offset_width`, `priority`
(either `unplaced_item_cost` or `optional_item_cost` will do), `optional`
(`optional_item_cost`: without it an optional item left out would count nowhere) and a
group rule's `all_or_none` and `single_container` act only through their cost (a `stack_group` no rule names too: it is refused without
`stacking_rule_cost` all the same).
A model that sets one of them while its constraint selection leaves that cost out is
refused with `ValueError` naming the field and the cost to add; a pick at weight 0
counts. `models.parameter_uses(model)` lists the fields an input sets, and
[Parameters and their costs](../README.md#parameters-and-their-costs) has the table for
every use case. It is checked where the input is the JSON model (`solve_request`,
`solve(model)`); a compiled problem is solved as given. The sizes, `rotations`,
`min_support_ratio`, `bottom_only`, `max_stack_height`, `allowed_containers` and `tags`
are the decoder's and hold under every selection; `cost` is `used_container_cost`'s own scale.

### Scoring and the Python API

- **No weights on the problem.** `ContainerLoadingProblem` and
  `ContainerLoadingProblemModel` carry no constraint weights (`extra="forbid"`). Weights
  come only from constraint selections; the defaults are the components'.
- **One scoring path.** A solve without `constraints` scores with the default assembly,
  the same components a selection picks from; there is no hand-written incremental
  calculator beside it. `ScoreCalculator` (`cpp/cl/score/calculation/score_calculator.hpp`) is the
  full recompute the assembly is checked against, and what scores the solution a default
  solve returns. So `solve(problem)` and `solve(problem, constraints=get_constraints())`
  run the same search and return the same loading.
- **`SolverConfig`** has the engine knobs (`stop.time_limit_seconds`, `stop.step_limit`,
  `stop.unimproved_*`, `stop.target_score`, `run.parallel_solver_count`,
  `acceptance.late_acceptance_size`, the `perturbation` and `ruin_recreate` groups, the move
  weights `moves.relocate_weight`, `moves.list_swap_weight`, `moves.two_opt_weight` and
  `moves.or_opt_weight`, `construction.first_fit_decreasing`,
  `custom_moves.empty_container`, `custom_moves.empty_container_candidates`,
  `custom_moves.repack`, `custom_moves.switch_container`, `custom_moves.stop_order`,
  `selection.nearby_probability`, `selection.nearby_size`, `run.on_new_best`, `run.full_assert`). Zero budget is
  `stop.time_limit_seconds = 0`; a fixed number of steps is `stop.step_limit = N`.
- **Exponent granularity.** The engine shapes a unit constraint per unit and a global on
  its total. The units are containers: the fourteen per-container constraints are shaped per
  container (two overloads of 3 and 4 at exponent 2 cost 9 + 16, not 49), and the three
  globals shape their one total.
- **`constraint_costs()` shape.** The standard C++-package dict `{name: {costs, weight,
  exponent, offset, clip, global, level, reward, level_flippable, name, label,
  default_weight, default_level}}`. The fourteen per-container constraints list one cost per
  container, an empty one included; the three globals are `[total]`. Hard costs are
  rounded per container, as the engine does. Six are scoped, and their entries name the
  containers they evaluate as `units`: `stacking_rule_cost` every container when an item
  sets `max_stack_layers` or a `stack_group` a rule names, else none, and
  `balance_limit_cost` the containers with a `max_offset_*`, `segregation_cost` every
  container when some item's class is named by a rule, else none, `axle_load_cost` the
  containers with axle groups, `optional_item_cost`
  every container when some item is optional, else none, and `shipping_cost` every
  container when there are rate tables, else none. A problem that uses none of them
  pays nothing for them per move; the two group-rule globals cost nothing per move either
  without a rule that sets a flag.
- **Core checks.** Building, scoring or solving a core problem refuses a
  `min_support_ratio` outside (0, 1], a repeated id, a size outside 1..1,000,000, a weight
  outside 0..1,000,000,000, a negative `max_weight`, `max_load_on_top` or `cost`, a
  `max_stack_layers` outside 1..1,000,000,000, a `max_stack_height` outside 1..1,000,000, a `max_offset_*`
  outside 0..1, a stacking rule with an empty group, a `priority` outside 1..1,000,000, a
  group rule for no item's group or a group ruled twice, `allowed_containers` naming no
  container's id or tag, a segregation rule without a class or with a distance outside
  1..1,000,000, axle groups that are not two or stand at one place, a negative axle limit,
  empty load or tare, a `dim_divisor` outside 1..2^62, a container `zone` without rate
  tables or without its table, a rate table without breaks, given twice for one zone, with
  breaks not strictly ascending or a negative price, a container that could bill more than
  its table's top break (see Shipping cost above), an item listed twice and items
  without a container (`ValueError`; the pydantic model refuses
  the same). The bounds keep a volume inside 64 bits.
- **The lists a problem comes with are the starting point.** A solve keeps them and
  constructs only the items in no list; `time_limit_seconds=0` returns the construction.
- **Constraints path.** `solve(..., constraints=...)` is single-start
  (`parallel_solver_count` is ignored there, as in bin packing).
- `problem.items[i]` and `problem.containers[i]` return copies (as in every C++ package):
  write loading orders with `problem.set_loading([...])`; `problem.loading()` reads them.
  `problem.score` is read-only (set by `calculate_score` / `solve`).

### Offsets and repeated picks

Every constraint takes the knobs `weight`, `level`, `exponent` and, keyword-only,
`offset` and `clip`, and may be picked several times. A raw cost `x` (per container for
the fourteen unit constraints, the one total for each of the three globals) is shaped as
`sign(x) * max(0, |x| - offset) ** exponent` (`clip=True`, the default) or
`(x - offset) ** exponent`, sign-preserving (`clip=False`, which lowers the penalty of
every container below the offset, an empty one included); `offset=0` is the plain power
shaping. `clip=False` with an offset is refused on hard, because hard 0 must mean no
violation. On `stacking_rule_cost`, `balance_limit_cost`, `segregation_cost`, `axle_load_cost`, `optional_item_cost` and `shipping_cost`, `clip=False` shifts only the
containers they evaluate (the `units` of their `constraint_costs()` entries). Each pick is its own instance with its own knobs, its level included, and the
instances add up:

```python
from optimaru.container_loading.constraints import UsedLengthCost, get_constraints

cl.solve(problem, constraints=[
    *get_constraints(),                        # the defaults
    UsedLengthCost(weight=0.01, offset=1000),  # + 0.01 per mm a load reaches beyond 1 m
])
```

`cl.constraint_costs(problem, picks)` takes the same picks (the second keyed
`used_length_cost#2`).

## Search

First fit decreasing by decode builds the start; late acceptance then works on the
loading orders with the engine's sequence moves (relocate, swap, Or-opt, 2-opt), its
adaptive ruin-and-recreate kicks, and four moves of the domain
(`optimaru/container_loading/cpp/cl/move/custom/`).

- **Construction** (`construction.first_fit_decreasing`,
  `cpp/cl/construct/construction.hpp`). The items no list holds go in this order: with
  unloading orders, what leaves last first; the `optional` items after the others and the
  higher priorities first, so that what room runs short for is what matters least (this
  ranks above `bottom_only`: a stackable item of a higher priority may take the floor
  first); the `bottom_only` items before the others, so
  that they find the floor free; the items with a `max_load_on_top` after all the others,
  so that they end up on top; then group by group, the group with the most
  volume first; inside a group largest first, by volume, then by base area. Each goes
  into the first container that *takes* it: one whose weight limit holds and whose decode,
  with the new item added, leaves no more items unplaced than before, no more weight on an
  item than it carries, no more items in the way of an earlier stop and no more stacking
  rules, layer limits or segregation rules broken. Only the containers its
  `allowed_containers` name are tried.
  Containers are tried in this order: those that already hold an item of the item's
  group, the other containers in use, then the empty ones, cheapest per volume first (with
  `shipping_cost` picked and rate tables, by their `cost` and the shipping price of their
  tare or dimensional weight, weighted as the solve weighs them). An
  item no container takes goes to the one with the most free volume. It is
  deterministic.
- **`EmptyContainerMove`** (`custom_moves.empty_container`,
  `custom_moves.empty_container_candidates`). `used_container_cost` is a step function: a
  container stops costing only once its last item has left, which no single-item move can
  show the acceptor. This move takes one of the least filled containers in use and moves
  its items, largest first, each to the fullest other container that still takes it (as
  above, and the moved item itself must find a place there). What no other container
  takes stays, so the move may be partial: the score
  stays and the source is nearer to empty.
- **`RepackPairMove`** (`custom_moves.repack`). `group_split_cost` is a step function
  too: a group spread over two containers costs the same until its last item has joined
  the others. This move takes the items out of two containers in use and loads them
  again, into those two and, every second time, an empty one as a third. The items are
  dealt out group by group: a group goes whole to the first of the containers with room
  for all of it (a drawn share of its volume, 70 to 100%, and its weight limit), and a
  group none has room for is dealt item by item. Each container's items are then put in
  the construction's loading order and decoded; what finds no place goes on to the next
  container. The groups the two shared come out whole wherever they fit, and when
  everything fits the first container the second is empty. It is made only when every
  load comes out clean (everything placed, no stacking limit, stacking rule, segregation
  rule or unloading order broken).
- **`SwitchContainerMove`** (`custom_moves.switch_container`; used only when the
  containers differ in size, cost, weight limit, `dim_divisor` or `zone`). The load of one
  container goes into empty containers of another kind that cost no more: as it is into
  one, or split, in its order, over several opened cheapest first while together they cost
  no more than the one that is left. It is how a load reaches a cheaper carton, or two
  small ones in place of a large one. "Cost" is the container's `cost`, or, with
  `shipping_cost` picked with a weight and rate tables, its `cost` plus the weighted
  shipping price of the load's weight in it: a carton that costs more but bills less is a
  target too.
- **`StopOrderMove`** (`custom_moves.stop_order`; used only when at least two items set
  an `unload_order`, also for a single container). A vehicle load is one container with
  items for many stops, and the engine's sequence moves know nothing of stops: a relocate
  or a swap mixes the stop blocks, and once mixed a load is rarely put back in order one
  item at a time. This move takes a container whose list holds items with an order, puts
  them back in stop blocks, the latest stop first (items without an order keep their
  places), and makes one change inside one stop's block: an item moved or two swapped,
  or the block ordered afresh by volume, height, base area, depth or at random. A
  container mixed by other moves comes back in blocks; one in blocks tries another way to
  build one stop's wall.
- **Nearby selection by stop** (`selection.nearby_probability`, 0.8, and
  `selection.nearby_size`, 20; used only when at least half the items set an
  `unload_order`, as in a vehicle load). An
  item's nearby items are those of its own stop and the stops next to it, then the
  closest in volume. The move mix relocates and swaps an item next to them most of the
  time, which keeps the blocks, and a ruin-and-recreate kick tries only the places next to
  them where it would otherwise try every place of every list (a decode each).
- **The decode is the cost of a step.** A move changes one or two lists, and each is
  decoded again from the place it changes: item k's place depends on items 0 .. k - 1
  only, so a decode keeps what it needs to go on from any position
  (`cpp/cl/score/calculation/packing.hpp`). The constraints share one decode per container and list
  (`PackingCache`), so fourteen constraints cost one decode, not fourteen.

### How good, how fast

Where the fewest containers is known: containers of 1200 x 800 x 1000 cut into boxes
(sides in steps of 100), which fit back into as many containers as were cut and into no
fewer. Three seeds per row, one thread of an Apple M4 Max, 10 s per solve; where the
seeds differ they are listed in seed order. "Slack" is the share of the volume taken out
again after the cut; "volume needs" is the number of containers the items' volume fills,
rounded up: the optimum without slack, a lower bound with it
([`container-loading-known-optimum`](../../../benchmarks/container-loading/README.md#where-the-fewest-containers-is-known)):

| cut containers x boxes | slack | rotations | items | volume needs | construction | solve |
| --- | --- | --- | --- | --- | --- | --- |
| 4 x 15 | 0% | fixed | 60 | 4 | 6 (1 unplaced) | 5 |
| 4 x 15 | 0% | all | 60 | 4 | 5 | 5 |
| 4 x 30 | 0% | all | 120 | 4 | 5 | 5 |
| 10 x 20 | 0% | fixed | 200 | 10 | 13/13/12 | 12 |
| 10 x 20 | 0% | all | 200 | 10 | 11/12/11 | 11 |
| 20 x 25 | 0% | all | 500 | 20 | 21 | 21 |
| 4 x 15 | 10% | all | 54/55/53 | 4 | 5 | 4 |
| 10 x 20 | 10% | fixed | 178/178/179 | 10/9/10 | 12/11/12 | 10/11/11 |
| 10 x 20 | 10% | all | 178/178/179 | 10/9/10 | 10 | 10 |
| 20 x 25 | 10% | all | 446/449/450 | 19/19/18 | 20/19/19 | 19 |
| 40 x 50 | 10% | all | 1803/1801/1801 | 36/37/37 | 37 | 37 |

A cut container is full to the last unit, which a real load rarely is, and a placement
rule that never looks ahead leaves gaps: without slack the solve needs one container more
than the fewest on the small instances (5 for 4), one or two more on the middle ones (11
or 12 for 10) and one more on the large one (21 for 20). With a tenth of the volume taken
out again it needs what the volume needs or one more, and two more on one seed of the
10 x 20 fixed-rotation row (11 for 9). Most of the result is the
construction's. The search closes a container where a few moves can (every row where
"solve" is below "construction"); on the larger instances it mostly keeps the hard
constraints at 0 and the groups together.

Steps per second on instances of the same kind, one thread (30,000 steps, seed 1, the
median of three solves). A step costs a decode of the lists it touches, so it is the
number of items per container that sets the speed, more than the number of items:

| cut containers x boxes | items | thousand steps per second |
| --- | --- | --- |
| 4 x 15 | 60 | 60 |
| 4 x 30 | 120 | 15 |
| 10 x 20 | 200 | 40 |
| 20 x 25 | 500 | 12 |
| 40 x 50 | 2000 | 3 |

One container holding hundreds of items is the slow case: a decode of a list resumes only
from where the list changes, and each corner the decoder tries is checked against the
boxes near it (the boxes are filed by the height of their tops for the support check, and
along the length once a list has 32 items or more). On two containers of
1200 x 800 x 2000 cut into boxes (10% slack, one spare, 3,000 steps, one run each, the
time including the construction), about 45 items per container ran at 11,600 steps per
second, 90 at 4,500, 180 at 1,500 and 360 at 630 (9,400, 2,800, 770 and 350 before
the decoder filed the boxes). For a trailer of several hundred small parcels, give the
solve time accordingly or group the parcels into larger units first.

**Vehicle loads.** One cargo space, every box's `unload_order` its stop
([`container-loading-vehicle-loads`](../../../benchmarks/container-loading/README.md#vehicle-loads)).
Two kinds of truck: *catalog* trucks carry cartons drawn from nine sizes (a few
pallet-sized crates among them), 85% upright, a tenth with a `max_load_on_top`; whether
every order and limit can be met is not known, but without the orders the engine places
every box of the first four rows. *Cut* trucks are the cargo space cut into one slab per
stop, each slab cut into boxes and half the volume taken out again from the top: the
positions they were cut into meet every order and limit, so hard 0 is reachable. Three
seeds per row, one thread of an Apple M4 Max, the default weights; "pairs" is
`unloading_order_cost`, "unplaced" `unplaced_item_cost`, both per truck, the mean of the
three; before is 0.9.0:

| truck | budget | hard 0 | pairs left | unplaced | first hard 0 (s) |
| --- | --- | --- | --- | --- | --- |
| catalog 2.5t, 12 stops, 120 boxes | 10 s | 0/3 → 1/3 | 338 → 0 | 9.0 → 1.3 | 0.2 |
| catalog 5t, 15 stops, 200 boxes | 10 s | 0/3 → 3/3 | 1003 → 0 | 1.7 → 0 | 0.0/0.2/0.1 |
| catalog 5t, 20 stops, 250 boxes | 30 s | 0/3 → 0/3 | 1401 → 0 | 13.0 → 5.0 | |
| catalog 5t, 25 stops, 220 boxes | 30 s | 0/3 → 0/3 | 1171 → 0 | 4.0 → 6.3 | |
| catalog 5t, 20 stops, 300 boxes | 30 s | 0/3 → 0/3 | 1269 → 0 | 41.7 → 29.7 | |
| cut 2.5t, 10 stops (about 115 boxes) | 10 s | 0/3 → 3/3 | 212 → 0 | 18.3 → 0 | 0.0/0.0/0.4 |
| cut 5t, 15 stops (about 200 boxes) | 30 s | 0/3 → 1/3 | 672 → 0 | 30.3 → 5.0 | 21.2 |
| cut 5t, 20 stops (about 300 boxes) | 30 s | 0/3 → 0/3 | 1729 → 0 | 63.0 → 11.0 | |

With the weights a warehouse system sends (an unplaced item 1,000, an unloading pair 10,
stacking 1 per gram, `load_balance_cost` 1e-4 and `used_length_cost` 1e-6) 7 of the 24
trucks meet every constraint at 30 s (none in 0.9.0). An unplaced item then costs as
much as 100 pairs, so the decoder places a box that blocks up to 100 others rather than
leave it out, and where not everything fits cleanly the solve keeps the boxes in and
leaves pairs: on the three largest rows 3.0 to 15 boxes stay out and 44 to 568 pairs are
left per truck. Where hard 0 comes, it comes within seconds (on the catalog trucks of 15
stops within 1.3 s, on the cut trucks of 10 stops within 0.4 s). What is left is density:
every truck that misses hard 0 at the default weights after 30 s misses it on boxes that
found no place, not on pairs. A stop's front is ragged, every later stop has to stay behind it, and
on the larger trucks the room runs out before the last stops are in; the cut positions
themselves, given to the decoder as a loading order, are not reproduced (the decoder fills
the first hole it meets), and more time helps slowly (cut 5t, 20 stops, over six seeds:
17 boxes out on average at 30 s, 11 at 120 s).

Against an exact model: [`benchmarks/container-loading`](../../../benchmarks/container-loading)
compares the engine with a CP-SAT model that places items freely, 30 s each. On the twelve
instances of up to 15 items CP-SAT proves the optimum and the engine reaches it. On the
four of 32 items the engine uses 4, 5, 5 and 4 containers (4 is the fewest) where CP-SAT,
which proves nothing there, ends on 5.

Groups and stacking limits cost containers, and how many is worth knowing before a
result is called good or bad. The demo made three times as large
(`generate_demo_data(item_count=120, container_count=8)`: 120 boxes for three stores, 27
of them fragile, 3.9 pallets of volume), 200,000 steps, seeds 1 to 3, the same on all
three:

| | pallets | store splits |
| --- | --- | --- |
| as it is | 6 | 3 |
| without the stores (`group`) | 5 | |
| without the limits on the fragile boxes (`max_load_on_top`) | 5 | 3 |
| without both | 4 | |


## Enterprise constraints

These 8 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.container_loading.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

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

`with_initial_solution(problem, solution)` returns a copy of a
`ContainerLoadingProblemModel` whose search starts from `solution`, a solved model or the
same thing as a JSON dict. Containers and items are matched by id: each container's
`initial_items` becomes the `items` it has in the solution, replacing what the problem
had (a type with a quantity takes its `instances` as `initial_instances`; a container whose
quantity changed takes them in the problem's shape), and a container the solution leaves
out starts empty. Items the solution placed
nowhere are constructed around the seeded loading orders; with
`time_limit_seconds=0` a complete solution comes back as it went in. An unknown container
or item, or an item listed twice, raises `ValueError`.

```python
from optimaru.container_loading import with_initial_solution
from optimaru.container_loading.models import ContainerLoadingProblemModel

model = ContainerLoadingProblemModel.from_core(cl.generate_demo_data())
solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
again = cl.solve(with_initial_solution(model, solved), time_limit_seconds=1.0, random_seed=1)
```

A solved model is itself a starting point: `to_core()` loads the `items` (and
`unplaced_items`) a solve filled in, so `cl.solve(solved, ...)` goes on from there, and
`cl.calculate_score(solved.to_core())` is the score it carries when everything is placed.
An unplaced item does not keep its place in the order: it is loaded back after the placed
ones, which stand where they stood, so such a model can only come back with fewer unplaced
items than the solve reported, though not necessarily with a lower hard score: an item
placed now may stand on a fragile item or in front of an earlier stop. `initial_items` is
read only where a container has no `items` yet.

## C++

- `optimaru/container_loading/cpp/cl/model/domain.hpp`: the domain and the
  `optimaru::SolutionTraits` specialization; `model/demo_data.cpp`: the demo
- `optimaru/container_loading/cpp/cl/score/calculation/packing.hpp`: the decoder (`decode`), the
  costs of one decoded container (`unplacedCost`, `optionalCost`, `stackingExcess`,
  `stackingViolations`, `unloadingBlocks`, `balancePerMille`, `balanceExcess`,
  `segregationPairs`, `axleExcess`, and the stages, `axleStages`)
- `optimaru/container_loading/cpp/cl/score/calculation/packing_cache.hpp`/`.cpp`: `PackingCache`, the
  cache of decoded containers
- `optimaru/container_loading/cpp/cl/score/calculation/score_calculator.hpp`: `prepare()` (the fact
  checks, the orientations in the decoder's order, the groups and the stack groups the
  rules name), `updateDerived()` and the full recompute
- `optimaru/container_loading/cpp/cl/score/constraint/`: one component per constraint
  (+ `common.hpp`, which holds the decode the components share);
  `optimaru/container_loading/cpp/cl/constraints.hpp` assembles the default set
  (`defaultConstraints()`)
- `optimaru/container_loading/cpp/cl/construct/construction.hpp`: first fit decreasing by
  decode
- `optimaru/container_loading/cpp/cl/move/custom/`: `empty_container.hpp`,
  `repack_pair.hpp`, `switch_container.hpp`, `stop_order.hpp` (header-only, so the tests
  drive them directly) and what they share, `list_edit.hpp`
- `optimaru/container_loading/cpp/cl/solver.hpp`: the engine wrapper (construction, late
  acceptance, the four moves, adaptive ruin & recreate, parallel starts)
- `optimaru/container_loading/cpp/main.cpp`: the demo

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=container_loading
cmake --build build -j2
ctest --test-dir build --output-on-failure   # cl_test + cl_plugin_test
./build/container_loading/cl_demo            # 5 s solve; checks hard 0 (exit 0)
```

`cl_test`: the decoder by hand (the order of the points, the support rule, the rotations,
which orientation is taken, an item without a place, `bottomOnly`, the stack height, the
stacking rules and layer limits) and on random lists, a third of them with the stacking
facts (every decode a valid loading, checked without the decoder; a decode resumed from
any shared prefix equal to one from scratch), the costs of a decoded container by hand, `PackingCache`, the fact
checks and derived fields, the construction, the four moves (applied, undone, repeated)
and the solver (a `ScoreChecks::Full` solve, a zero budget, parallel starts).
`cl_plugin_test`: the default assembly against the full recompute on random loadings and
over random moves (on problems with every input in use), raw costs by hand for all seventeen
constraints, the catalog, overrides and
partial assemblies, `constraint_totals()`, every move preview against the applied score,
and `ScoreChecks::Full` solves, with repeated and shifted components too.

`tests/container_loading/reference_container_loading.py` checks a solved model without
the decoder, in plain Python: that the positions are a loading (inside, no overlap, enough
support, an allowed orientation) and what every constraint costs on them, the stacking
loads in exact fractions. `test_reference_parity.py` holds the engine to it on random
loadings and on solves.

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **sequence** shape; the domain solver that configures the engine is
`optimaru/container_loading/cpp/cl/solver.hpp` + `optimaru/container_loading/cpp/cl/solver.cpp`.

**Adding a move.** The engine already mixes relocate / swap / 2-opt / Or-opt moves
(weights in `Solver::Config`). `EmptyContainerMove`, `RepackPairMove`,
`SwitchContainerMove` and `StopOrderMove` are defined in `optimaru/container_loading/cpp/cl/move/custom/` and
registered in `registerMoves()` of `solver.cpp`: use them as the template, and give a new
move a case in `cl_test` (g). A move that needs to know whether an item still finds a
place asks a `PackingCache` of its own, as the first three do.

**Changing the construction heuristic.** The domain places every item before the engine
runs (`cpp/cl/construct/construction.cpp`); the engine only fills what is still in no
list, so a different heuristic is a different order or rule there.
`construction.first_fit_decreasing = False` leaves it to the engine's cheapest insertion.

**Changing the placement rule.** The decoder is `decode()` in
`cpp/cl/score/calculation/packing.cpp`. Whatever it does, it has to stay a function of the problem's
facts, the container and the list alone, and of the list's prefix (item k's place may
depend on items 0 .. k - 1 only): `cl_test` (b) checks both on random lists.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one
new constraint through this use case's files in six steps: changed from Python, written
as a component, tested, made cheaper per move, turned on by default and measured.

## Benchmark

[`benchmarks/container-loading`](../../../benchmarks/container-loading) compares this use
case with an OR-Tools CP-SAT model that places items freely, on instances whose fewest
containers is known.
