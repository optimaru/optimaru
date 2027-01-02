# Vehicle routing

Plan which vehicle serves which customers and in what order, driving as little as possible. Vehicles leave from their depots; each **visit** has a demand, a time window and a service time.

Derived from the Timefold Quickstarts `vehicle-routing` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

If every job is a pickup and a dropoff, use [pickup and delivery](../pickup-delivery/README.md). Here loads come from the depot, and some may be [picked up on the route](#pickups-on-the-route).

## Usage

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.models import DepotModel, RoutingInput, VehicleModel, VisitModel

problem = RoutingInput(
    depots=[DepotModel(id="D1", location=(37.5665, 126.9780))],
    vehicles=[VehicleModel(id="V1", capacity=10, start_depot="D1", departure_time=7 * 3600)],
    visits=[VisitModel(id="C1", location=(37.5700, 126.9820), demand=3, service_duration=600,
                       min_start_time=8 * 3600, max_end_time=18 * 3600)],
)
solution = vrp.solve(problem, time_limit_seconds=2, random_seed=42)     # a RouteSolution
print([stop.visit_id for stop in solution.routes["V1"]])                # ['C1']
print(solution.score, solution.unassigned)                              # 0hard/0medium/-38soft []
```

The keywords of `solve` are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API, [cpp.md](cpp.md) the C++ one.

## Features

| You want | Use |
|---|---|
| time windows, several per visit | `min_start_time`, `max_end_time`, [`time_windows`](#time-windows) |
| limits on a vehicle's day | `max_end_time`, `max_travel_time`, `max_route_duration`, `max_stops`, `max_route_radius_meters` |
| driver breaks | [`breaks`](#driver-breaks) |
| weight, volume and other capacities | [`capacities`, `demands`](#capacity-dimensions) |
| fewer, fuller or cheaper vehicles | `fixed_cost`, `min_load_ratio`, `unit_distance_cost` |
| real road times, several depots, kinds of vehicle | [depots and travel profiles](python.md#depots-and-travel-profiles) |
| visits that ride together, in an order | [`group`, `after`](#visit-groups) |
| skills, or streets a truck does not fit | [`forbidden_visits`, `preferred_visits`](#profile-visits) |
| a load picked up at another visit | [`picked_up_at`](#pickups-on-the-route) |
| several trips a day | [`reload`](#several-trips-reload-stops) |
| collections on the way back | [`backhaul`, `backhauls_last`](#backhauls-collections-on-the-way-back) |
| short days, early arrivals, distance, compact routes | the [opt-in constraints](#constraints) |
| to know why a visit was left out | [`unassigned_reasons`](#why-is-a-visit-unassigned) |
| to replan with few changes | [an existing solution](#starting-from-an-existing-solution) |

## Model

The solver decides each vehicle's visits and their order. A visit may stay **unassigned**: it then costs medium points. Times are seconds from one common day start (`8 * 3600` = 08:00). Locations are (latitude, longitude).

| Visit (`VisitModel`) | Default | Meaning |
|---|---|---|
| `id`, `location` | required | the id is unique, depots included |
| `demand` | **1** | what it takes of the vehicle's `capacity` |
| `min_start_time` | 0 | service starts no earlier; a vehicle that comes before waits |
| `max_end_time` | 86400 | arrival plus service must be over by then |
| `service_duration` | 0 | time at the visit |
| `unassigned_penalty_minutes` | -1 | the medium cost of leaving it out. -1 = its service time in whole minutes |
| `time_windows`, `demands` | [] | [several windows](#time-windows), [more capacities](#capacity-dimensions) |
| `group`, `after`, `picked_up_at` | None, [], None | [visit groups](#visit-groups), [pickups on the route](#pickups-on-the-route) |
| `reload`, `backhaul` | False | [reload stops](#several-trips-reload-stops), [collections](#backhauls-collections-on-the-way-back) |

**Set `unassigned_penalty_minutes` when service times are under a minute or not given.** The default penalty is then 0, and leaving every visit out is the best plan.

| Vehicle (`VehicleModel`) | Default | Meaning |
|---|---|---|
| `id`, `capacity`, `start_depot` | required | |
| `end_depot` | None | where the route ends. None is an **open route**: it ends at the last visit, and no way back is driven or counted |
| `departure_time` | 0 | when it leaves |
| `profile` | `"default"` | the travel profile it drives on |
| `max_travel_time`, `max_route_duration` | 0 | the most driving, and the most time from departure to route end, in seconds; 0 = no limit |
| `max_end_time` | 0 | when its route must have ended; 0 = no limit |
| `max_stops` | 0 | the most visits, reload stops not counted; 0 = no limit |
| `max_route_radius_meters` | 0 | the farthest a visit may lie from the start depot, in a straight line; 0 = no limit |
| `min_load_ratio` | 0 | the share of `capacity` a used vehicle should carry, 0 to 1. Reads `demand` only |
| `fixed_cost` | 0 | soft cost of using it at all |
| `unit_distance_cost` | 1 | what one of its meters costs in `travel_distance_cost` |
| `capacities`, `breaks`, `backhauls_last` | [], [], False | [more capacities](#capacity-dimensions), [driver breaks](#driver-breaks), [rear loading](#backhauls-collections-on-the-way-back) |
| `initial_route` | [] | [where the search starts](#starting-from-an-existing-solution) |

A field that acts only through a constraint is refused with `ValueError` when your `constraints=` leave that constraint out ([Parameters and their costs](../../input-fields.md)). The default set has them all.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
| --- | --- | --- | --- | --- |
| `vehicle_capacity_cost` | `VehicleCapacityCost` | hard | 1 | per vehicle: summed visit demand above the capacity (the peak load when some load is [picked up on the route](#pickups-on-the-route) or [collected](#backhauls-collections-on-the-way-back), or with [reload stops](#several-trips-reload-stops)) |
| `vehicle_capacities_cost` | `VehicleCapacitiesCost` | hard | 1 | per vehicle: summed visit `demands` above its `capacities`, added over the extra dimensions ([Capacity dimensions](#capacity-dimensions); peak loads where `vehicle_capacity_cost` takes the peak) |
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per vehicle: time-window lateness (arrival + service past the visit's `max_end_time`, or past the last of its `time_windows` when it meets none), in whole minutes rounded up |
| `vehicle_break_cost` | `VehicleBreakCost` | hard | 1 | per vehicle: minutes, rounded up, by which its breaks start after their `latest_start` ([Driver breaks](#driver-breaks)) |
| `travel_time_cost` | `TravelTimeCost` | soft | 1 | per vehicle: driving seconds, the leg to the end depot included when it has one |
| `travel_distance_cost` | `TravelDistanceCost` | soft | 0 (opt-in) | per vehicle: driving meters over the same legs, from the distances of the vehicle's travel profile, times its `unit_distance_cost` (1 by default) |
| `max_travel_time_cost` | `MaxTravelTimeCost` | hard | 1 | per vehicle: driving seconds above `max_travel_time` (0 = no limit) |
| `max_route_duration_cost` | `MaxRouteDurationCost` | hard | 1 | per vehicle: route duration seconds above `max_route_duration` (0 = no limit) |
| `vehicle_max_end_time_cost` | `VehicleMaxEndTimeCost` | hard | 1 | per vehicle: seconds the route ends after the vehicle's `max_end_time` (0 = no limit) |
| `max_stops_cost` | `MaxStopsCost` | hard | 1 | per vehicle: visits above `max_stops` (0 = no cap), reload stops not counted |
| `max_route_radius_cost` | `MaxRouteRadiusCost` | hard | 1 | per vehicle: meters the farthest visit lies beyond `max_route_radius_meters` from the start depot (0 = no limit) |
| `enclosing_circle_radius_cost` | `EnclosingCircleRadiusCost` | soft | 0 (opt-in) | per vehicle: radius in meters of the smallest circle around its visits (0 with fewer than two) |
| `min_capacity_utilization_cost` | `MinCapacityUtilizationCost` | soft | 1 | per used vehicle: demand short of `capacity * min_load_ratio` (0 = no target) |
| `route_duration_cost` | `RouteDurationCost` | soft | 0 (opt-in) | per used vehicle: seconds from departure to the route end |
| `latency_cost` | `LatencyCost` | soft | 0 (opt-in) | per vehicle: seconds from departure to each visit's arrival, summed |
| `vehicle_fixed_cost` | `VehicleFixedCost` | soft | 1 | per used vehicle: its `fixed_cost` |
| `visit_order_cost` | `VisitOrderCost` | hard | 1000 | per vehicle: pairs of its visits served the wrong way round, a visit before one its `after` names ([Visit groups](#visit-groups)) |
| `backhaul_order_cost` | `BackhaulOrderCost` | hard | 1000 | per vehicle with `backhauls_last`: pairs of a `backhaul` visit and a delivery of a depot load, in one trip, with the backhaul first ([Backhauls](#backhauls-collections-on-the-way-back)) |
| `profile_forbidden_visit_cost` | `ProfileForbiddenVisitCost` | hard | 1000 | per vehicle: its visits that its travel profile lists in `forbidden_visits`; always scored ([Profile visits](#profile-visits)) |
| `profile_preferred_visit_cost` | `ProfilePreferredVisitCost` | soft | 600 | per vehicle: its visits that some vehicle's profile lists in `preferred_visits` and its own does not |
| `visit_group_cost` | `VisitGroupCost` | hard | 1000 | grouped visits that are not where most of their `group` is: on another vehicle, or unassigned while the others ride |
| `unassigned_visits_cost` | `UnassignedVisitsCost` | medium | 1 | penalty minutes of the visits left unrouted (`unassigned_penalty_minutes`, by default the service time in whole minutes) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per vehicle: visits its reference route held that are on another vehicle or unassigned, plus `predecessor_weight` per visit whose predecessor changed ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All with a weight above 0 are on by default. Those with weight 0 are opt-in: give them a weight. A constraint costs nothing while the field it reads is not set. Each can be hard, medium or soft (`level=`), and none is a reward.

Weights, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here the knobs shape each vehicle's cost, and the single total of `visit_group_cost` and `unassigned_visits_cost`.

```python
from optimaru.vehicle_routing.constraints import TravelTimeCost, get_constraints

solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    *get_constraints(),                                        # the defaults
    TravelTimeCost(weight=1e-9, exponent=3, offset=7200),      # + 1e-9 x (seconds beyond 2 h)^3
])
```

- `max_end_time_cost` is a visit's window, `vehicle_max_end_time_cost` the vehicle's own end.
- `vehicle_capacities_cost` and `vehicle_break_cost` look only at vehicles that list `capacities` or `breaks`. With `clip=False` an offset is charged on those only.
- `clip=False` with an offset is refused on a hard constraint.

**The medium level.** `unassigned_visits_cost` sits between hard and soft: serving a visit always beats driving less. The engine adds it to soft as `medium * 10^9 + soft`. `constraint_costs()` says so in `medium_fold`, and `constraints.score()` folds the same way.

## Why is a visit unassigned?

It raises nothing and costs medium points. `vrp.unassigned_reasons(plan)` returns, per unassigned visit, the hard and medium constraints that get worse at its best place. A demand above every capacity gives `["vehicle_capacity_cost"]`.

- An empty list: it fits, but costs more to serve than to leave, or the search had no time.
- `None`: there is no place to try, as in a plan without vehicles.

`recommend_placements` and `explain_placements` give the details: [Recommend and explain placements](../../explaining.md). A visit in a group of several, or a reload stop, is refused or skipped.

## Visit groups

Visits with the same `group` ride **one vehicle together, or all stay unassigned**. Other visits may be served between them. `after` lists visits of the same group that must come earlier on the route:

```python
VisitModel(id="load", group="job-4", location=...)
VisitModel(id="unload-a", group="job-4", after=["load"], location=...)
VisitModel(id="unload-b", group="job-4", after=["load"], location=...)   # a and b in either order
VisitModel(id="sign-off", group="job-4", after=["unload-a", "unload-b"], location=...)
```

- `after` may name only visits of the same group, each once, and must have no cycle (`ValueError`).
- `visit_group_cost` counts the grouped visits that are not where most of their group is. A group of three with one visit elsewhere costs 1, over three vehicles 2.
- `visit_order_cost` counts pairs on one vehicle served the wrong way round.
- When part of a group is on an `initial_route`, the construction adds the rest there if it fits.
- Keep groups to a handful of visits: each one makes a group slower to place.
- Groups spread over town are expensive. On generated instances with random groups of three, plans drove 44% to 102% more than with the same visits free.
- Another seed helps a grouped plan more than a longer run: `parallel_solver_count` runs several.

## Profile visits

A [travel profile](python.md#depots-and-travel-profiles) also says which visits its vehicles take, by visit id:

| Profile field | Constraint | Effect |
|---|---|---|
| `forbidden_visits` | `profile_forbidden_visit_cost` (hard, 1000 per visit) | a vehicle on this profile may not serve them. A visit no vehicle may serve stays unassigned |
| `preferred_visits` | `profile_preferred_visit_cost` (soft, 600 per visit) | they should go to a vehicle on this profile. Another takes one only when that saves more than ten minutes of driving |

```python
from optimaru.vehicle_routing.models import TravelProfile

