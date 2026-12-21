# Pickup and delivery with time windows (PDPTW)

Extends this repository's vehicle-routing translation, itself derived from the Timefold
Quickstarts `vehicle-routing` example (Apache-2.0); see the repository [NOTICE](../../../NOTICE).

A transport **request** is a pickup and a dropoff that **one** vehicle must
serve, **pickup first**, without ever exceeding its capacity in between.

This model assumes every request has two stops. Its constraints, search moves and
ruin operators account for the pickup and dropoff as a pair. For a plan that mixes
pickup-and-delivery pairs with deliveries loaded at the depot, use
[vehicle routing](../vehicle-routing/README.md#pickups-on-the-route).

Uses adaptive large-neighborhood search, running on the generic
engine in [`core/optimaru/`](../../../core/optimaru).
The Python API is in [`python.md`](python.md).

```
optimaru/pickup_delivery/        the Python API: solve, models, constraint specs, stubs
optimaru/pickup_delivery/cpp/    the solver (domain, constraints, engine wiring, demo) and the pybind11 bindings
tests/pickup_delivery/           pytest suite; cpp/ holds the C++ tests
```

## Usage

```sh
OPTIMARU_USE_CASES=pickup_delivery uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/pickup_delivery
```

```python
from optimaru import pickup_delivery as pdp

plan = pdp.build_random_instance(request_count=20, vehicle_count=3, seed=7)
solved = pdp.solve(plan, time_limit_seconds=5.0, random_seed=42)   # solves in place and returns the plan
print(solved.score.hard, solved.score.medium, solved.score.soft)
```

`solve` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`pdp.SolverConfig`, whose fields include `stop.time_limit_seconds`, `run.random_seed`, `run.parallel_solver_count` and `run.full_assert`; the keywords override a copy of it) and `constraints` (see below). `Solver(config).solve(plan)` and `Solver(config).solve_with_constraints(plan, picks)` run locally on the compiled plan. Set options on `config` before constructing the solver. To work with JSON, use `optimaru.pickup_delivery.models.solve_request(...)`, which also takes `constraints=`. To build and test the C++ code, run:

