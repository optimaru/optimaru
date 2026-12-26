# optimaru

optimaru plans routes, schedules, timetables and packings. It is an optimization engine with 24
ready-made Python models and 304 constraints. You pick the constraints, weigh them and say which are
hard rules and which are preferences; the search returns a good plan within the time you give it.

![Five truck routes from one depot through 50 customers in central Seoul, solved in 5 seconds](https://raw.githubusercontent.com/optimaru/optimaru/main/docs/assets/vehicle-routing-routes.png)

*50 customers in four delivery slots, five trucks, solved in 5 seconds: the
[vehicle-routing notebook](https://github.com/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)
([open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)).*

```bash
pip install optimaru
```

Wheels for CPython 3.11–3.14 on Linux, macOS and Windows include the compiled C++ solver. The only
dependency is pydantic 2.11+.

**Benchmark:** vehicle routing on CVRPLIB Set X (100 instances, 100–1000 customers) comes within a
mean gap of **1.42%** of the best-known solutions (100/100 complete runs) at **30 s per run**,
single-threaded, seed 0; the OR-Tools Routing solver gets 6.19% at the same budget
([details](https://github.com/optimaru/optimaru/blob/main/benchmarks/vehicle-routing/README.md);
measured 2026-12-17).

## Example: vehicle routing

One truck, three deliveries with time windows:

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import (
    MaxEndTimeCost, TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost,
)
from optimaru.vehicle_routing.models import DepotModel, RoutingInput, VehicleModel, VisitModel

customers = {"C0": (37.5700, 126.9820), "C1": (37.5512, 126.9882), "C2": (37.5133, 127.1001)}
problem = RoutingInput(
    depots=[DepotModel(id="depot", location=(37.5665, 126.9780))],
    vehicles=[VehicleModel(id="V1", capacity=6, start_depot="depot", departure_time=7 * 3600)],
    visits=[
        VisitModel(id=name, location=place, demand=2, min_start_time=8 * 3600, max_end_time=20 * 3600,
                   service_duration=600)
        for name, place in customers.items()
    ],
)

solution = vrp.solve(problem, time_limit_seconds=2)  # the default constraints
print(solution.score, {vehicle: [stop.visit_id for stop in stops] for vehicle, stops in solution.routes.items()})
# 0hard/0medium/-966soft {'V1': ['C0', 'C1', 'C2']}

solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),
    MaxEndTimeCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(weight=10),
])
print(solution.score)  # 0hard/0medium/-9660soft
```

Every use case works this way. The problem is a pydantic model, so it is JSON too, and the solution
comes back as a new model. `solve_request(request)` is the same solve for a request that carries its
own settings. `solve` also takes the compiled engine objects and solves them in place.

## Constraints

A `constraints=` list replaces the default set: only what it names is scored. Without
`UnassignedVisitsCost()` above, skipping every visit would be free. `constraint_info()` on a use case
lists its constraints with their default level and weight. Every constraint takes five settings:

| Setting | Default | Meaning |
| --- | --- | --- |
| `weight` | the constraint's own | multiplies the cost |
| `level` | the constraint's own | `"hard"`, `"medium"` or `"soft"` |
| `exponent` | `1.0` | a power of each unit's cost (a vehicle, an employee, ...) |
| `offset` | `0.0` | a threshold: `TravelTimeCost(offset=10, exponent=3)` costs `max(0, x - 10)**3` per vehicle |
| `clip` | `True` | `False` drops the `max`: `(x - 10)**3` is a reward below 10, also for an idle vehicle. With an offset it is refused on hard |

- A constraint may be picked several times, and the costs add up. `TravelTimeCost()` with
  `TravelTimeCost(exponent=2, offset=600)` charges every driving second, plus the square of the
  seconds beyond 10 minutes.
- To change a default, replace it in the list. `[*get_constraints(), TravelTimeCost(weight=10)]`
  charges the travel time 11 times.
- A negative offset is a fixed charge: `TravelTimeCost(offset=-60)` costs `x + 60` for a vehicle that
  drives and 0 for an idle one. It makes a routing solve about half as fast.
- To replan without moving more than needed, add `DisruptionCost(reference=<the earlier plan>,
  weight=...)`
  ([guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#replanning-with-minimal-disruption)).

The [constraint guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#constraints-names-and-knobs)
has the exact rules.

## Your own problem, in Python

`optimaru.modeling` solves a problem that none of the use cases covers. Declare the decisions and
write each constraint as a Python function:

```python
import math, random
from optimaru import modeling as om

rng = random.Random(0)
points = [(50, 50)] + [(rng.uniform(0, 100), rng.uniform(0, 100)) for _ in range(20)]  # 0: depot
demands = [rng.randint(1, 9) for _ in range(20)]
model = om.ListModel(lists=3, elements=20)  # 20 visits in three ordered routes

@model.constraint(level="hard")
def capacity(route, visits):
    return max(0, sum(demands[v] for v in visits) - 40)

@model.constraint(level="soft")
def driving(route, visits):
    stops = [0, *(v + 1 for v in visits), 0]
    return sum(math.dist(points[a], points[b]) for a, b in zip(stops, stops[1:]))

