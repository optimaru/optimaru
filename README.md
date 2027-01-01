# optimaru

[![PyPI](https://img.shields.io/pypi/v/optimaru)](https://pypi.org/project/optimaru/)
[![Python](https://img.shields.io/pypi/pyversions/optimaru)](https://pypi.org/project/optimaru/)
[![Docs](https://img.shields.io/badge/docs-optimaru.com-2a78d6)](https://optimaru.com/engine-docs/latest/)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)

optimaru plans routes, rosters, timetables, packings and production schedules. It has 24 ready-made
models: describe your problem in Python or JSON, choose the rules that matter and how much each one
weighs, and it returns a good plan within the time you give it. The search is written in C++, and
every rule is a plugin you can change, drop or write yourself.

**[Try it in your browser](https://app.optimaru.com/demos/?lang=en)** (all 24 use cases, no sign-up) ·
[Documentation](https://optimaru.com/engine-docs/latest/) ·
[Contributing](CONTRIBUTING.md)

<img alt="Five optimized truck routes from one depot through 50 customers in central Seoul, drawn one truck at a time" src="docs/assets/vehicle-routing-demo.gif" width="560">

*Five trucks, 50 customers, four delivery windows, solved in five seconds
([notebook](examples/vehicle-routing.ipynb)).*

## Quick start

Install with Python 3.11 or later. Prebuilt wheels for Linux, macOS and Windows include the solver.

```bash
python -m pip install optimaru
```

One truck, three deliveries with time windows, two seconds to solve:

```python
from optimaru import vehicle_routing as vrp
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

solution = vrp.solve(problem, time_limit_seconds=2)
print(solution.score, {vehicle: [stop.visit_id for stop in route] for vehicle, route in solution.routes.items()})
# 0hard/0medium/-966soft {'V1': ['C0', 'C1', 'C2']}
```

Every use case works this way: build its model (a pydantic model, so it is JSON too), call
`solve(model, time_limit_seconds=...)`, read the solution that comes back.

## Change the rules

By default, capacity and time windows are hard rules, skipping a visit costs medium points, and driving
time is what the solver minimizes. Pass `constraints=` to score exactly the rules you list:

```python
from optimaru.vehicle_routing.constraints import (
    MaxEndTimeCost, TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost,
)

solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),                     # a hard rule, as by default
    MaxEndTimeCost(level="soft", weight=5),    # being late is now a preference: 5 per minute
    UnassignedVisitsCost(),                    # leave it out and skipping every visit is free
    TravelTimeCost(),                          # driving seconds...
    TravelTimeCost(weight=0.01, exponent=2),   # ...and again, squared: long routes cost more
])
print(solution.score)                          # 0hard/0medium/-10298soft
```

There are more than 300 constraints across the 24 use cases, and all take the same settings.
`constraint_info()` lists those of a use case with their defaults, and
[Constraints](docs/constraints.md) explains the settings.

## Use cases

| Family | Use cases |
| --- | --- |
| Routing and logistics | [vehicle routing](docs/use-cases/vehicle-routing) (CVRPTW), [pickup and delivery](docs/use-cases/pickup-delivery) (PDPTW), [order picking](docs/use-cases/order-picking), [facility location](docs/use-cases/facility-location) |
| Scheduling | [employee shifts](docs/use-cases/employee-scheduling), [flight crew](docs/use-cases/flight-crew-scheduling), [maintenance](docs/use-cases/maintenance-scheduling), [project jobs](docs/use-cases/project-job-scheduling) (RCPSP), [semiconductor fab](docs/use-cases/semiconductor-scheduling), [food packaging](docs/use-cases/food-packaging), [task assigning](docs/use-cases/task-assigning), [meetings](docs/use-cases/meeting-scheduling) |
| Timetabling | [school timetabling](docs/use-cases/school-timetabling), [conference](docs/use-cases/conference-scheduling), [sports league](docs/use-cases/sports-league-scheduling), [tournament](docs/use-cases/tournament-scheduling) |
| Allocation and packing | [bed allocation](docs/use-cases/bed-allocation), [bin packing](docs/use-cases/bin-packing), [box sizing](docs/use-cases/box-sizing), [container loading](docs/use-cases/container-loading) (3D), [knapsack](docs/use-cases/knapsack), [assembly-line balancing](docs/use-cases/assembly-line-balancing), [quadratic assignment](docs/use-cases/quadratic-assignment), [max-cut](docs/use-cases/max-cut) |

Each name opens its guide. [The full list](docs/use-cases/README.md) also links a live demo and a
notebook for every one.

**None of these fits?** Write your own problem in Python: declare the decisions, write each constraint
as a function, and the same engine solves it ([Modeling your own problem](docs/modeling.md)).

## Benchmarks

<!-- The same figures as in docs/pypi.md and docs/index.md: update them together. -->

Mean percentage gap to the best-known solution (lower is better), on every instance of each
set: 30 seconds per instance, one thread, one run (2026-12-27, optimaru 0.22.0, OR-Tools 9.15 with
its recommended routing setup).

| Dataset | Instances | optimaru | OR-Tools |
| --- | ---: | ---: | ---: |
| [CVRPLIB Set X (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-x) | 100 | **1.42%** | 6.22% |
| [CVRPLIB Set A (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-a-augerat) | 27 | **0.19%** | 0.49% |
| [Solomon (VRPTW)](benchmarks/vehicle-routing/README.md#solomon-100-customers) | 56 | **0.70%** | 1.80% |
| [Gehring & Homberger (VRPTW)](benchmarks/vehicle-routing/README.md#gehring--homberger-200-to-1000-customers) | 300 | **4.66%** | 13.41% |

[`benchmarks/`](benchmarks/README.md) has the method, the other use cases and the commands to run them
yourself.

## Documentation

| I want to | Read |
| --- | --- |
| see what the engine can do | [Features](docs/features.md) |
| solve, start from an old plan, or replan with few changes | [One way to solve](docs/solving.md) |
| choose and weigh the constraints | [Constraints](docs/constraints.md) |
| ask why something is where it is, or where it could go | [Recommend and explain placements](docs/explaining.md) |
| model a problem of my own in Python | [Modeling your own problem](docs/modeling.md) |
| find the optimaru name for something I know from another solver | [Coming from another solver](docs/coming-from-another-solver.md) |
| solve from an AI assistant (MCP server, Claude Code plugin) | [AI assistants](docs/ai-assistants.md) |
| understand the search | [How a solve runs](docs/how-it-solves.md) |
| find my way around the code | [Where things are](docs/architecture.md) |
| add a constraint or a move | [CONTRIBUTING.md](CONTRIBUTING.md) |

Questions and ideas go to [Discussions](https://github.com/optimaru/optimaru/discussions), bugs to
[Issues](https://github.com/optimaru/optimaru/issues).

## Solving on the optimaru API

This package solves on your machine. With an API key, the same calls run on the hosted Enterprise
edition instead: `optimaru.use_api("om_live_...")`
([how it works](docs/api.md),
[its results](https://optimaru.com/en/benchmarks/enterprise/)).

## Contributing

Contributions are welcome, AI-assisted ones too. Most add a constraint or a move to one use case, and
neither needs a change to the engine. Start with [CONTRIBUTING.md](CONTRIBUTING.md), or copy from a
complete example: [adding a cost](https://github.com/optimaru/optimaru/pull/376),
[adding a move](https://github.com/optimaru/optimaru/pull/377).

## License

[Apache License 2.0](LICENSE). The engine began as a C++ port of parts of
[Timefold Solver](https://github.com/TimefoldAI/timefold-solver), and several use cases derive from
[Timefold Quickstarts](https://github.com/TimefoldAI/timefold-quickstarts), both Apache-2.0. optimaru
is not affiliated with or endorsed by Timefold BV. When you redistribute it, include
[LICENSE](LICENSE) and [NOTICE](NOTICE), which lists the derived parts, and with the wheels
[THIRD-PARTY-LICENSES](THIRD-PARTY-LICENSES), which covers the bundled C++ runtime libraries.
