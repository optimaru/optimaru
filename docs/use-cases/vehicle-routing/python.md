# optimaru.vehicle_routing (Python)

How to call the vehicle-routing solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a request

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.models import (DepotModel, RoutePlanRequest, RoutingInput,
                                VehicleModel, VisitModel, solve_request)

problem = RoutingInput(
    depots=[DepotModel(id="D1", location=(37.5665, 126.9780))],
    vehicles=[VehicleModel(id="V1", capacity=10, start_depot="D1")],
    visits=[VisitModel(id="C1", location=(37.57, 126.982), demand=3,
                       min_start_time=8 * 3600, max_end_time=18 * 3600, service_duration=600)],
)
solution = vrp.solve(problem, time_limit_seconds=2)           # a RouteSolution

request = RoutePlanRequest(model_input=problem, time_limit_seconds=2)   # or .model_validate_json(text)
solution = solve_request(request)                             # the same: the problem and its settings in one object
print(solution.routes, solution.score, solution.total_driving_seconds)
```

| `RouteSolution` field | Meaning |
|---|---|
| `routes` | vehicle id -> its stops in order (`visit_id`, `arrival_time`, `demand`) |
| `unassigned` | ids of the visits left out; unused reload stops are not listed |
| `score`, `feasible` | the score as text; whether hard is 0 |
| `total_driving_seconds`, `total_driving_meters` | summed over the vehicles |
| `vehicle_metrics` | per vehicle: stops, trips, load, driving, waiting, service and break seconds, route end |
| `breaks` | vehicle id -> the [breaks](README.md#driver-breaks) its route takes |

- **hard** = `-(broken rules)`. 0 means feasible.
- **medium** = `-(penalty minutes of the visits left out)`.
- **soft** = `-(driving seconds + the other soft costs)`.
- The metrics are computed from the finished routes and never scored.
- `arrival_time` is before any wait. Service starts at `models.service_start(visit, arrival_time)`, for a visit of a compiled plan.

`on_new_best` is refused with a model. [One way to solve](../../solving.md) lists the settings of a request.

## Where a visit would fit

Write a plan into the request and ask. Nothing is solved again and nothing is sent to the API:

```python
from optimaru.vehicle_routing.models import explain_request, recommend_request, with_initial_solution

seeded = with_initial_solution(request, solution)
recommend_request(seeded, "C1", top=3)  # [{"list": "V1", "positions": [0], "score": "...", ...}]
explain_request(seeded)                 # each routed visit unassigned; each unassigned visit's best place
```

On a compiled plan, use `vrp.recommend_placements`, `vrp.explain_placements` and [`vrp.unassigned_reasons`](README.md#why-is-a-visit-unassigned).

## Depots and travel profiles

A route starts at its vehicle's `start_depot` and ends at its `end_depot`, or at its last visit without one. Depots and visits share one id space. An unused vehicle drives nothing, even when its two depots differ.

`RoutingInput.profiles` holds each travel profile's `durations` (seconds) and `distances` (meters) as `{from_id: {to_id: value}}`. `VehicleModel.profile` picks one, `"default"` unless set:

```python
from optimaru.vehicle_routing.models import TravelProfile

profiles = {
    "car": TravelProfile(durations={"D1": {"C1": 300}, "C1": {"D1": 320}},
                         distances={"D1": {"C1": 2_100}, "C1": {"D1": 2_300}}),
    "bike": TravelProfile(durations={"D1": {"C1": 700}, "C1": {"D1": 720}}),
}
# RoutingInput(..., profiles=profiles), and VehicleModel(..., profile="bike")
```

- Without profiles, or without one of the two dicts, a vehicle drives straight lines at 50 km/h.
- A pair the dicts leave out costs the profile's `missing_value` (10,000,000), so routes avoid that leg. A place to itself costs 0 unless given.
- `ValueError`: an empty dict, a negative value, an id that is no depot or visit, or a vehicle that names an unknown profile.
- `same_travel_as="car"` takes the travel of the profile `car`. Use it for profiles that differ only in their [visit lists](README.md#profile-visits).
- `travel_time_cost` prices the seconds. `travel_distance_cost` prices the meters and is off by default; it slows the search on long routes. The solution reports the meters either way.
- `VehicleModel.unit_distance_cost` (default 1) is what one of a vehicle's meters costs in `travel_distance_cost`: a price per meter for a hired truck, 0 for your own. It does nothing until that constraint has a weight.

## Several windows, breaks and capacity dimensions

```python
from optimaru.vehicle_routing.models import BreakModel

