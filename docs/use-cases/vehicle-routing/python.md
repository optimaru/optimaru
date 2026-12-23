# optimaru.vehicle_routing (Python)

Python bindings for the C++ vehicle-routing example in
[`optimaru/vehicle_routing/cpp`](../../../optimaru/vehicle_routing/cpp) — one solver, one module.

**The problem:** vehicles with capacities start from their depots;
customer visits have demands, time windows and service durations. Decide
which vehicle serves which visits, in what order, driving as little as
possible. Routes are open by default — a vehicle ends its day at its last
visit; give a vehicle an `end_depot` (its start depot or another) to charge
and time the leg there. A visit may have several time windows, a vehicle extra
capacity dimensions (weight, volume) and driver breaks, a reload stop at a depot lets
a vehicle make several trips, and a backhaul visit collects a load on the way back (served
after the deliveries on a rear-loaded vehicle). `RouteSolution.vehicle_metrics`
reports per-vehicle stops, trips, load, driving seconds and meters, waiting, service and break
seconds and the route end time; these are post-processed from the finished routes
(`vehicle_metrics()`) and never scored. `RouteSolution.breaks` lists the breaks each
route takes and when.

## Install and test

```sh
OPTIMARU_USE_CASES=vehicle_routing uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/vehicle_routing
```

## Usage

```python
from optimaru import vehicle_routing as vrp

locations = [vrp.Location(37.5665, 126.9780),   # index 0: the depot
             vrp.Location(37.5700, 126.9820)]   # index 1: a customer
vehicles = [vrp.Vehicle("V1", capacity=10, start_location_index=0,
                        departure_time=7 * 3600)]
visits = [vrp.Visit("C1", "Customer 1", location_index=1, demand=3,
                    min_start_time=8 * 3600, max_end_time=18 * 3600,
                    service_duration=600)]
plan = vrp.VehicleRoutePlan("demo", locations, vehicles, visits)

vrp.solve(plan, time_limit_seconds=2.0, random_seed=42)   # in place; returns the plan

print(plan.score)                      # 0hard/0medium/-38soft
print(plan.routes())                   # {'V1': ['C1']}
```