profiles = {
    "road": TravelProfile(durations=seconds),       # the shared travel
    "basic": TravelProfile(same_travel_as="road", forbidden_visits=["boiler-3", "gas-7"]),
    "gas": TravelProfile(same_travel_as="road", preferred_visits=["gas-7"]),
}
# VehicleModel(..., profile="basic"), VehicleModel(..., profile="gas")
```

- The forbidden rule is **always on**. Leaving the constraint out, making it soft or giving it weight 0 does not lift it.
- With preferred visits on a profile some vehicle drives on, your `constraints=` must include `profile_preferred_visit_cost` (`ValueError` otherwise). A profile no vehicle drives on prefers nothing.
- An id must be a known visit, once per list, and not in both lists of a profile.
- A forbidden visit in an `initial_route` is accepted. The search moves it off.
- `same_travel_as` names a profile that gives its own travel. The profile that names it gives no `durations`, `distances` or `missing_value`.

On a compiled plan the lists are `vrp.ProfileVisits(forbidden_visit_indices, preferred_visit_indices)` in `VehicleRoutePlan(..., profile_visits=[...])`; a vehicle names one by `profile_visits_index` (-1 = none). Indices are strictly increasing.

## Time windows

A visit has one window, `min_start_time` to `max_end_time`, or several `[start, end]` pairs in time order that do not overlap:

```python
VisitModel(id="shop", location=..., service_duration=600,
           time_windows=[(9 * 3600, 12 * 3600), (14 * 3600, 18 * 3600)])   # closed over lunch