VehicleModel(id="V1", capacity=40, capacities=[1200, 18], start_depot="D1", end_depot="D1",
             breaks=[BreakModel(earliest_start=11 * 3600, latest_start=13 * 3600, duration=1800)])
VisitModel(id="C1", location=(37.57, 126.982), demand=2, demands=[350, 4], service_duration=600,
           time_windows=[(9 * 3600, 12 * 3600), (14 * 3600, 18 * 3600)])
```

The rules are in the guide: [time windows](README.md#time-windows), [driver breaks](README.md#driver-breaks), [capacity dimensions](README.md#capacity-dimensions).

## The engine object

A `VehicleRoutePlan` is the compiled problem. `solve` solves it in place and returns it. Get one from `request.to_core()` or `models.to_plan(problem)`, or build it:

```python
locations = [vrp.Location(37.5665, 126.9780),   # index 0: the depot
             vrp.Location(37.5700, 126.9820)]   # index 1: a customer
vehicles = [vrp.Vehicle("V1", capacity=10, start_location_index=0, departure_time=7 * 3600)]
visits = [vrp.Visit("C1", "Customer 1", location_index=1, demand=3,
                    min_start_time=8 * 3600, max_end_time=18 * 3600, service_duration=600)]
plan = vrp.VehicleRoutePlan("demo", locations, vehicles, visits)
vrp.solve(plan, time_limit_seconds=2.0, random_seed=42)
print(plan.score, plan.routes())       # 0hard/0medium/-38soft {'V1': ['C1']}
```

| In the JSON model | On the compiled plan |
|---|---|
| `start_depot`, a visit's `location` | `Vehicle.start_location_index`, `Visit.location_index`: positions in `locations` |
| `end_depot` | `Vehicle.end_location_index`, -1 (the default) for an open route |
| `durations`, `distances` of the profiles | `durations=`, `distances=`: one square matrix over the locations per profile; `Vehicle.profile_index` picks one. A matrix not given comes from the coordinates |
| `forbidden_visits`, `preferred_visits` | `profile_visits=[vrp.ProfileVisits(...)]`, `Vehicle.profile_visits_index` |
| `group`, `after`, `picked_up_at` | `Visit.group_index`, `Visit.after_visit_indices`, `Visit.pickup_visit_index` (-1 = none) |
| `breaks` | `vrp.Break(earliest_start, latest_start, duration)`; after a solve `Vehicle.break_start_times` and `Vehicle.break_positions` (-1 = not taken) |
| the other fields | the same names |

- Give the vehicles of one depot the same `start_location_index`. The moves that skip equal idle vehicles compare it.
- `vrp.calculate_score(plan)` scores the routes as they are, on the default constraints, and stores it in `plan.score`.
- Two vehicles or visits with one id, a negative quantity, or an index that names nothing raise `ValueError` on every solve and score.
- With an API key set, only a model or a request can be solved ([Solving on the optimaru API](../../api.md)).

## Choose and weigh constraints

```python
from optimaru.vehicle_routing.constraints import LatencyCost, get_constraints, score

vrp.constraint_info()      # every constraint with its default level and weight
picks = [LatencyCost(weight=0.01) if spec.name == "latency_cost" else spec for spec in get_constraints()]
vrp.solve(plan, time_limit_seconds=1.0, constraints=picks)

