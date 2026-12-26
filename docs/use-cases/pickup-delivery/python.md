# optimaru.pickup_delivery (Python)

How to call the pickup-and-delivery solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a request

```python
from optimaru import pickup_delivery as pdp
from optimaru.pickup_delivery.models import PdpInput, PdpRequest, solve_request

problem = PdpInput.model_validate(data)                       # data: the problem as JSON
solution = pdp.solve(problem, time_limit_seconds=2)           # a PdpSolution

request = PdpRequest(model_input=problem, time_limit_seconds=2)     # or PdpRequest.model_validate_json(text)
solution = solve_request(request)                             # the same: the problem and its settings in one object
```

| `PdpSolution` field | Meaning |
|---|---|
| `routes` | vehicle id -> its stops in order (`stop_id`, `delivery_id`, `pickup`, `arrival_time`) |
| `unassigned` | ids of the requests left out |
| `score`, `feasible` | the score as text; whether hard is 0 |
| `total_driving_seconds`, `total_driving_meters` | summed over the vehicles |
| `vehicle_metrics` | per vehicle: stops, requests, peak load, delivered demand, driving, waiting and service seconds, route end |

- **hard** = `-(broken rules)`. 0 means feasible.
- **medium** = `-(service minutes of the requests left out, at least 1 each)`.
- **soft** = `-(driving seconds + the other soft costs)`.

`on_new_best` is refused with a model. [One way to solve](../README.md#one-way-to-solve) lists the settings of a request.

## Depots and travel profiles

`PdpInput.depots` lists the depots. `PdpInput.profiles` holds each travel profile's `durations` (seconds) and `distances` (meters) as `{from_id: {to_id: value}}` over depot and stop ids, pickups and dropoffs alike. `VehicleModel.profile` picks one, `"default"` unless set.

- Without profiles, or without one of the two dicts, a vehicle drives straight lines at 50 km/h.
- A pair the dicts leave out costs the profile's `missing_value` (10,000,000).
- `same_travel_as` takes the travel of another profile.
- A profile also lists requests its vehicles may not carry, or should: [Profile requests](README.md#profile-requests).

[Vehicle routing](../vehicle-routing/python.md#depots-and-travel-profiles) has an example.

## The engine object

A `PdpRoutePlan` is the compiled problem. `solve` solves it in place and returns it. Get one from `models.to_plan(problem)`, or build it:

```python
from optimaru import pickup_delivery as pdp

locations = [pdp.Location(37.5665, 126.9780),   # index 0: the depot
             pdp.Location(37.5700, 126.9820),   # index 1: the pickup
             pdp.Location(37.5740, 126.9750)]   # index 2: the dropoff
vehicles = [pdp.Vehicle("V1", capacity=10, start_location_index=0, departure_time=7 * 3600)]
nodes = [pdp.Node("R1-pickup", 1, 8 * 3600, 18 * 3600, 300, delivery_index=0, pickup=True),
         pdp.Node("R1-dropoff", 2, 8 * 3600, 18 * 3600, 300, delivery_index=0, pickup=False)]
deliveries = [pdp.Delivery("R1", pickup_node_index=0, dropoff_node_index=1, demand=3)]
plan = pdp.PdpRoutePlan("demo", locations, vehicles, nodes, deliveries)

pdp.solve(plan, time_limit_seconds=2.0, random_seed=42)   # in place; returns the plan

print(plan.score)                      # 0hard/0medium/-93soft
print(plan.routes())                   # {'V1': ['R1-pickup', 'R1-dropoff']}
print(plan.unassigned_delivery_ids())  # []
```

- A `Node` is one stop: `Node(id, location_index, min_start_time, max_end_time, service_duration, delivery_index, pickup)`. A `Delivery` names its two nodes by index.
- `durations=` and `distances=` take one square matrix over the locations per travel profile; `Vehicle.profile_index` picks one. A matrix not given comes from the coordinates.
- `Vehicle.end_location_index` is where the route ends: -1, the default, for an open route.
- `Vehicle.max_stops` is 0 here, no cap. In the JSON model it is 20.
- The decision is each vehicle's `node_indices`. A stop in no route is in `plan.unassigned_node_indices`.
- `pdp.calculate_score(plan)` scores the routes as they are, on the default constraints, and stores it in `plan.score`.
- Two vehicles, requests or stops with one id, or an index that names nothing, raise `ValueError` on every solve and score.
- With an API key set, only a model or a request can be solved ([Solving on the optimaru API](../README.md#solving-on-the-optimaru-api)).

## Choose and weigh constraints

```python
from optimaru.pickup_delivery.constraints import LatencyCost, get_constraints, score

pdp.constraint_info()      # every constraint with its default level and weight
picks = [LatencyCost(weight=0.01) if spec.name == "latency_cost" else spec for spec in get_constraints()]
pdp.solve(plan, time_limit_seconds=1.0, constraints=picks)

raw = pdp.constraint_costs(plan)      # {name: {"costs": [per vehicle, or one total], "weight": ..., "level": ..., ...}}
score(raw, picks)                     # the score of those costs with any picks, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`. An entry's `"units"` lists the vehicles it evaluates.

## Solver settings

`pdp.SolverConfig` holds every setting of the engine. Pass it as `config=`:

```python
config = pdp.SolverConfig()
config.stop.step_limit = 100_000      # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
pdp.solve(plan, config=config)
```

The default time limit is 30 seconds, and it still applies next to a step limit. `time_limit_seconds=0` returns the construction, or the complete solution you started from. [How it searches](README.md#how-it-searches) names the settings of the moves; [`_core.pyi`](../../../optimaru/pickup_delivery/_core.pyi) lists every setting.

## Starting from a solution, replanning

- `pdp.with_initial_solution(request, solution)`: [Starting from an existing solution](README.md#starting-from-an-existing-solution).
- `DisruptionCost(reference=solution)` and `pdp.disruption(request, new_solution, solution)`: [Replanning](../README.md#replanning-with-minimal-disruption).

## Parameters and their costs

A field that acts only through a cost (`max_end_time`, `group`, ...) is refused with `ValueError` when your `constraints=` leave that cost out. A pick at weight 0 is enough. A compiled plan is solved as given. [Parameters and their costs](../README.md#parameters-and-their-costs) has the table.
