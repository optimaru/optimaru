# optimaru

optimaru plans routes, schedules, timetables and packings. It is an optimization engine with 24
ready-made Python models. You describe the problem in Python or JSON and weigh the constraints; the
search returns a good plan within the time you give it.

<img alt="Five truck routes from one depot through 50 customers in central Seoul, solved in 5 seconds" src="assets/vehicle-routing-routes.png" width="560">

*50 customers in four delivery slots, five trucks, solved in 5 seconds: the
[vehicle-routing notebook](../examples/vehicle-routing.ipynb)
([open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)).*

## Quick start

```bash
pip install optimaru
```

Wheels for Python 3.11+ on Linux, macOS and Windows include the compiled C++ solver.

One truck, three deliveries with time windows, two seconds to solve:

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

solution = vrp.solve(problem, time_limit_seconds=2)     # default constraints
print(solution.score, {vehicle: [stop.visit_id for stop in route] for vehicle, route in solution.routes.items()})
# 0hard/0medium/-966soft {'V1': ['C0', 'C1', 'C2']}

# Pick and reweight constraints. Only the listed ones are scored.
solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),
    MaxEndTimeCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(weight=10),
])
print(solution.score)                   # 0hard/0medium/-9660soft
```

Every use case works this way: build its pydantic model, call `solve(model, time_limit_seconds=...)`,
read the solution that comes back. Every constraint takes the same settings: `weight`, `level`
(`"hard"`, `"medium"`, `"soft"`), `exponent`, `offset` and `clip`. `constraint_info()` lists a use
case's constraints and their defaults.

## Use cases

| Family | Use cases |
| --- | --- |
| Routing and logistics | [vehicle routing](use-cases/vehicle-routing/README.md) (CVRPTW), [pickup and delivery](use-cases/pickup-delivery/README.md) (PDPTW), [order picking](use-cases/order-picking/README.md), [facility location](use-cases/facility-location/README.md) |
| Scheduling | [employee shifts](use-cases/employee-scheduling/README.md), [flight crew](use-cases/flight-crew-scheduling/README.md), [maintenance](use-cases/maintenance-scheduling/README.md), [project jobs](use-cases/project-job-scheduling/README.md) (RCPSP), [semiconductor fab](use-cases/semiconductor-scheduling/README.md), [food packaging](use-cases/food-packaging/README.md), [task assigning](use-cases/task-assigning/README.md), [meetings](use-cases/meeting-scheduling/README.md) |
| Timetabling | [school timetabling](use-cases/school-timetabling/README.md), [conference](use-cases/conference-scheduling/README.md), [sports league](use-cases/sports-league-scheduling/README.md), [tournament](use-cases/tournament-scheduling/README.md) |
| Allocation and packing | [bed allocation](use-cases/bed-allocation/README.md), [bin packing](use-cases/bin-packing/README.md), [box sizing](use-cases/box-sizing/README.md), [container loading](use-cases/container-loading/README.md) (3D), [knapsack](use-cases/knapsack/README.md), [assembly-line balancing](use-cases/assembly-line-balancing/README.md), [quadratic assignment](use-cases/quadratic-assignment/README.md), [max-cut](use-cases/max-cut/README.md) |

[The full list](use-cases/README.md) links a live demo and a notebook for each.

**Benchmark:** vehicle routing on CVRPLIB Set X (100 instances, 100–1000 customers) comes within a
mean gap of **1.42%** of the best-known solutions (100/100 complete runs) at **30 s per run**,
single-threaded, seed 0; the OR-Tools Routing solver gets 6.22% at the same budget
([details](../benchmarks/vehicle-routing/README.md), measured 2026-12-27;
[every other use case](../benchmarks/README.md)).

## Where to go next

| I want to | Page |
| --- | --- |
| see what the engine can do | [Features](features.md) |
| solve, start from an old plan, or replan with few changes | [One way to solve](solving.md) |
| choose and weigh the constraints | [Constraints](constraints.md) |
| ask why something is where it is, or where it could go | [Recommend and explain placements](explaining.md) |
| solve on the hosted Enterprise edition | [Solving on the optimaru API](api.md) |
| look up a function or a field | [API reference](reference/vehicle-routing.md), one page per use case |
| solve a problem that no use case covers | [Modeling your own problem in Python](modeling.md) |
| map another solver's concepts | [Coming from another solver](coming-from-another-solver.md) |
| solve from an AI assistant | [Using optimaru from an AI assistant](ai-assistants.md) |
| understand the search | [How a solve runs, in the code](how-it-solves.md) |
| add a move to the installed package | [Moves of your own in C++](move-libraries.md) |
| add a constraint or a move to a use case | [Extending a use case](extending.md), then [CONTRIBUTING.md](https://github.com/optimaru/optimaru/blob/main/CONTRIBUTING.md) |
| find my way around the code | [Where things are](architecture.md) |
| see what changed | [Changelog](changelog.md) |

The source is on [GitHub](https://github.com/optimaru/optimaru). Ask in the
[discussions](https://github.com/optimaru/optimaru/discussions), report bugs in the
[issues](https://github.com/optimaru/optimaru/issues).