```sh
cmake -B build -DOPTIMARU_USE_CASES=pickup_delivery && cmake --build build -j
ctest --test-dir build
```

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
| --- | --- | --- | --- | --- |
| `vehicle_capacity_cost` | `VehicleCapacityCost` | hard | 1 | per vehicle: the **running load** above the capacity, summed over the stops where it persists |
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per vehicle: time-window lateness (arrival + service past the stop's `max_end_time`), in whole minutes rounded up |
| `travel_time_cost` | `TravelTimeCost` | soft | 1 | per vehicle: driving seconds — start depot → stops, plus the leg to the end depot when the vehicle has one (`end_depot`) |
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
| `required_vehicle_cost` | `RequiredVehicleCost` | hard | 1000 | per list: bound requests off their `required_vehicle` — 1 when unassigned, 2 on another vehicle |
| `profile_forbidden_request_cost` | `ProfileForbiddenRequestCost` | hard | 1000 | per vehicle: stops of requests its travel profile lists in `forbidden_requests` (a whole request counts 2); always scored (see [Profile requests](#profile-requests)) |
| `profile_preferred_request_cost` | `ProfilePreferredRequestCost` | soft | 300 | per vehicle: stops of requests some vehicle's profile lists in `preferred_requests` and its own does not (a whole request counts 2) |
| `paired_request_cost` | `PairedRequestCost` | hard | 1000 | requests routed only half (one stop in a route, the other not) |
| `same_vehicle_cost` | `SameVehicleCost` | hard | 1000 | requests whose pickup and dropoff ride different vehicles |
| `pickup_before_dropoff_cost` | `PickupBeforeDropoffCost` | hard | 1000 | requests whose dropoff comes before the pickup in one route |
| `request_group_cost` | `RequestGroupCost` | hard | 1000 | grouped requests that are not where most of their `group` is: on another vehicle, or unassigned while the others ride (see [Request groups](#request-groups)) |
| `unassigned_requests_cost` | `UnassignedRequestsCost` | medium | 1 | service minutes (pickup plus dropoff, rounded down, 1 per request at least) of the requests left entirely unrouted |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per vehicle: stops (pickups and dropoffs) its reference route held that are on another vehicle or unassigned, plus `predecessor_weight` per stop whose predecessor changed (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

That is the `list_constraints()` order: the nineteen per-vehicle unit constraints
(each vehicle, plus the unassigned pool as the last unit; only `required_vehicle_cost`
and `squared_order_age_cost` price the pool, the others evaluate the vehicles alone),
then the five request-level globals. `optimaru.pickup_delivery.constraint_info()` reports exactly this table
from the C++ components (`kDefaultLevel` / `kDefaultWeight`). Every constraint is
flippable onto any of the three levels (`level="hard"`, `"medium"` or `"soft"`, or a
`Level`), none is a reward, and every one at a weight above 0 is scored by default
(`default_enabled`); the five opt-in objectives
(weight 0) are measured but move no score until given a weight. The route-policy
constraints cost 0 while their vehicle field is 0. The seven core constraints
(`vehicle_capacity_cost`, `max_end_time_cost`, the three coupling constraints,
`unassigned_requests_cost`, `travel_time_cost`) are also the monolithic
`ScoreCalculator`, which reads the same constants.

**The medium level.** `unassigned_requests_cost` is the domain's medium level. The
domain declares its fold once (`kMediumFold = intoSoft(10^9)` in `domain.hpp`):
the engine compares `Score`, so medium lands in soft as
`medium * 10^9 + soft`, which keeps the 3-level `Score` lexicographic. Its weight
is in medium units (default 1, the same as the CP-SAT reference's). `level="hard"`
charges one hard unit per minute; `level="soft"` one soft unit per minute, in both
solvers; an explicit weight is in units of the level in effect. Any other constraint
may move onto medium the same way (`TravelTimeCost(level="medium")` charges one medium
unit per driving second, in both solvers too), and a repeated pick carries its own
level. `constraint_costs()` carries
`"medium_fold": {"kind": "into_soft", "unit": 1e9}` on every entry, so
`optimaru.pickup_delivery.constraints.score()` folds exactly like the engine. A solve with
`constraints=` reports `plan.score` and every `on_new_best` score with the three
levels read before the fold, so a soft total of 10^9 or more stays on the soft
level.

**Exponent.** It shapes each unit's raw cost before the weight: per vehicle for
the unit constraints, on the single total for the five globals.
`squared_order_age_cost` squares per request inside its raw cost, so an exponent
compounds it (exponent 2 gives a 4th power).

Besides `weight`, `level` and `exponent`, every constraint takes `offset` and `clip`
(keyword-only), and may be picked several times. A raw cost `x` (per vehicle, or a global's total) is shaped
as `sign(x) * max(0, |x| - offset) ** exponent` (`clip=True`, the default) or
`(x - offset) ** exponent`, sign-preserving (`clip=False`, which lowers the penalty of
every evaluated unit below the offset, an idle vehicle included; the unassigned pool is no
vehicle and only `required_vehicle_cost` and `squared_order_age_cost` evaluate it);
`offset=0` is the plain shaping. Both apply per evaluated unit, not to the total.
`clip=False` with an offset is refused on hard (by default, every constraint the table
lists as hard), because hard 0 must mean no violation; medium folds into soft here, so it
takes the literal formula. Each pick is its own instance with its own knobs, and the
instances add up:

```python
from optimaru.pickup_delivery.constraints import TravelTimeCost, get_constraints

pdp.solve(plan, time_limit_seconds=5.0, random_seed=42, constraints=[
    *get_constraints(),                                        # the defaults
    TravelTimeCost(weight=0.001, exponent=2, offset=7200),     # + 0.001 x (seconds beyond 2 h)^2
])
```

`pdp.constraint_costs(plan, picks)` keys the second pick `travel_time_cost#2`; its
per-vehicle entries list the vehicles they evaluate as `"units"`. The CP-SAT reference
takes integral offsets on every plugin; it refuses a non-integral one.

**Where could a request go?** `pdp.recommend_placements(plan, request_id, top=5)` places a
request, not a stop: every pair of positions in one vehicle with the pickup before the
dropoff (`"positions"` holds both). `pdp.explain_placements(plan)` takes each assigned request
out as a whole, and gives each unassigned one its best pair of places and the constraints in
the way. A request in a group of several is refused and skipped: its group moves together.

`squared_order_age_cost` is the squared order age, not lateness past a due time.
`max_end_time_cost` bounds a request's service end, `vehicle_max_end_time_cost` a
vehicle's own end. The model fields keep plain names (`max_stops`, `pinned_stops`,
`required_vehicle`, `group`, `max_travel_time`, `max_route_duration`, `max_end_time`,
`max_route_radius_meters`). `unassigned_requests_cost` defaults to weight 1 in medium
units; `level="soft"` on it moves it to soft in the engine as in CP-SAT, and
`level="hard"` charges 1 hard unit per minute.

Routes are **open by default**: a vehicle ends its day at its last stop and no
closing leg is driven or added to the route end time. Set
`Vehicle::endLocationIndex` (`end_depot` in the Python models) to charge and time
the leg to an end depot, the start depot for a classic round trip; the public
Li & Lim benchmark does. Each vehicle drives on the matrices of its travel profile
(`Vehicle::profileIndex`, `VehicleModel.profile`); see
[Depots and travel profiles](python.md#depots-and-travel-profiles).

The JSON contract (`optimaru.pickup_delivery.models.VehicleModel`) also caps each vehicle at
**20 stops by default** (`max_stops`, a request counts as two); pass `0` to lift
it. The C++ `Vehicle` and the pybind constructor keep `maxStops = 0` (disabled),
so hand-built plans are unaffected.

`PdpSolution.vehicle_metrics` reports per-vehicle stops, requests, peak load,
delivered demand, driving / waiting / service seconds and the route end time.
They are post-processed from the finished routes (`optimaru.pickup_delivery.models.
vehicle_metrics()`), never scored, and the CP-SAT backend computes them the
same way.

Capacity is a *running peak*, not a route total: load rises at a pickup and
falls at the matching dropoff, so a vehicle can serve far more than its
capacity over a day as long as it never carries too much at once. Two requests
of 6 units each break a capacity of 10 when carried together and fit fine when
carried in sequence — `pdp_test` asserts exactly that.

The three coupling constraints share one default weight,
`ScoreCalculator::kCouplingPenalty` (1000; their `kDefaultWeight`). Any nonzero
hard total already means infeasible, so that weight only shapes the gradient
*within* the infeasible region; it is set well above a typical lateness so the
search fixes broken pairs before polishing time windows. `required_vehicle_cost`
and `request_group_cost` use the same weight. `pinned_stops_cost` uses `ScoreCalculator::kPinnedPenalty`
(1e12), far above what the other hard constraints total on real input, so no trade
between them moves a pinned stop. If a result breaks a pin anyway, its `score`
shows it in that unit. The CP-SAT reference enforces the three coupling constraints
structurally and refuses any level but hard (`level="medium"` or `"soft"`) or another
weight for them; the engine keeps them flippable.

## Searching in whole requests

The engine's built-in moves are element-granular: they relocate, swap and
reverse individual stops. On a PDP almost every such move splits a request or
puts a dropoff before its pickup, and the acceptor rejects it. So the solver
registers operators whose unit is the request: a pickup and its dropoff leave a
route together and come back together.

### Where a request fits

`pdp/move/custom/request_insertion.hpp` answers one question: the cheapest feasible way to
add a request to a route. For each pickup slot it walks the dropoff slot forward
and carries the schedule along. A `RouteTimeline` keeps, per stop, the departure
time, the latest arrival that still keeps the rest of the route on time and the
load on board, so one slot pair is checked in O(1) and a route of n stops in
O(n²).

Feasible is what the plan says: the running load against the capacity, every
stop's window, and the vehicle limits that are set (`max_end_time`,
`max_route_duration`, `max_travel_time`, `max_stops`, the pinned stops, a
request's required vehicle). Among the feasible slot pairs the one that adds the
least driving wins. The objective still has the last word: an operator applies
what the scan proposes through the engine, and the acceptor judges the real
score. A constraint selection that prices other things (a fixed cost, the route
duration) is therefore followed, only less directly.

The scan does not read the selection, though. The request moves only propose
placements that keep the plan's windows, capacity and vehicle limits, whatever
level those constraints are scored on. With one of them soft or left out, a
request that has no slot inside the limits is not placed by a request move:
the engine's stop moves are what try plans that break a limit.

A route that already breaks a limit takes less: no request in front of a stop
that is late, and none at all while it is over its travel budget or its stop
cap. Requests can still be taken off such a route, which is how the request
moves mend one; a plan that cannot be made feasible is left to the engine's
stop moves, which trade one violation against another.

Construction (`constructPairs`) places every request with the same scan, so the
first plan already keeps the vehicle limits.

### The request moves

`pdp/move/custom/request_moves.hpp` registers three move operators on that scan. They work
on copies of the routes and write a changed route through the engine once, when
the whole move is laid out, so a candidate never holds half a request.

| Operator | One application |
| --- | --- |
| `requestRuinRecreate` | Takes 1 to `ruin_recreate.request_ruin_max_requests` requests out (never more than two fifths of the plan's requests; a request of a group brings its whole group, which can take the count past that) and reinserts each at its cheapest slot pair: large neighbourhood search at request granularity. Which requests: random ones, related ones (the requests of nearby stops), the ones whose stops cost the most driving, the requests of one route, or the requests in adjacent stretches of nearby routes. In which order: at random, or by regret-`ruin_recreate.regret_k` (the request that loses the most by waiting goes first). `ruin_recreate.blink_rate` skips a candidate slot now and then, so the same hole is not always rebuilt the same way. Up to two requests waiting in the unassigned pool join each reinsertion, which is how a left-out request gets routed. |
| `bundleRelocate` | Moves a bundle (1 to `custom_moves.bundle_max_requests` requests whose pickups follow each other on a route, a group counting as one) to one other route, each request at its cheapest slot there. A cluster of orders crosses in one step; moved one by one, the plans in between are worse or infeasible. |
| `bundleExchange` | Swaps a bundle of one route with a bundle of a nearby route, the two sized independently. |

A request with a pinned stop is left where it is, and a request bound to a
vehicle is only offered that vehicle. The requests of a group
([Request groups](#request-groups)) are one unit in all three: they are taken
out together and put back on one vehicle, or left out together. On a large fleet (more than 32 vehicles
to offer) a request is offered to the idle vehicles and to the routes that hold
one of its nearby stops, and to the rest of the fleet only when none of those
has room; idle vehicles that would serve it identically are offered once.

The removal and reinsertion rules follow Shaw (1998), Ropke & Pisinger (2006,
"An Adaptive Large Neighborhood Search Heuristic for the Pickup and Delivery
Problem with Time Windows") and Christiaens & Vanden Berghe (2020, "Slack
Induction by String Removals for Vehicle Routing Problems").

### The pair operators

The older pair operators stay registered. The engine's ruin-and-recreate kick
rebuilds a plan one stop at a time and knows nothing of pairs, and two of them
deal with what it leaves behind.

**`PairRelocateMove`** moves a whole request, in three tiers:

1. **Repair** — a request whose pair is currently broken (split across
   vehicles, dropoff before pickup, only half routed) is re-laid as a proper
   pair.
2. **Assignment** — a whole request moves into the unassigned pool, or out of it
   at its cheapest feasible slot pair. Moving a *single* stop into the pool
   leaves a half-assigned request, which is hard-infeasible and always rejected.
3. **Relocate** — to a position anchored on a nearby stop.

**`PairExchangeMove`** swaps two requests of different routes in place (from
`custom_moves.pair_exchange_min_nodes` stops on).

**`PairRuin`** makes the engine's kick take whole requests, seeded at a random
one and spreading to its nearest neighbours. The built-in ruins pick individual
stops, which strands half a request.

These work one request at a time, so with [request groups](#request-groups) they
stay inside a group: the pair move takes a grouped request only to the vehicle
another request of its group rides (out of the pool to join them, never to ride
alone) and drops it only when none of them rides, the exchange leaves grouped
requests out, and the ruin takes a group whole.

### What they are worth

Three configurations on the same generated instances (`build_random_instance`
with the capacity and the windows below, closed routes; 5 seeds each, 4 s): the
engine's stop-granular moves alone (`custom_moves.pair`, `ruin_recreate.pair_ruin`,
`ruin_recreate.request_ruin` and `custom_moves.bundle` off), with the pair operators, and
with the request moves as well (the defaults). Cells are the mean medium / soft
level; measured 2026-11-11.

| Instance | stop-granular moves | + pair operators | + request moves |
| --- | --- | --- | --- |
| loose (50 req / 6 veh, cap 12, 300 min windows) | 0 / −11,994 | 0 / −10,472 | 0 / −9,482 |
| medium (50 / 4, cap 8, 180 min) | 0 / −14,153 | 0 / −12,770 | 0 / −11,279 |
| tight (60 / 3, cap 6, 120 min) | −144 / −14,891 | −130 / −14,619 | −86 / −11,765 |
| very tight (60 / 3, cap 5, 90 min) | −268 / −10,686 | −254 / −11,747 | −218 / −8,594 |

The request moves give the better plan in all 20 runs, against either other
configuration. Where every request fits (loose, medium) they drive about a
tenth less than the pair operators do. Where capacity and windows force
requests to be left out they route more of them, which is the medium level, and
drive less for the ones they route. The pair operators alone mostly buy
coverage: they beat the stop-granular moves in 17 of the 20 runs.

Most of the gain is `requestRuinRecreate`. On 14 of the harder Li & Lim
instances (3 s each, 5 seeds) the mean distance ends 0.5% above the best known
with the defaults and 4.0% above with `ruin_recreate.request_ruin` off. Switching off
the bundle moves, the pair operators, regret or blinking instead leaves it
between 0.1% and 0.5%, which is the spread between seeds; without the engine's
kick it is 0.7%. The Li & Lim results at 30 s are in
[`benchmarks/pickup-delivery`](../../../benchmarks/pickup-delivery/cpsat/PUBLIC_BENCHMARKS.md).

## Scoring: two implementations, checked against each other

`ScoreCalculator::score` is the full recompute and the readable
statement of the constraints (`calculateScore(plan)` in `pdp/solver.hpp` is this
call for a plan without request groups, and the default constraint assembly for a
plan with them, which is how `Solver::solve(plan)` scores each).
`PdpIncrementalScoreCalculator` is what the
engine calls during search: per-route terms (capacity peak, lateness, driving)
are re-derived per touched route, while the coupling terms are maintained
per *request*, since they read both stops of a request and those may sit in
different routes.

The subtle part is ownership. A composite move re-homes a stop with the
destination list's hook pair, which runs *before* the source list's — so
"release everything that was in my list" has to check that the index still
points at this list, or it strands a stop that is in fact routed. Getting that
wrong produced a score that disagreed with the recompute by exactly one
coupling penalty; `ScoreChecks::Full` caught it, and `pdp_test` now covers it
directly, including the transient half-assigned states the engine passes
through mid-move.

## Build & run

```sh
cmake -B build -DOPTIMARU_USE_CASES=pickup_delivery && cmake --build build -j
./build/pickup_delivery/pdp_demo                       # 30 requests, 5 vehicles, 5s
./build/pickup_delivery/pdp_demo 60 6 10               # 60 requests, 6 vehicles, 10s
./build/pickup_delivery/pdp_demo 60 6 10 --stop-moves-only   # control: the engine's stop moves only
./build/pickup_delivery/pdp_test
./build/pickup_delivery/pdp_plugin_test    # assembly == monolith, raw costs by hand, catalog, medium level
./build/pickup_delivery/pdp_request_moves_test   # insertion scan == brute force, the request moves in a solve
```

```sh
OPTIMARU_USE_CASES=pickup_delivery uv sync && uv run pytest -q tests/pickup_delivery
```

## Request groups

Orders the input has already merged into one job get the same `group`: a name on
`DeliveryModel` (`None` or an empty name is no group), `Delivery.group_index` on
a plan (-1 for none). The requests of a group ride **one vehicle together, or all
stay unassigned**. A group holds any
number of requests and a request belongs to at most one. Their stops stay
ordinary stops: the vehicle visits them in any order that keeps each pickup
before its dropoff, with other requests' stops in between.

```python
DeliveryModel(id="order-17", group="job-4", demand=1, pickup=..., dropoff=...)
DeliveryModel(id="order-18", group="job-4", demand=2, pickup=..., dropoff=...)
```

`request_group_cost` (hard, weight 1000) scores it. A request is where its pickup
is, on a vehicle or on none, and the raw cost is the number of grouped requests
that are not where most of their group is. A group of three with one request on
another vehicle costs 1, and so does one with a request left unassigned while two
ride; spread over three vehicles it costs 2. Every request that joins the others
takes 1 off, which is the slope the stop moves follow back to a whole group.

The search moves a group as one unit. Construction puts its requests on the one
vehicle that takes all of them for the least added driving, and the request moves
take a group out of its route together and put it back on one vehicle, each
request at its cheapest slot pair once the earlier ones are in. When no vehicle
has room for the whole group (too many stops for `max_stops`, windows one route
cannot keep) all of it stays in `unassigned`, and the result is still feasible:
the group is not routed in parts. The requests of a group go onto a vehicle in
input order, each at its cheapest slot pair behind the earlier ones, and no other
order is tried. One such offer costs a scan of the route per request, so groups
are meant to be a handful of requests: nothing caps the size, but a group of
more than about ten slows every request move that takes it. As with the vehicle limits, the request moves
keep groups whole whatever level the constraint is scored on; with it soft or
left out, only the engine's stop moves try plans that split one.

A group is bound to a vehicle by any of these:

- `required_vehicle` on one of its requests binds all of them.
- A pinned stop. That request cannot leave its route, so the rest of the group
  joins it there.
- A request already on an `initial_route`. Construction adds the waiting requests
  of the group to that vehicle; the search may then move the whole group. When
  the group starts on several vehicles the waiting requests join the one that
  holds most of it, and the search brings the rest over.

Two requests of a group that are bound to different vehicles, each by its
`required_vehicle` or by a pinned stop, are refused (`ValueError`): such a group
could never be whole.

Every entry point scores a grouped plan with the default constraints, since the
seven core constraints do not include this one: `solve_request`, `pdp.solve(plan)`,
`Solver(config).solve(plan)` and the C++ `Solver::solve(plan)`, whenever some
group holds two requests or more (a request alone in its group changes nothing).
That is a solve on the constraint assembly, as when a vehicle limit is set: the
whole default set is scored. `parallel_solver_count` runs that
many starts there as on the core constraints, each start on a set of its own (on a
generated instance of 100 requests, half of them in groups of three, four
starts end 2.1% shorter than one in the same 4 s: 5 seeds, shorter in 4 and
equal in 1).
`calculate_score(plan)` (C++ `calculateScore`) reads such a plan the same
way, so it returns the score the solve stored and prices a split group on a plan
built by hand.
With `construction.pair_heuristic` off the engine's own construction places
stops one at a time and may start with a group split, which the search then has
to mend; through `solve(plan)` it starts from an empty pool, while a list passed
as `constraints` leaves the stops the caller parked in the pool where they are. Like `required_vehicle_cost`
and `pinned_stops_cost` the constraint is engine-only: the CP-SAT reference has
no plugin for it and does not read `group`.

## Profile requests

A travel profile also says which requests its vehicles carry, as in
[vehicle routing](../vehicle-routing/README.md#profile-visits) with requests in place
of visits: `forbidden_requests` lists the requests a vehicle on the profile may not
carry, `preferred_requests` those that should go to a vehicle on it, by request id.
A profile may consist of these lists alone and drive as another profile does
(`same_travel_as`).

- `profile_forbidden_request_cost` (hard, weight 1000) counts, per vehicle, the stops
  it serves of requests its profile forbids, so a forbidden request carried whole
  costs 2 and each stop counts until both are off. It is **always on**: on a plan with
  forbidden requests, a constraint list without a hard instance of it at a weight above
  0 gets one at its defaults, so leaving it out, or picking it soft or at weight 0,
  never lifts the rule. The request-level operators (the pair construction, the
  request moves, the pair move) never offer a slot on a vehicle that forbids the
  request; a request no vehicle may carry stays unassigned.
- `profile_preferred_request_cost` (soft, weight 300 per stop) counts, per vehicle,
  the stops of requests that some vehicle's profile prefers and its own does not:
  600 for a whole request, which a vehicle that does not prefer it takes only when
  that saves more than ten minutes of driving. A request whose vehicles drive on a
  profile with preferred requests needs this constraint among its `constraints`
  (`ValueError` otherwise); the default set has it. A profile no vehicle drives on
  prefers nothing.
- A request id must be one of the requests, at most once per list, and not in both
  lists of one profile. A request whose `required_vehicle` drives on a profile that
  forbids it is refused, and so is a vehicle that pins a stop of a request its
  profile forbids.
- Every entry point scores a plan with such lists on the default constraints, as it
  does a plan with request groups: the constraint assembly, which takes fewer steps
  per second than the seven core constraints. On a compiled plan the lists are
  `pdp.ProfileRequests(forbidden_request_indices, preferred_request_indices)`
  entries in `PdpRoutePlan(..., profile_requests=[...])`, which a vehicle names by
  `profile_requests_index`. Both constraints are engine-only: the CP-SAT reference
  has no plugin for them.


## Enterprise constraints

These 18 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.pickup_delivery.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `max_ride_time_cost` | hard | `max_seconds`, `max_detour_ratio` | Seconds a request spends on board, from its pickup to its dropoff, beyond the limit: max_seconds, or max_detour_ratio times the direct driving time between the two stops, whichever is smaller when both are set. For passengers, fresh food and other loads that must not ride around. One unit of cost is one second over; 0 means every request arrives within its limit. |
| `last_in_first_out_cost` | hard | none | Dropoffs whose load is not the last one loaded among those still on board, so that a rear-loaded vehicle never has to move other loads to reach it. One unit of cost is one such dropoff; 0 means every load comes off in reverse loading order. |
| `incompatible_requests_cost` | hard | `pairs` | Pairs of requests that must not be on board together, such as food and chemicals. They may ride the same vehicle one after the other. One unit of cost is one listed pair on board at once; 0 means no vehicle ever carries both loads of a pair. |
| `workload_balance_cost` | soft | `measure`, `vehicles`, `used_only` | The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration or driving time (seconds), driving distance (meters), stops, or requests. One unit of cost is one unit of that measure; 0 means every counted vehicle does the same amount of work. |
| `max_waiting_time_cost` | soft | `max_seconds`, `with_load_factor` | Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. Waiting with a load on board is counted with_load_factor times. One unit of cost is one second over; 0 means no stop makes the driver wait longer than the limit. |
| `vehicle_overtime_cost` | soft | `regular_end_seconds`, `per_vehicle` | Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of overtime; 0 means every route ends within regular hours. |
| `emission_cost` | soft | `grams_per_meter`, `per_vehicle`, `load_factor` | Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit of cost is one gram; 0 means nothing is driven. |
| `territory_cost` | soft | `request_zones`, `vehicle_zones` | Requests served by a vehicle whose territories do not include the request's zone. A request without a zone, or a vehicle without territories, is never counted. One unit of cost is one such request; 0 means every vehicle stays in its own territories. |
| `separate_vehicle_requests_cost` | hard | `pairs` | Pairs of requests that must not be served by the same vehicle at all, even one after the other, such as loads of competing customers. A request is served by the vehicle that picks it up. One unit of cost is one listed pair on one vehicle; 0 means every pair is split over two vehicles. |
| `direct_shipment_cost` | hard | `requests` | Requests whose vehicle makes any other stop between their pickup and their dropoff, for loads that must go straight to their destination. requests lists them (None = every request). One unit of cost is one such request; 0 means every listed request is driven directly. |
| `first_in_first_out_cost` | hard | none | Dropoffs whose load is not the earliest one loaded among those still on board, so that loads leave a vehicle in the order they came on (a conveyor or a front-to-back bay). One unit of cost is one such dropoff; 0 means every load comes off in loading order. |
| `soft_deadline_cost` | soft | `deadlines`, `priorities` | Seconds a request's dropoff starts after its soft deadline (seconds on the plan's clock, like the time windows), times the request's priority in priorities (1 when not listed). Unlike a time window, being late is allowed but costs. One unit of cost is one weighted second late; 0 means every deadline is met. |
| `max_route_distance_cost` | hard | `max_meters`, `per_vehicle` | Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it. |
| `max_continuous_driving_cost` | hard | `max_driving_seconds`, `min_rest_seconds` | Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds (waiting at a stop for its window to open). The defaults are four and a half hours and 45 minutes. One unit of cost is one second over; 0 means no driver drives longer than the limit without resting. |
| `driver_consistency_cost` | soft | `previous_vehicle` | Requests picked up by another vehicle than the one listed for them in previous_vehicle, so that customers keep the driver they know. One unit of cost is one such request; 0 means every listed request keeps its vehicle. |
| `min_stops_cost` | soft | `min_stops`, `per_vehicle` | Stops a vehicle that is used falls short of its minimum: min_stops for every vehicle, or a minimum of its own in per_vehicle, so that no driver is sent out for too little work. A vehicle without stops is not counted. One unit of cost is one missing stop; 0 means every used vehicle has enough. |
| `waiting_time_cost` | soft | `rate`, `per_vehicle` | Seconds the vehicles wait at stops for a time window to open, each times its vehicle's rate (rate for every vehicle, or a rate of its own in per_vehicle), so that idle time is priced apart from driving. One unit of cost is one second waited at rate 1; 0 means no vehicle waits. |
| `request_vehicle_cost` | soft | `costs` | The sum of the costs listed in costs as (request, vehicle, cost) for every request picked up by that vehicle: a carrier's fee per order, or a ranking of which driver suits which customer. A pair that is not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no listed assignment is used. |

## Starting from an existing solution

A solve keeps any route already on a vehicle as its starting point and places only
the requests no route holds. In the JSON contract that is `initial_route`, a list
of stop ids; both stops of a request must be in it, pickup first.

`pinned_stops` fixes that many leading stops, even in a hard-infeasible result.
Everything after them can be reordered, moved to another vehicle or have stops
inserted between. Pinning a
pickup keeps its request on the vehicle, through `same_vehicle_cost`. Goods already on
board have no pickup left, so give them a pickup at the vehicle's position with no
service time and pin it.

`required_vehicle` keeps a request on a vehicle without fixing its place on the
route, for work that is promised but still free to be reordered. A request with no
feasible slot on that vehicle stays in `unassigned` rather than moving to another
one, and the result is hard-infeasible. Search may still put it on its own vehicle
late, when that costs less than waiting.

```python
from optimaru.pickup_delivery.models import solve_request, with_initial_solution

solution = solve_request(request)                        # request: a PdpRequest
next_request = with_initial_solution(request, solution)  # or solution.model_dump(mode="json")
better = solve_request(next_request)
```

`with_initial_solution` turns a solution into the `initial_route` of each vehicle (above), replacing the ones the request had. Construction places only the requests in no route, so a partial solution works and the `unassigned` ones get another try. With `time_limit_seconds=0` a complete solution comes back as it went in.

A vehicle's `pinned_stops` stay as the request has them: its route in the solution must start with them, or `ValueError` is raised. The same goes for an unknown id, a stop routed twice, or a request whose pickup and dropoff are apart, so a hard-infeasible result with a broken pair cannot be used as a start.

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **sequence** shape; the domain solver that configures the
engine is `optimaru/pickup_delivery/cpp/pdp/solver.hpp` + `optimaru/pickup_delivery/cpp/pdp/solver.cpp`.

**Adding a move.** The engine already mixes relocate / swap / 2-opt / Or-opt / 2-opt\* tail swap moves
(weights in `Solver::Config`). `PairRelocateMove` / `PairExchangeMove` (move a pickup together with its drop-off) and the `PairRuin` ruin operator are defined one per header in `optimaru/pickup_delivery/cpp/pdp/move/custom/` and `move/strategies/ruin_recreate/ruin/` and registered in `optimaru/pickup_delivery/cpp/pdp/solver.cpp`, the request moves in `optimaru/pickup_delivery/cpp/pdp/move/custom/request_moves.cpp` (on the insertion scan of `request_insertion.cpp`) — use them as templates. A new move is a
`optimaru::MoveOperator<…>` registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/pickup_delivery/cpp/pdp/solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** Both levers are used: `difficulty` and a domain constructor (`constructPairs`, which inserts each pickup with its drop-off) in `optimaru/pickup_delivery/cpp/pdp/solver.cpp`; the engine heuristic fills whatever is left. Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, moved to the default fast path and measured.

## Benchmark

[`benchmarks/pickup-delivery`](../../../benchmarks/pickup-delivery) compares this use case with
OR-Tools CP-SAT on the same instances, every plan rechecked by one independent scorer
(`pickup-delivery-compare` on generated instances, `pickup-delivery-public-bench` on Li & Lim).