```

- With `time_windows`, leave `min_start_time` and `max_end_time` at their defaults (`ValueError` otherwise).
- The visit is served in the first window whose end it can still meet (arrival + service <= end). The vehicle waits for that window to open.
- A visit that meets none is late against the last window's end.
- The wait is in `vehicle_metrics[...].waiting_seconds`.

## Driver breaks

List a vehicle's breaks in the order they are taken, in seconds (`earliest_start` never decreases):

```python
VehicleModel(id="truck-1", capacity=40, start_depot="D", end_depot="D",
             breaks=[{"earliest_start": 11 * 3600, "latest_start": 13 * 3600, "duration": 1800}])
```

On the way to each visit, the next break is taken by the first of these rules that applies:

1. while waiting for the visit's window to open, if the break fits there whole. Nothing is delayed;
2. later, if it can still start in its window after this visit;
3. now, before driving on. Every later arrival moves back by the break, and by any wait for `earliest_start`.

- A break that starts after its `latest_start` costs `vehicle_break_cost`: the minutes late, rounded up.
- A break still open after the last visit is taken before the route ends, unless its `earliest_start` is at that end or later. An unused vehicle takes none.
- Arrival times, the route end and every limit on them include the breaks.
- Give breaks windows that do not overlap. After a break taken while waiting, the next one waits for a later leg even when that makes it late.

`RouteSolution.breaks` says when and where each route takes its breaks: `break_index`, `start_time`, `duration` and `position` (the number of visits before it). `vehicle_metrics[...].break_seconds` adds them up.

## Capacity dimensions

`capacity` and `demand` are one dimension. Add others, such as weight and volume, with `capacities` and `demands`, in the same order:

```python
VehicleModel(id="truck-1", capacity=40, capacities=[1200, 18], start_depot="D")   # pallets; kg, m3
VisitModel(id="shop", location=..., demand=2, demands=[350, 4])
```

- Every vehicle lists the same number of capacities. A visit may list fewer demands: the rest are 0.
- `vehicle_capacities_cost` adds the excess over the dimensions, so use units of comparable size.
- `capacity` stays in force. If you need only the extra dimensions, give a large `capacity` and `demand=0`.

## Pickups on the route

A visit's load comes from the depot unless `picked_up_at` names another visit of its [group](#visit-groups), where the vehicle picks it up. A pickup-and-delivery order is two visits, and depot deliveries can ride on the same routes:

```python
VisitModel(id="o7-pickup", group="o7", location=..., demand=0)
VisitModel(id="o7-delivery", group="o7", after=["o7-pickup"], picked_up_at="o7-pickup",
           location=..., demand=3, demands=[120])