solution = om.solve(model, time_limit_seconds=5)
print(solution.lists, solution.score)
```

With a C++ compiler on the machine, `solve` compiles the functions: 14 to 27 times as many steps per
second. Constraints can also be scored over scenarios (expected value, quantile, CVaR, worst case).
The [modeling guide](https://github.com/optimaru/optimaru/blob/main/docs/modeling.md) has the details.

## Where could this go, and what does each part cost?

`recommend_placements` ranks every place of one element of a solution. `explain_placements` says what
each placed element costs and which constraints keep each unplaced one out. Both run locally, in every
use case except semiconductor scheduling. In vehicle routing and employee scheduling they also take a
request with a solution:

```python
from optimaru.vehicle_routing.models import RoutePlanRequest

request = vrp.with_initial_solution(RoutePlanRequest(model_input=problem), solution)
for row in vrp.recommend_request(request, "C1", top=2):
    print(row["list"], row["positions"], row["score_change"])
# V1 [1] [0, 0, 0]
# V1 [0] [0, 0, -205]
```

C1 is best where it is; first in the route it would cost 205 seconds more. The
[placement guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#recommend-and-explain-placements)
has the row shapes. A visit left unassigned raises no error, it costs medium points:
`vrp.unassigned_reasons(plan)` on a compiled plan names the constraints that keep it out.

## The optimaru API

The optimaru API is the Enterprise edition: this engine as a hosted service. With an API key,
`solve(model, ...)` and `solve_request(request, ...)` send the problem to it, wait for the job and
return what they return on your machine:

```bash
export OPTIMARU_API_KEY=om_live_...
```

```python
import optimaru

optimaru.use_api("om_live_...")  # the same, in code
```

- `optimaru.use_local()` turns the API off again. `OPTIMARU_API_URL` names another API.
- What the API refuses raises `optimaru.ApiError`.
- A problem built from the compiled classes cannot be sent: pass its model. The compiled `Solver`
  class always solves locally, and so does `optimaru.modeling`.
- A setting left at its default takes the default of the release the API runs, which can be older than
  yours. A request carries all its own fields.

Twelve use cases also declare constraints of the Enterprise edition, 150 in all
(`<use case>.constraints.enterprise_constraints()`). They are picked like the others and solved only on
the API; a local solve with one raises `optimaru.EnterpriseOnlyError`.

The [API guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#solving-on-the-optimaru-api)
has the details.

## From an AI assistant

`pip install "optimaru[mcp]"` adds an MCP server on stdio, `python -m optimaru.mcp` or `optimaru-mcp`.
An assistant can list the use cases, read their input schemas, solve, and score and explain a solution.
It solves on your machine, or on the optimaru API when `OPTIMARU_API_KEY` is set.
`OPTIMARU_MCP_MAX_SECONDS` caps the time limit of a solve, 60 by default.

In Claude Code, `/plugin marketplace add optimaru/optimaru`, then `/plugin install optimaru@optimaru`.
The MCP Registry lists the server as `io.github.optimaru/optimaru`. The
[guide](https://optimaru.com/engine-docs/latest/ai-assistants/) has the configuration of other clients.

<!-- mcp-name: io.github.optimaru/optimaru -->

## Use cases

| Family | `optimaru.…` |
| --- | --- |
| Routing & logistics | `vehicle_routing`, `pickup_delivery`, `order_picking`, `facility_location` |
| Scheduling | `employee_scheduling`, `flight_crew_scheduling`, `maintenance_scheduling`, `project_job_scheduling`, `semiconductor_scheduling`, `food_packaging`, `task_assigning`, `meeting_scheduling` |
| Timetabling | `school_timetabling`, `conference_scheduling`, `sports_league_scheduling`, `tournament_scheduling` |
| Allocation & packing | `bed_allocation`, `bin_packing`, `box_sizing`, `container_loading`, `knapsack`, `assembly_line_balancing`, `quadratic_assignment`, `max_cut` |

## Moves of your own

A search step for your problem alone can be written in one C++ file and loaded into the installed
package. It needs a C++17 compiler, on Linux or macOS:

```python
from optimaru import knapsack, moves

config = knapsack.SolverConfig()
config.custom_moves.libraries = [moves.build("my_moves.cpp")]
solution = knapsack.solve(problem, config=config)
```

The [guide](https://github.com/optimaru/optimaru/blob/main/docs/move-libraries.md) has two moves to start from.

## Links

- Documentation: <https://optimaru.com/engine-docs/latest/>
- Source and benchmarks: <https://github.com/optimaru/optimaru>
- Notebooks, one per use case, each opens in Colab: <https://github.com/optimaru/optimaru/tree/main/examples>
- Questions and ideas: <https://github.com/optimaru/optimaru/discussions>
- Website: <https://optimaru.com>

## License

This package is the free, open-source edition, under Apache-2.0. The engine and several use cases are
derived from [Timefold Solver](https://github.com/TimefoldAI/timefold-solver) and
[Timefold Quickstarts](https://github.com/TimefoldAI/timefold-quickstarts) (both Apache-2.0). optimaru
is not affiliated with or endorsed by Timefold BV. The compiled extensions are built with
[pybind11](https://github.com/pybind/pybind11) (BSD-3-Clause).

The wheel ships `LICENSE`, `NOTICE` (the attribution and the pybind11 license) and
`THIRD-PARTY-LICENSES`. The last one has the terms of the C++ runtime libraries that the musllinux and
Windows wheels bundle: libstdc++ and libgcc (GPL-3.0-or-later with the GCC Runtime Library Exception)
and the Microsoft Visual C++ runtime.