`vrp.solve` also takes `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert` (re-verifies every incremental score against a full recompute; a
debugging aid, much slower), `on_new_best`, `constraints` and a full `config`: a
`vrp.SolverConfig`, whose fields the keywords override on a copy.
`vrp.Solver(config).solve(plan)` runs the same solver locally. Set options on
`config` before constructing the solver.
`config.acceptance.rule` chooses the rule local search accepts a move by (late
acceptance by default); its parameters are listed under
[Choosing the acceptance rule](../README.md#choosing-the-acceptance-rule).

- Times are integer **seconds from a common day start** (`8 * 3600` = 08:00).
- Capacities, demands (in every dimension), service durations and the values of given
  matrices are 0 or more, and every index names something the plan has (a location, a
  profile, a visit): a plan that says otherwise is refused with `ValueError`, when it is
  made and again by every solve and score, since `plan.vehicles` can be assigned later.
  `VehicleModel` and `VisitModel` refuse the same negative values.
- Every vehicle and every visit has an id of its own: `routes()` and every other result are
  read by id, so a plan with two vehicles or two visits of one id is refused with
  `ValueError` (the models refuse the same).
- Vehicles of one depot should share its location index (`start_location_index`):
  the operators that skip equivalent idle vehicles compare indices.
- `VehicleRoutePlan` takes one driving-seconds and one driving-meters matrix per
  travel profile (`durations=`, `distances=`, lists of square matrices over the
  locations; `Vehicle.profile_index` picks one). A matrix not given is
  precomputed from the coordinates when the plan is constructed: haversine
  meters, and those meters at 50 km/h for the seconds. `Vehicle.end_location_index`
  is where the route ends, -1 (the default) for an open route.
- Score (hard, medium, soft; lexicographic), at the default weights: **hard** =
  capacity excess (`vehicle_capacity_cost`) + time-window lateness
  (`max_end_time_cost`) (0 = feasible), **medium** = −(penalty minutes of
  unassigned visits, `unassigned_visits_cost`; folded into the engine's soft as
  `medium * 10^9`), **soft** = −(total driving seconds, `travel_time_cost`).
- Visits that share `Visit.group_index` are one job: they ride one vehicle
  together or all stay unassigned, and `Visit.after_visit_indices` puts a
  partial order on them (`visit_group_cost`, `visit_order_cost`, both hard;
  `VisitModel.group` and `VisitModel.after` in the JSON layer). See
  [Visit groups](README.md#visit-groups).
- `Visit(..., time_windows=[(start, end), ...])` gives a visit several windows instead
  of `min_start_time` / `max_end_time` (`max_end_time_cost` measures lateness against the
  last); `Vehicle(..., capacities=[...])` and `Visit(..., demands=[...])` add capacity
  dimensions (`vehicle_capacities_cost`, hard); `Vehicle(..., breaks=[vrp.Break(earliest_start,
  latest_start, duration)])` lists the driver's breaks (`vehicle_break_cost`, hard, for one
  that starts late), and after a solve or `calculate_score` `Vehicle.break_start_times` and
  `Vehicle.break_positions` say where the route takes them. The same fields on
  `VisitModel` / `VehicleModel` in the JSON layer. See [Time windows](README.md#time-windows),
  [Driver breaks](README.md#driver-breaks) and [Capacity dimensions](README.md#capacity-dimensions).
- `Visit(..., pickup_visit_index=k)` (`VisitModel.picked_up_at` in the JSON layer) picks the
  visit's load up at visit `k` of its group, one of its `after_visit_indices`, instead of at
  the depot; the capacity costs then hold each route's peak load. See
  [Pickups on the route](README.md#pickups-on-the-route).
- `Visit(..., reload=True)` (`VisitModel.reload`) is a reload stop: the vehicle takes on the
  depot loads of the visits up to its next reload stop there, so a route makes one trip more
  per reload stop it holds and the capacity costs hold each trip's load. It has no demand, does
  not count toward `max_stops` and is optional; `VehicleMetrics.trips` counts the trips. See
  [Several trips: reload stops](README.md#several-trips-reload-stops).
- `Visit(..., backhaul=True)` (`VisitModel.backhaul`) is a collection: its load is picked up
  there and carried to the end of its trip, and the capacity costs hold each route's peak load.
  `Vehicle(..., backhauls_last=True)` (`VehicleModel.backhauls_last`) is a rear-loaded vehicle:
  in each trip its backhauls come after its deliveries of depot loads (`backhaul_order_cost`).
  See [Backhauls](README.md#backhauls-collections-on-the-way-back).
- `Vehicle(..., unit_distance_cost=c)` (`VehicleModel.unit_distance_cost`, default 1.0) is
  what one of that vehicle's driving meters costs in `travel_distance_cost` (opt-in, weight
  0 by default); see [Depots and travel profiles](#depots-and-travel-profiles).
- `VehicleRoutePlan(..., profile_visits=[vrp.ProfileVisits(forbidden, preferred)])`
  lists, per kind of vehicle, the visits it may not serve and those it is preferred
  for; `Vehicle.profile_visits_index` picks one (-1 for none). Scored by
  `profile_forbidden_visit_cost` (hard, always on) and `profile_preferred_visit_cost`
  (soft); `TravelProfile.forbidden_visits` and `preferred_visits` in the JSON layer.
  See [Profile visits](README.md#profile-visits).
- `vrp.constraint_info()` lists every constraint with its default level and
  weight (the C++ components' `kDefaultLevel` / `kDefaultWeight`);
  `optimaru.vehicle_routing.constraints` picks, re-weights and flips them for
  `Solver.solve_with_constraints` / `solve_request(..., constraints=...)`. Every
  constraint takes five knobs (`weight`, `level`, `exponent` and the keyword-only
  `offset` / `clip`) and may be picked several times, each pick with its own knobs
  (`[TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)]` is the driving time
  plus the square of every second beyond one hour per vehicle). The constraint table
  and the knobs are in the [use-case README](README.md#constraints).

The default VRP configuration also enables a granular descent (Toth & Vigo 2003):
nearby route pairs are searched with best-improvement relocate, swap, 2-opt,
2-opt* and bounded CROSS-exchange moves. Set `strategies.granular_descent = False` (or
lower `strategies.descent_weight`) when a cheaper sampled neighbourhood is preferred.
The iterated local search re-examines only the visits a change gave new neighbours instead of
every visit of a changed route (`strategies.iterated_local_search_near`, on by default): more
iterations in the same time on long routes. `False` re-examines every visit of a changed route
(see [cpp.md](cpp.md)).
The nearby visits the moves and the ruins look at are the nearest by driving time. With
`selection.driving_time_nearby_wait_weight` and `selection.driving_time_nearby_late_weight`
above 0 the time windows count too: two visits close on the map but at opposite ends of the
day drop down each other's lists (0 by default; 0.02 and 1 measured best on wide windows
from about 600 visits up, while on smaller plans they gain nothing and on Solomon they come
out slightly worse, see [cpp.md](cpp.md)). A visit with several windows counts as open from
its first window's start to its last window's end, so a plan made of visits open both morning
and afternoon gains little from it.

## JSON in, JSON out (pydantic)

`solve` takes the pydantic problem as well as the compiled one: the request's problem, a `models.RoutingInput`.
`solve(request.model_input, time_limit_seconds=2)` is `solve_request` of the request those keywords
describe and returns the same `RouteSolution`; `config` travels as the settings that differ from
the defaults, and `on_new_best` is refused (a request has no callback).

With an API key set (`optimaru.use_api`, `OPTIMARU_API_KEY`), both run on the optimaru API,
and `solve` of a compiled plan is refused: it is solved in place, which the API cannot do.
See [Solving on the optimaru API](../README.md#solving-on-the-optimaru-api).

```python
from optimaru.vehicle_routing.models import (DepotModel, RoutePlanRequest, RoutingInput,
                                VehicleModel, VisitModel, solve_request)

request = RoutePlanRequest(
    time_limit_seconds=2,
    model_input=RoutingInput(
        depots=[DepotModel(id="D1", location=(37.5665, 126.9780))],
        vehicles=[VehicleModel(id="V1", capacity=10, start_depot="D1")],
        visits=[VisitModel(id="C1", location=(37.57, 126.982), demand=3,
                           min_start_time=8 * 3600, max_end_time=18 * 3600,
                           service_duration=600)],
    ),
)
solution = solve_request(request)      # -> RouteSolution
print(solution.routes, solution.score, solution.total_driving_seconds)
```

To ask where a new or unassigned visit fits into a plan you already have, write the plan
into the request and ask; nothing is solved again and nothing is sent to the API:

```python
from optimaru.vehicle_routing.models import explain_request, recommend_request, with_initial_solution

seeded = with_initial_solution(request, solution)
recommend_request(seeded, "C1", top=3)  # [{"list": "V1", "positions": [0], "score": "...", ...}]
explain_request(seeded)                 # each routed visit unassigned; each unassigned visit's best place
```

`recommend_placements` and `explain_placements` answer the same on a compiled plan, with the
`Score` objects (see the use-case guide's "Recommend and explain placements").
`unassigned_reasons(plan)` is the short form for the visits left out: per unassigned visit,
the hard and medium constraints that get worse at its best place, the hardest first.

### Depots and travel profiles

A route starts at its vehicle's `start_depot` and ends at its `end_depot`; without
one (the default) the route is open and ends at its last visit. Depots and visits
share one id space: no depot may have a visit's id. An idle vehicle drives nothing,
even when its two depots differ.

Driving comes from the vehicle's travel profile (`VehicleModel.profile`, `"default"`
unless set). `RoutingInput.profiles` names each profile's pairwise driving seconds
(`durations`) and meters (`distances`), keyed by depot and visit ids,
`{from_id: {to_id: value}}`:

```python
from optimaru.vehicle_routing.models import TravelProfile

profiles = {
    "car": TravelProfile(durations={"D1": {"C1": 300}, "C1": {"D1": 320}},
                         distances={"D1": {"C1": 2_100}, "C1": {"D1": 2_300}}),
    "bike": TravelProfile(durations={"D1": {"C1": 700}, "C1": {"D1": 720}}),
}
# RoutingInput(..., profiles=profiles), and VehicleModel(..., profile="bike")
```

- A pair the dicts leave out costs the profile's `missing_value`, 10,000,000 by
  default (`MISSING_TRAVEL_VALUE`: about 116 days or 10,000 km), so a route avoids
  that leg wherever it can; a place to itself costs 0 unless given.
- A profile without `durations` or without `distances`, and every vehicle when
  `profiles` is empty, drives straight lines between the coordinates: haversine
  meters, and those meters at 50 km/h for the seconds. An empty dict is refused:
  it would make every pair missing.
- A vehicle naming a profile that `profiles` does not hold is refused, as is a
  dict keyed by an id that is no depot or visit.
- `same_travel_as="car"` drives a profile on the travel of the profile `car`, which
  gives its own: profiles that differ only in their visit lists (`forbidden_visits`,
  `preferred_visits`, see [Profile visits](README.md#profile-visits)) share one set
  of dicts and one matrix in the engine.
- `solve_request` turns each distinct travel into one square matrix over the depots,
  then the visits, before the solve. For 1,000 places with both dicts given (40 MB of
  JSON), parsing and validating the request took 0.11 s and building the matrices
  0.06 s on an M4 Max.
- `travel_time_cost` prices the seconds; `travel_distance_cost` (opt-in, weight 0)
  prices the meters. Its move previews walk the candidate route, where
  `travel_time_cost` answers from prefix sums, so it slows the search on long
  routes. `RouteSolution.total_driving_meters` and each vehicle's `driving_meters`
  report the meters either way.
- `VehicleModel.unit_distance_cost` (default 1.0, not negative) is what one of that
  vehicle's meters costs in `travel_distance_cost`: its raw cost is the route's meters
  times it. A hired truck paid per kilometer gets its price per meter, an owned van 0,
  so the meters of the vans cost nothing and the trucks drive only where they must.
  It acts only once `travel_distance_cost` has a weight: with the default picks the
  cost is there at weight 0, so the field is accepted and changes nothing until you
  weight it. A request whose picks leave that cost out while a vehicle sets the field
  is refused (see below). The reported `driving_meters` stay meters.

Everything round-trips through JSON (`model_validate_json` /
`model_dump_json`); fields are snake_case, classes PascalCase.

### Several windows, breaks and capacity dimensions

```python
from optimaru.vehicle_routing.models import BreakModel

VehicleModel(id="V1", capacity=40, capacities=[1200, 18], start_depot="D1", end_depot="D1",
             breaks=[BreakModel(earliest_start=11 * 3600, latest_start=13 * 3600, duration=1800)])
VisitModel(id="C1", location=(37.57, 126.982), demand=2, demands=[350, 4], service_duration=600,
           time_windows=[(9 * 3600, 12 * 3600), (14 * 3600, 18 * 3600)])
```

A solution then carries `breaks`, per vehicle that takes one: `BreakStop(break_index,
start_time, duration, position)`, `position` being how many of the route's visits come
before the break; `vehicle_metrics[...].break_seconds` adds up their durations, and
`end_time` includes them. `VisitStop.arrival_time` is the arrival at the visit, the breaks
before it included; service starts at `models.service_start(visit, arrival_time)`, when its
window opens. Where a route takes each break, and what a visit with several windows waits
for, is in the [guide](README.md#time-windows).

## Replanning

To solve a changed problem again without moving more than needed, pick `DisruptionCost` with
the earlier plan as its reference (in no default set; see the constraint table and
[Replanning with minimal disruption](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.vehicle_routing import disruption
from optimaru.vehicle_routing.constraints import DisruptionCost, get_constraints
from optimaru.vehicle_routing.models import solve_request

first = solve_request(request)
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100, predecessor_weight=0.1)]
again = solve_request(changed_request, constraints=picks)
disruption(changed_request, again, first)  # DisruptionReport(changed=..., by_unit={vehicle id: ...}, reordered=...)
```

The reference may name vehicles and visits the changed request no longer has: they drop out
(`models.disruption_reference`).

## Parameters and their costs

A request that sets a field which acts only through a cost, while its constraints leave
every such cost out, is refused with `ValueError` naming the field and the costs to add;
a pick at weight 0 counts. `models.parameter_uses(model)` lists the fields an input sets,
and [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
It is checked where the input is the JSON model (`solve_request`, `solve(model)`); a
compiled problem is solved as given.

## Files

```
optimaru/vehicle_routing/
├── __init__.py       re-exports the core
├── constraints.py    the constraint specs (one class per C++ component), built on optimaru/_constraint.py,
│                     then the Enterprise ones (enterprise_constraints(), no C++ component)
├── _constraints/     the spec classes constraints.py lists, one per file
├── models.py         pydantic request/response layer
├── _core.pyi         stubs of the compiled module
└── cpp/              bindings.cpp (the _core module, a thin wrapper), vrp/ (the C++ core), main.cpp (the demo)
tests/vehicle_routing/   correctness + model tests (pytest); cpp/ holds the C++ tests
```