VisitModel(id="shop", location=..., demand=5)                     # from the depot
```

- `picked_up_at` must also be in `after` (`ValueError` otherwise).
- Each visit keeps its own window, service time and unassigned penalty.
- When any visit sets it, the two capacity constraints check the **peak load**, the most the vehicle carries at any one point, instead of the summed demand. Your `constraints=` must include at least one of them.
- `min_capacity_utilization_cost` and `vehicle_metrics[...].load` stay the summed demand.

## Several trips: reload stops

A visit with `reload=True` is a stop where the vehicle loads again: it takes on the loads of the visits up to its next reload stop or the end of the route. Give it the depot's location and the loading time as `service_duration`.

```python
depot = (37.50, 127.00)
visits = [VisitModel(id=f"c{i}", location=(37.50 + 0.01 * i, 127.01), demand=5, service_duration=300)
          for i in range(4)]
reload = VisitModel(id="reload-1", location=depot, demand=0, reload=True, service_duration=900)
vehicles = [VehicleModel(id=f"V{k}", capacity=10, start_depot="D", end_depot="D", fixed_cost=100_000)
            for k in range(2)]
solution = vrp.solve(
    RoutingInput(depots=[DepotModel(id="D", location=depot)], vehicles=vehicles, visits=[*visits, reload]),
    time_limit_seconds=1,
)
print({v: [s.visit_id for s in stops] for v, stops in solution.routes.items() if stops})
# One vehicle, two trips, such as c0 c1 reload-1 c2 c3, instead of two vehicles
```

- **Up to k trips per vehicle: give k - 1 reload stops per vehicle.** Each is served once, by any vehicle. To keep one to some vehicles, list it in the other vehicles' `forbidden_visits` ([profile visits](#profile-visits)). A large surplus slows the search.
- The capacity constraints check the peak load of each trip. Your `constraints=` must include at least one of them.
- A reload stop has demand 0 and no `demands`, `group`, `after` or `picked_up_at` (`ValueError` otherwise).
- It is optional and does not count toward `max_stops`. Unused ones are not in `unassigned`, and cost nothing unless you set `unassigned_penalty_minutes`.
- Its driving and service time count like any visit's, and so does its place in `latency_cost` and the two radius constraints.
- `vehicle_metrics[...].trips` counts the trips that serve at least one visit; `stops` leaves reload stops out.

## Backhauls: collections on the way back

A visit with `backhaul=True` is a **collection**, such as a return or empty pallets. Its load is picked up there and carried to the end of the trip: the end depot, the next reload stop or, on an open route, the last stop.

A **rear-loaded** vehicle cannot reach a delivery behind what it collected. With `backhauls_last=True`, every backhaul of a trip comes after every delivery of a depot load. Other vehicles mix them freely.

```python
VisitModel(id="shop-12", location=..., demand=4)                         # delivery
VisitModel(id="return-7", location=..., demand=2, backhaul=True)         # collection
VehicleModel(id="rear-1", capacity=20, start_depot="D", end_depot="D", backhauls_last=True)
```

- The capacity constraints check the peak load. Your `constraints=` must include one of them when a visit is a backhaul, and `backhaul_order_cost` when a vehicle sets `backhauls_last`.
- `backhaul_order_cost` counts the (backhaul, delivery) pairs of a trip served backhaul first. A visit with no demand or with `picked_up_at` may go anywhere.
- A backhaul is no reload stop, has no `picked_up_at`, and is no other visit's `picked_up_at` (`ValueError`). It may be in a group.
- To drop collections before deliveries, give them a lower `unassigned_penalty_minutes`.

## How it searches

- **Start**: cheapest insertion, the visits with the tightest window first, then the larger demand. Groups go first, each whole on one vehicle, or stay out whole.
- **Moves**: small moves inside and between routes, and stronger steps, each a small share of all steps: an iterated local search (ruin a few visits, repair, polish the neighbourhood), ruin and recreate, emptying a route, ejection chains and a descent on nearby routes. Weights: `config.moves` and `config.strategies`.
- **Groups** move as a unit with `groupRuinRecreate` (`ruin_recreate.group_ruin`, `ruin_recreate.group_ruin_max_visits`). It runs only when a plan has a group of two or more.
- **Neighbours** are the 25 nearest visits by driving time (`selection.driving_time_nearby_size`). With wide windows and about 600 visits or more, `selection.driving_time_nearby_wait_weight = 0.02` and `selection.driving_time_nearby_late_weight = 1` gave better plans: they also rank by how well the windows fit. Both are 0 by default, because smaller plans gain nothing.
- **For larger plans** a longer iterated local search with `acceptance.adaptive_penalty` gave better routes than the defaults, but not where the fleet is barely enough: [Longer iterated local search](python.md#longer-iterated-local-search).
- The rule for accepting moves is `acceptance.rule`: [Choosing the acceptance rule](../../solving.md#choosing-the-acceptance-rule).

[cpp.md](cpp.md#how-it-runs-on-the-generic-engine) has the details.

## Enterprise constraints

These 31 constraints belong to the optimaru Enterprise edition. You can name them here, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level below is the one with `level=None`. Indices are positions in the problem's lists. More: [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `deadhead_cost` | soft | `max_meters`, `per_vehicle` | Meters of a route's first leg (start depot to first stop) and last leg (last stop to end depot, when the route returns) together, beyond the vehicle's allowance: max_meters for every vehicle, or per_vehicle. One unit of cost is one meter over; 0 means every route works close to its depots. |
| `direct_sequence_cost` | hard | `pairs`, `either_order` | Listed pairs (first, second) whose second visit is not the very next stop after the first on the same route; with either_order on, the two only have to be next to each other. A pair is counted when its first visit is served, wherever the second is; a reload stop between them breaks the sequence. One unit of cost is one broken pair; 0 means every served pair is driven back to back. |
| `driver_consistency_cost` | soft | `previous_vehicle` | Visits served by another vehicle than the one listed for them in previous_vehicle, so that customers keep the driver they know. One unit of cost is one such visit; 0 means every listed visit keeps its vehicle. |
| `emission_cost` | soft | `grams_per_meter`, `per_vehicle`, `load_factor` | Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit of cost is one gram; 0 means nothing is driven. |
| `fleet_makespan_cost` | soft | none | Seconds from the earliest departure to the latest route end over the vehicles that serve a visit, so that the whole day's work is finished as early as possible. One unit of cost is one second; 0 means no vehicle goes out. |
| `group_contiguity_cost` | soft | `visit_groups` | For each route and each group label (visit_groups: visit, group label), the number of separate runs of that group's visits beyond one: a building, a street or a customer whose stops should be served one after another. Visits without a label interrupt a run; reload stops do not. One unit of cost is one interruption; 0 means every route serves each group in one go. |
| `incompatible_visits_cost` | hard | `pairs` | Pairs of visits that must not be served by the same vehicle, such as food and chemicals, or two customers who must not share a truck. One unit of cost is one listed pair on one route; 0 means no route holds both visits of a pair. |
| `last_in_first_out_cost` | hard | none | Visits whose load, picked up at an earlier visit of their group (picked_up_at), is not the last load still on board when it is delivered, so that a rear-loaded vehicle never has to move other loads to reach it. One unit of cost is one such delivery; 0 means every load comes off in reverse loading order. |
| `load_distance_cost` | soft | none | The load on board times the meters driven, summed over every leg of every route, so that heavy drops come early and little is hauled far. The load follows the route as the capacity cost reads it. One unit of cost is one unit of load carried one meter; 0 means nothing is carried anywhere. |
| `max_continuous_driving_cost` | hard | `max_driving_seconds`, `min_rest_seconds` | Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds (a break, or waiting at a stop). The defaults are four and a half hours and 45 minutes. One unit of cost is one second over; 0 means no driver drives longer than the limit without resting. |
| `max_continuous_work_cost` | hard | `max_work_seconds`, `min_rest_seconds` | Seconds a driver works (driving and service together) beyond max_work_seconds since the last rest of at least min_rest_seconds (a break, or waiting at a stop). The defaults are six hours and 30 minutes. One unit of cost is one second over; 0 means no driver works longer than the limit without resting. |
| `max_route_distance_cost` | hard | `max_meters`, `per_vehicle` | Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it. |
| `max_time_in_vehicle_cost` | hard | `max_seconds`, `per_visit` | Seconds a visit's goods spend on the vehicle beyond their limit (max_seconds for every visit, or per_visit), for perishable or chilled loads. The time runs from when the goods were loaded (the route's departure, the departure from the last reload stop before the visit, or from the visit that picked them up on the route) to the start of the visit's service. One unit of cost is one second over; 0 means every load is delivered in time. |
| `max_vehicles_used_cost` | hard | `value`, `vehicles` | Vehicles that serve at least one visit beyond value, counted over the listed vehicles (vehicles; not set = every vehicle), such as only three of the hired trucks at once. One unit of cost is one vehicle too many; 0 means at most value of the counted vehicles go out. |
| `max_visits_per_type_cost` | hard | `visit_types`, `limits` | Visits of a type (visit_types: visit, type label) on one vehicle beyond that type's limit (limits: type label, most visits per vehicle), such as at most two installations per technician a day. A type without a limit is free. One unit of cost is one visit too many; 0 means no vehicle exceeds a limit. |
| `max_waiting_time_cost` | soft | `max_seconds` | Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. One unit of cost is one second over; 0 means no stop makes the driver wait longer than the limit. |
| `min_route_duration_cost` | soft | `min_seconds`, `per_vehicle`, `used_only` | Seconds a route's duration (from the vehicle's departure to the end of its route) falls short of the minimum: min_seconds for every vehicle, or per_vehicle, such as guaranteed paid hours. With used_only (the default) a vehicle with no visit is not counted; without it an idle vehicle is short of its whole minimum. One unit of cost is one second short; 0 means every counted vehicle works its minimum. |
| `min_stops_cost` | soft | `min_stops`, `per_vehicle` | Stops a used vehicle falls short of its minimum: min_stops for every vehicle, or a minimum of its own in per_vehicle. A vehicle with no visit is not counted, and reload stops are not stops. One unit of cost is one missing stop; 0 means every vehicle that goes out has enough stops to be worth sending. |
| `planned_arrival_deviation_cost` | soft | `planned`, `tolerance_seconds` | Seconds between the start of a visit's service and the time already promised for it (planned: visit, seconds on the plan's clock), beyond tolerance_seconds either way, so that a re-plan keeps the appointments customers were told. An unassigned visit is not counted. One unit of cost is one second off; 0 means every listed visit starts when it was promised. |
| `required_companion_cost` | hard | `visit_types`, `requires` | Visits of a dependent type (visit_types: visit, type label) on a vehicle that serves no visit of the type it requires (requires: dependent type, required type), such as a delivery that needs the equipment another stop of the same route loads. One unit of cost is one such visit; 0 means every dependent visit rides with a visit of its required type. |
| `route_compactness_cost` | soft | none | Meters, in a straight line, between each visit and the centre of the visits on its route, so that routes cover tight areas that do not overlap. One unit of cost is one meter; 0 means every route serves a single place. |
| `soft_deadline_cost` | soft | `deadlines`, `priorities` | Seconds a visit starts after its soft deadline (seconds on the plan's clock, like the time windows), times the visit's priority in priorities (1 when not listed). Unlike a time window, being late is allowed but costs. One unit of cost is one weighted second late; 0 means every deadline is met. |
| `synchronized_arrival_cost` | hard | `visit_groups`, `tolerance_seconds` | For each group of visits (visit_groups: visit, group label), such as a job that needs two crews at once, the seconds between the earliest and the latest service start of its served visits beyond tolerance_seconds. The visits may be on different vehicles. One unit of cost is one second apart; 0 means every group starts within the tolerance. |
| `territory_cost` | soft | `visit_zones`, `vehicle_zones` | Visits served by a vehicle whose territories do not include the visit's zone. A visit without a zone, or a vehicle without territories, is never counted. One unit of cost is one such visit; 0 means every vehicle stays in its own territories. |
| `vehicle_overtime_cost` | soft | `regular_end_seconds`, `per_vehicle` | Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of overtime; 0 means every route ends within regular hours. |
| `visit_position_cost` | hard | `first`, `last` | Visits listed in first that are not the first stop of their route, and visits listed in last that are not the last stop, such as a pickup that must come before everything else or a drop at the end of the day. Reload stops are not counted as stops. One unit of cost is one such visit; 0 means every listed visit that is served opens or closes its route as asked. |
| `visit_time_gap_cost` | hard | `pairs`, `min_gap_seconds`, `max_gap_seconds`, `from_end` | For each listed pair (first, second), the seconds by which the second visit's service starts outside the allowed gap after the first: no sooner than min_gap_seconds and, when set, no later than max_gap_seconds, counted from the end of the first visit's service (from its start with from_end off). The two visits may be on different vehicles; a pair with an unassigned visit is not counted. One unit of cost is one second outside the gap; 0 means every pair keeps its gap. |
| `visit_vehicle_cost` | soft | `costs` | The sum of the listed costs (visit, vehicle, cost) over the visits served by that vehicle: a fee per order, a technician's ranking for a customer, or any graded preference. A pair that is not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no visit is on a vehicle it has a cost with. |
| `waiting_time_cost` | soft | `rate`, `per_vehicle` | Seconds the vehicles wait at stops between arriving and starting service, times the vehicle's rate (rate for every vehicle, or per_vehicle), so that idle time is priced apart from driving. One unit of cost is one second waited at rate 1; 0 means every service starts on arrival. |
| `workload_balance_cost` | soft | `measure`, `vehicles`, `used_only` | The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration or driving time (seconds), driving distance (meters), stops, or load. One unit of cost is one unit of that measure; 0 means every counted vehicle does the same amount of work. |
| `zone_switch_cost` | soft | `visit_zones` | Times a route moves from a stop in one zone to a stop in another (visit_zones: visit, zone label), so that a route finishes one area before entering the next. Visits without a zone and reload stops are passed over. One unit of cost is one change of zone; 0 means every route stays in a single zone. |

## Starting from an existing solution

`with_initial_solution(request, solution)` starts the search from a solution or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.vehicle_routing.models import RoutePlanRequest, solve_request, with_initial_solution

request = RoutePlanRequest(model_input=problem, time_limit_seconds=2)
better = solve_request(with_initial_solution(request, solution))
```

