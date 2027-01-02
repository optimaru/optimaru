# Pickup and delivery with time windows (PDPTW)

Plan which vehicle carries which transport request and in what order, driving as little as possible. A **request** is a pickup and a dropoff that one vehicle serves, pickup first, within the time windows and without ever carrying more than its capacity.

Extends this repository's vehicle-routing translation, itself derived from the Timefold
Quickstarts `vehicle-routing` example (Apache-2.0); see the repository [NOTICE](../../../NOTICE).

Here every job has two stops. For deliveries loaded at the depot, alone or mixed with pickup-and-delivery pairs, use [vehicle routing](../vehicle-routing/README.md#pickups-on-the-route).

## Usage

```python
from optimaru import pickup_delivery as pdp
from optimaru.pickup_delivery.models import DeliveryModel, DepotModel, PdpInput, StopModel, VehicleModel

problem = PdpInput(
    depots=[DepotModel(id="D1", location=(37.5665, 126.9780))],
    vehicles=[VehicleModel(id="V1", capacity=10, start_depot="D1", departure_time=8 * 3600)],
    deliveries=[DeliveryModel(
        id="R1", demand=3,
        pickup=StopModel(id="R1-pickup", location=(37.570, 126.982), service_duration=300),
        dropoff=StopModel(id="R1-dropoff", location=(37.574, 126.975), service_duration=300,
                          max_end_time=12 * 3600),
    )],
)
solution = pdp.solve(problem, time_limit_seconds=2, random_seed=42)     # a PdpSolution
print([stop.stop_id for stop in solution.routes["V1"]])                 # ['R1-pickup', 'R1-dropoff']
print(solution.score, solution.unassigned, solution.total_driving_seconds)
```

`pdp.build_random_instance(request_count=20, vehicle_count=3, seed=7)` makes a problem to try. The keywords of `solve` are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Features

| You want | Use |
|---|---|
| time windows, service times | stop `min_start_time`, `max_end_time`, `service_duration` |
| limits on a vehicle's day | `max_end_time`, `max_travel_time`, `max_route_duration`, `max_stops`, `max_route_radius_meters` |
| fewer or fuller vehicles | `fixed_cost`, `min_load_ratio` |
| real road times, several depots, kinds of vehicle | [depots and travel profiles](python.md#depots-and-travel-profiles) |
| requests that ride together | [request groups](#request-groups) |
| requests a vehicle may not carry, or should | [profile requests](#profile-requests) |
| a request on one vehicle, stops that cannot change | [`required_vehicle`, `pinned_stops`](#starting-from-an-existing-solution) |
| short waiting, compact routes, distance, order age | the [opt-in constraints](#constraints) |
| to know why a request was left out | [`unassigned_reasons`](#why-is-a-request-unassigned) |

## Model

The solver decides each vehicle's stops and their order. A request it cannot serve stays in `unassigned`.

Times are whole seconds from a common day start (`8 * 3600` = 08:00). Every vehicle, request and stop id must be unique.

| Request (`DeliveryModel`) | Default | Meaning |
|---|---|---|
| `demand` | required | what it takes of the capacity between pickup and dropoff |
| `pickup`, `dropoff` | required | the two stops: `id`, `location` (latitude, longitude), and the three below |
| stop `min_start_time`, `max_end_time` | 0, 86400 | service starts no earlier and should end no later |
| stop `service_duration` | 0 | seconds at the stop |
| `required_vehicle` | None | the vehicle it must ride |
| `group` | None | requests that ride together |
| `order_time` | 0 | when it was placed; read by `squared_order_age_cost` |

| Vehicle (`VehicleModel`) | Default | Meaning |
|---|---|---|
| `capacity` | required | the most it carries at any one moment. Over a day it can serve more |
| `start_depot` | required | where its route starts |
| `end_depot` | None | where it ends. None is an **open route**: it ends at the last stop, and no way back is driven or counted |
| `departure_time` | 0 | when it leaves |
| `profile` | `"default"` | the travel profile it drives on |
| `max_travel_time`, `max_route_duration` | 0 | the most driving, and the most time from departure to route end, in seconds; 0 = no limit |
| `max_end_time` | 0 | when its route must have ended; 0 = no limit |
| `max_stops` | **20** | the most stops, a request counting as two; 0 = no limit |
| `max_route_radius_meters` | 0 | the farthest a stop may lie from the start depot, in a straight line; 0 = no limit |
| `min_load_ratio` | 0 | the share of its capacity a used vehicle should deliver, 0 to 1 |
| `fixed_cost` | 0 | soft cost of using it at all |
| `initial_route`, `pinned_stops` | [], 0 | [where the search starts](#starting-from-an-existing-solution), and how many leading stops of it cannot change |

The default of 20 stops is the JSON model's. A compiled `Vehicle` has no cap.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
| --- | --- | --- | --- | --- |
| `vehicle_capacity_cost` | `VehicleCapacityCost` | hard | 1 | per vehicle: the **running load** above the capacity, summed over the stops where it persists |
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per vehicle: time-window lateness (arrival + service past the stop's `max_end_time`), in whole minutes rounded up |
| `travel_time_cost` | `TravelTimeCost` | soft | 1 | per vehicle: driving seconds, the leg to the end depot included |
| `travel_distance_cost` | `TravelDistanceCost` | soft | 0 (opt-in) | per vehicle: driving meters over the same legs, from the distances of the vehicle's travel profile |
| `max_travel_time_cost` | `MaxTravelTimeCost` | hard | 1 | per vehicle: driving seconds above `max_travel_time` (0 = no limit) |
| `max_route_duration_cost` | `MaxRouteDurationCost` | hard | 1 | per vehicle: route duration seconds above `max_route_duration` (0 = no limit) |
| `vehicle_max_end_time_cost` | `VehicleMaxEndTimeCost` | hard | 1 | per vehicle: seconds the route ends after the vehicle's `max_end_time` (0 = no limit) |
| `max_stops_cost` | `MaxStopsCost` | hard | 1 | per vehicle: stops above `max_stops`, a request counting as two (0 = no cap) |
| `max_route_radius_cost` | `MaxRouteRadiusCost` | hard | 1 | per vehicle: meters the farthest stop lies beyond `max_route_radius_meters` from the start depot (0 = no limit) |
| `enclosing_circle_radius_cost` | `EnclosingCircleRadiusCost` | soft | 0 (opt-in) | per vehicle: radius in meters of the smallest circle around its stops (0 with fewer than two) |
| `min_capacity_utilization_cost` | `MinCapacityUtilizationCost` | soft | 1 | per used vehicle: demand short of `capacity * min_load_ratio` (0 = no target) |
| `route_duration_cost` | `RouteDurationCost` | soft | 0 (opt-in) | per used vehicle: seconds from departure to the route end |
| `latency_cost` | `LatencyCost` | soft | 0 (opt-in) | per vehicle: seconds from departure to each stop's arrival, summed |
| `squared_order_age_cost` | `SquaredOrderAgeCost` | soft | 0 (opt-in) | per vehicle: squared seconds from each request's `order_time` to the end of its dropoff (the pool charges a dropoff as finishing at 3600 s) |
| `vehicle_fixed_cost` | `VehicleFixedCost` | soft | 1 | per used vehicle: its `fixed_cost` |
| `pinned_stops_cost` | `PinnedStopsCost` | hard | 1e12 | per vehicle: leading positions that do not hold its `pinned_stops`, in order |
| `required_vehicle_cost` | `RequiredVehicleCost` | hard | 1000 | per list: bound requests off their `required_vehicle`: 1 when unassigned, 2 on another vehicle |
| `profile_forbidden_request_cost` | `ProfileForbiddenRequestCost` | hard | 1000 | per vehicle: stops of requests its travel profile lists in `forbidden_requests` (a whole request counts 2); always scored ([Profile requests](#profile-requests)) |
| `profile_preferred_request_cost` | `ProfilePreferredRequestCost` | soft | 300 | per vehicle: stops of requests some vehicle's profile lists in `preferred_requests` and its own does not (a whole request counts 2) |
| `paired_request_cost` | `PairedRequestCost` | hard | 1000 | requests routed only half (one stop in a route, the other not) |
| `same_vehicle_cost` | `SameVehicleCost` | hard | 1000 | requests whose pickup and dropoff ride different vehicles |
| `pickup_before_dropoff_cost` | `PickupBeforeDropoffCost` | hard | 1000 | requests whose dropoff comes before the pickup in one route |
| `request_group_cost` | `RequestGroupCost` | hard | 1000 | grouped requests that are not where most of their `group` is: on another vehicle, or unassigned while the others ride ([Request groups](#request-groups)) |
| `unassigned_requests_cost` | `UnassignedRequestsCost` | medium | 1 | service minutes (pickup plus dropoff, rounded down, 1 per request at least) of the requests left entirely unrouted |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per vehicle: stops (pickups and dropoffs) its reference route held that are on another vehicle or unassigned, plus `predecessor_weight` per stop whose predecessor changed ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All with a weight above 0 are on by default. Those with weight 0 are opt-in: give them a weight. The limits cost nothing while their field is 0. Each constraint can be hard, medium or soft (`level=`), and none is a reward.

Weights, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here the knobs shape each vehicle's cost, and the single total of the three coupling constraints, `request_group_cost` and `unassigned_requests_cost`. With `clip=False` an idle vehicle counts too. The unassigned requests are priced only by `required_vehicle_cost`, `squared_order_age_cost` and `unassigned_requests_cost`.

```python
from optimaru.pickup_delivery.constraints import TravelTimeCost, get_constraints

solution = pdp.solve(problem, time_limit_seconds=2, constraints=[
    *get_constraints(),                                        # the defaults
    TravelTimeCost(weight=0.001, exponent=2, offset=7200),     # + 0.001 x (seconds beyond 2 h)^2
])
```

- `max_end_time_cost` is a stop's window, `vehicle_max_end_time_cost` the vehicle's own end.
- `squared_order_age_cost` measures age, not lateness. It squares inside the raw cost, so `exponent=2` gives a 4th power.
- The weights of 1000 and 1e12 only order the repairs: any hard cost already means infeasible. A pinned stop never gives way to another rule.

**The medium level.** `unassigned_requests_cost` sits between hard and soft: serving a request always beats driving less. The engine adds it to soft as `medium * 10^9 + soft`. `constraint_costs()` says so in `medium_fold`, and `constraints.score()` folds the same way.

## Why is a request unassigned?

It raises nothing and costs medium points. `pdp.unassigned_reasons(plan)` returns, per unassigned request, the hard and medium constraints that get worse at its best places.

- An empty list: it fits, but costs more to serve than to leave, or the search had no time.
- `None`: there is no place to try, as in a plan without vehicles.

`recommend_placements` and `explain_placements` give the details. They place a request as a whole, pickup and dropoff in one vehicle. A request in a group of several is refused or skipped: [Recommend and explain placements](../../explaining.md).

## Request groups

Requests with the same `group` ride **one vehicle together, or all stay unassigned**. Their stops may be visited in any order that keeps each pickup before its dropoff, with other stops in between.

```python
DeliveryModel(id="order-17", group="job-4", demand=1, pickup=..., dropoff=...)
DeliveryModel(id="order-18", group="job-4", demand=2, pickup=..., dropoff=...)
```

- `request_group_cost` (hard, weight 1000) counts the grouped requests that are not where most of their group is. Split 2 + 1 it costs 1, over three vehicles 2.
- A group with no room on any one vehicle stays in `unassigned` as a whole. The result is still feasible.
- `required_vehicle` on one request, or a pinned stop, binds the whole group to that vehicle. Two requests of a group bound to different vehicles raise `ValueError`.
- When a request of the group is already on an `initial_route`, the construction adds the others there.
- Keep groups to a handful. Nothing caps the size, but more than about ten requests slow the search.
- The request moves keep a group whole even when you make the constraint soft or leave it out.

On a compiled plan the field is `Delivery.group_index` (-1 = none).

## Profile requests

A [travel profile](python.md#depots-and-travel-profiles) also says which requests its vehicles carry, by request id:

| Profile field | Constraint | Effect |
|---|---|---|
| `forbidden_requests` | `profile_forbidden_request_cost` (hard, 1000 per stop) | a vehicle on this profile may not carry them. A request no vehicle may carry stays unassigned |
| `preferred_requests` | `profile_preferred_request_cost` (soft, 300 per stop) | they should go to a vehicle on this profile. Another takes one only when that saves more than ten minutes of driving |

- The forbidden rule is **always on**. Leaving the constraint out, making it soft or giving it weight 0 does not lift it.
- With preferred requests on a profile some vehicle drives on, your `constraints=` must include `profile_preferred_request_cost` (`ValueError` otherwise).
- An id must be a known request, once per list, and not in both lists of a profile.
- A `required_vehicle` or a pinned stop on a vehicle whose profile forbids the request raises `ValueError`.
- A profile can consist of these lists alone and drive as another does (`same_travel_as`).

On a compiled plan the lists are `pdp.ProfileRequests(forbidden_request_indices, preferred_request_indices)` in `PdpRoutePlan(..., profile_requests=[...])`; a vehicle names one by `profile_requests_index`.

## How it searches

Moving a single stop almost always splits a request. So the solver's own moves work on whole requests:

| Move | What it does | Setting |
|---|---|---|
| `requestRuinRecreate` | takes up to 20 requests out and puts each back at its cheapest feasible pair of places | `ruin_recreate.request_ruin`, `ruin_recreate.request_ruin_max_requests` |
| `bundleRelocate`, `bundleExchange` | move up to 3 consecutive requests to another route, or swap two such bundles | `custom_moves.bundle`, `custom_moves.bundle_max_requests` |
| `PairRelocateMove` | repairs a broken pair, moves a request in or out of `unassigned` | `custom_moves.pair` |
| `PairExchangeMove` | swaps two requests of different routes, from 300 stops on | `custom_moves.pair_exchange`, `custom_moves.pair_exchange_min_nodes` |
| `PairRuin` | makes the kick of a stalled search take whole requests | `ruin_recreate.pair_ruin` |

All are on by default. The engine's moves of single stops polish the order within a route.

- **Start**: requests with the tightest pickup window first, each at its cheapest feasible pair of places. Bound requests and groups go before the others.
- **Limits hold in these moves whatever you pick.** They only propose places that keep windows, capacity and vehicle limits, even when you make such a constraint soft or leave it out. Only the moves of single stops try plans that break one.
- The rule for accepting moves is `acceptance.rule`: [Choosing the acceptance rule](../../solving.md#choosing-the-acceptance-rule).

The insertion follows Shaw (1998), Ropke & Pisinger (2006) and Christiaens & Vanden Berghe (2020).

## Enterprise constraints

These 18 constraints belong to the optimaru Enterprise edition. You can name them here, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level below is the one with `level=None`. Indices are positions in the problem's lists. More: [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `direct_shipment_cost` | hard | `requests` | Requests whose vehicle makes any other stop between their pickup and their dropoff, for loads that must go straight to their destination. requests lists them (None = every request). One unit of cost is one such request; 0 means every listed request is driven directly. |
| `driver_consistency_cost` | soft | `previous_vehicle` | Requests picked up by another vehicle than the one listed for them in previous_vehicle, so that customers keep the driver they know. One unit of cost is one such request; 0 means every listed request keeps its vehicle. |
| `emission_cost` | soft | `grams_per_meter`, `per_vehicle`, `load_factor` | Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit of cost is one gram; 0 means nothing is driven. |
| `first_in_first_out_cost` | hard | none | Dropoffs whose load is not the earliest one loaded among those still on board, so that loads leave a vehicle in the order they came on (a conveyor or a front-to-back bay). One unit of cost is one such dropoff; 0 means every load comes off in loading order. |
| `incompatible_requests_cost` | hard | `pairs` | Pairs of requests that must not be on board together, such as food and chemicals. They may ride the same vehicle one after the other. One unit of cost is one listed pair on board at once; 0 means no vehicle ever carries both loads of a pair. |
| `last_in_first_out_cost` | hard | none | Dropoffs whose load is not the last one loaded among those still on board, so that a rear-loaded vehicle never has to move other loads to reach it. One unit of cost is one such dropoff; 0 means every load comes off in reverse loading order. |
| `max_continuous_driving_cost` | hard | `max_driving_seconds`, `min_rest_seconds` | Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds (waiting at a stop for its window to open). The defaults are four and a half hours and 45 minutes. One unit of cost is one second over; 0 means no driver drives longer than the limit without resting. |
| `max_ride_time_cost` | hard | `max_seconds`, `max_detour_ratio` | Seconds a request spends on board, from its pickup to its dropoff, beyond the limit: max_seconds, or max_detour_ratio times the direct driving time between the two stops, whichever is smaller when both are set. For passengers, fresh food and other loads that must not ride around. One unit of cost is one second over; 0 means every request arrives within its limit. |
| `max_route_distance_cost` | hard | `max_meters`, `per_vehicle` | Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it. |
| `max_waiting_time_cost` | soft | `max_seconds`, `with_load_factor` | Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. Waiting with a load on board is counted with_load_factor times. One unit of cost is one second over; 0 means no stop makes the driver wait longer than the limit. |
| `min_stops_cost` | soft | `min_stops`, `per_vehicle` | Stops a vehicle that is used falls short of its minimum: min_stops for every vehicle, or a minimum of its own in per_vehicle, so that no driver is sent out for too little work. A vehicle without stops is not counted. One unit of cost is one missing stop; 0 means every used vehicle has enough. |
| `request_vehicle_cost` | soft | `costs` | The sum of the costs listed in costs as (request, vehicle, cost) for every request picked up by that vehicle: a carrier's fee per order, or a ranking of which driver suits which customer. A pair that is not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no listed assignment is used. |
| `separate_vehicle_requests_cost` | hard | `pairs` | Pairs of requests that must not be served by the same vehicle at all, even one after the other, such as loads of competing customers. A request is served by the vehicle that picks it up. One unit of cost is one listed pair on one vehicle; 0 means every pair is split over two vehicles. |
| `soft_deadline_cost` | soft | `deadlines`, `priorities` | Seconds a request's dropoff starts after its soft deadline (seconds on the plan's clock, like the time windows), times the request's priority in priorities (1 when not listed). Unlike a time window, being late is allowed but costs. One unit of cost is one weighted second late; 0 means every deadline is met. |
| `territory_cost` | soft | `request_zones`, `vehicle_zones` | Requests served by a vehicle whose territories do not include the request's zone. A request without a zone, or a vehicle without territories, is never counted. One unit of cost is one such request; 0 means every vehicle stays in its own territories. |
| `vehicle_overtime_cost` | soft | `regular_end_seconds`, `per_vehicle` | Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of overtime; 0 means every route ends within regular hours. |
| `waiting_time_cost` | soft | `rate`, `per_vehicle` | Seconds the vehicles wait at stops for a time window to open, each times its vehicle's rate (rate for every vehicle, or a rate of its own in per_vehicle), so that idle time is priced apart from driving. One unit of cost is one second waited at rate 1; 0 means no vehicle waits. |
| `workload_balance_cost` | soft | `measure`, `vehicles`, `used_only` | The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration or driving time (seconds), driving distance (meters), stops, or requests. One unit of cost is one unit of that measure; 0 means every counted vehicle does the same amount of work. |

## Starting from an existing solution

`with_initial_solution(request, solution)` starts the search from a solution or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.pickup_delivery.models import PdpRequest, solve_request, with_initial_solution

request = PdpRequest(model_input=problem, time_limit_seconds=2)
better = solve_request(with_initial_solution(request, solution))
```

It writes each vehicle's `initial_route`, a list of stop ids, which you can also write yourself. The construction places only the requests in no route.

`ValueError` is raised for:

- an unknown id, or a stop routed twice,
- a request whose pickup and dropoff are not in one route, pickup first. So a hard-infeasible result with a broken pair cannot be a start,
- a route that does not begin with the vehicle's pinned stops.

**Fixing part of a plan**

| Field | What stays | What may change |
|---|---|---|
| vehicle `pinned_stops` | that many leading stops of `initial_route`, even in an infeasible result | everything after them |
| request `required_vehicle` | the vehicle | its place on the route. Without a feasible place it stays in `unassigned`, and the result is infeasible |

- Pinning a pickup keeps its request on the vehicle.
- Goods already on board have no pickup left. Give them one at the vehicle's position with no service time, and pin it.
- A request cannot require one vehicle and be pinned on another (`ValueError`).

To replan with few changes, pick `DisruptionCost(reference=solution)` next to the other constraints. `pdp.disruption(request, new_solution, solution)` counts the stops that left their vehicle: [Replanning](../../solving.md#replanning-with-minimal-disruption).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/pickup_delivery/cpp/pdp/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**sequence** shape: a vehicle's `nodeIndices`, plus the unassigned pool) |
| `score/constraint/` | one component per constraint (`*_cost.hpp`); the build lists them. `route_walks.hpp` keeps the walk of every route, which most of them read |
| `score/calculation/score_calculator.cpp` | the derived fields (each stop's vehicle and arrival) |
| `move/custom/` | the moves above. A new `*_move.hpp` file is a new move with its own switch under `custom_moves`. `request_insertion.hpp` finds the cheapest feasible places of a request |
| `move/strategies/ruin_recreate/ruin/` | `PairRuin` |
| `solver.cpp` | the engine setup, the construction (`constructPairs`), the full recompute (`calculateScore`), `registerMoves` for a ruin of your own |

Build and test:

```sh
OPTIMARU_USE_CASES=pickup_delivery uv sync && uv run pytest -q tests/pickup_delivery
cmake -B build -DOPTIMARU_USE_CASES=pickup_delivery && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/pickup_delivery/pdp_demo 60 6 10      # requests, vehicles, seconds; --stop-moves-only turns the request moves off
```

## Benchmark

[`benchmarks/pickup-delivery`](../../../benchmarks/pickup-delivery/README.md#results) compares this use case with OR-Tools CP-SAT on generated instances, every plan rechecked by an independent scorer. In the run of 2026-12-27 (30 s per solver, 20 instances of 10 to 200 requests) it was better on 12 and equal on 8.

The [Li & Lim instances](../../../benchmarks/pickup-delivery/cpsat/PUBLIC_BENCHMARKS.md) (56, about 50 requests each) are measured there too.