raw = vrp.constraint_costs(plan)      # {name: {"costs": [per vehicle, or one total], "weight": ..., "level": ..., ...}}
score(raw, picks)                     # the score of those costs with any picks, without solving
```

[Constraints: names and knobs](../../constraints.md) explains the knobs and the fields of `constraint_costs`. An entry's `"units"` lists the vehicles it evaluates.

## Solver settings

`vrp.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = vrp.SolverConfig()
config.stop.step_limit = 100_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
vrp.solve(plan, config=config)
```

The default time limit is 30 seconds, and it still applies next to a step limit. [How it searches](README.md#how-it-searches) names the settings of the moves; [`_core.pyi`](../../../optimaru/vehicle_routing/_core.pyi) lists every setting.

- `strategies.granular_descent = False` replaces the descent on nearby routes with a cheaper sampled one.
- `strategies.iterated_local_search_near = False` makes the iterated local search look again at every visit of a changed route: fewer iterations in the same time on long routes.

### Longer iterated local search

On the public benchmark instances of 150 visits and more these settings gave clearly shorter routes in the same time than the defaults:

```python
config = vrp.SolverConfig()
config.selection.driving_time_nearby_wait_weight = 0.2
config.selection.driving_time_nearby_late_weight = 1.0
config.strategies.iterated_local_search_weight = 0.5
config.strategies.iterated_local_search_min_ruin = 5
config.strategies.iterated_local_search_max_ruin = 20
config.acceptance.adaptive_penalty = True
```

`acceptance.adaptive_penalty` lets the search pass through plans that break a hard constraint, such as an overloaded vehicle. What a hard point costs follows the search, so that about half of the candidates are feasible. The plan you get is still the best one found, hard before soft. The penalty begins once a plan serves every visit: where vehicles are too few for that, or the soft cost of the plan is 10^9 or more, the setting changes nothing.

Mean gap to the best known distance, one start, 15 seconds, two seeds (2 cores, x86-64 Linux):

| Instances | Defaults | The settings without the penalty | All of them |
| --- | ---: | ---: | ---: |
| X, 10 instances of 152 to 894 visits | 2.45% | 1.81% | 1.54% |
| Gehring & Homberger, 12 instances of 200 to 1,000 visits | 6.85% | 3.67% | 3.39% |
| X with the least number of vehicles, 8 instances (12 seconds, three seeds) | 1.99% | 2.32% | 2.18% |

- Keep the defaults when the fleet is barely enough or too small, or compare first: with the least number of vehicles, two of the eight instances got clearly worse (5.0% to 8.6%, and 2.2% to 4.0%).
- Do not turn on the penalty alone. With the other settings at their defaults the Gehring & Homberger instances got worse (7.87%).

## Replanning

Pick `DisruptionCost` with the earlier plan as its reference to solve a changed problem without moving more than needed ([Replanning with minimal disruption](../../solving.md#replanning-with-minimal-disruption)):

```python
from optimaru.vehicle_routing import disruption
from optimaru.vehicle_routing.constraints import DisruptionCost, get_constraints
from optimaru.vehicle_routing.models import solve_request

first = solve_request(request)
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100, predecessor_weight=0.1)]
again = solve_request(changed_request, constraints=picks)
disruption(changed_request, again, first)  # DisruptionReport(changed=..., by_unit={vehicle id: ...}, reordered=...)
```

Vehicles and visits that the changed request no longer has drop out of the reference.

## Parameters and their costs

A field that acts only through a cost (`max_end_time`, `breaks`, `group`, ...) is refused with `ValueError` when your `constraints=` leave that cost out. A pick at weight 0 is enough. A compiled plan is solved as given. `models.parameter_uses(problem)` lists the fields a problem sets; [Parameters and their costs](../../input-fields.md) has the table.