It writes each vehicle's `initial_route`, a list of visit ids, which you can also write yourself. The construction places only the visits in no route. With `time_limit_seconds=0` a complete solution comes back as it went in. An unknown id or a visit routed twice raises `ValueError`.

To replan with few changes, pick `DisruptionCost(reference=solution)` next to the other constraints: [python.md](python.md#replanning) has an example.

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/vehicle_routing/cpp/vrp/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**sequence** shape: a vehicle's `visitIndices`, plus the unassigned pool) |
| `model/schedule.hpp` | the times of a route: arrivals, windows, breaks |
| `score/constraint/` | one component per constraint; `constraints.hpp` makes the default set from the files. `route_sums.hpp` keeps the sums of every route, which many of them read |
| `score/calculation/score_calculator.cpp` | the derived fields of a plan: the vehicle and the arrival time of each visit |
| `move/custom/` | moves of your own: a new file `<subject>_move.hpp` is registered by the build and gets its switch in `config.custom_moves`. `group_moves.cpp` holds `groupRuinRecreate`, which `config.ruin_recreate.group_ruin` turns on, and the insertion scan is beside it |
| `solver.cpp` | the engine setup: `construction.difficulty` orders the first visits, `registerMoves` takes a ruin of your own |

Build and test:

```sh
OPTIMARU_USE_CASES=vehicle_routing uv sync && uv run pytest -q tests/vehicle_routing
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
ctest --test-dir build --output-on-failure     # vrp_test, vrp_plugin_test, vrp_group_moves_test
```

## Benchmark

[`benchmarks/vehicle-routing`](../../../benchmarks/vehicle-routing/README.md) compares this use case with the OR-Tools Routing solver on public instances, every route rechecked by an independent scorer. In the run of 2026-12-27 (30 s per run, one thread, optimaru 0.22.0) the mean gap to the best known on the 100 instances of CVRPLIB Set X was 1.42%, against 6.22%. Solomon and Gehring & Homberger instances (time windows) are measured there too.
