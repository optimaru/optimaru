# optimaru

optimaru plans routes, schedules, timetables and packings. It is a metaheuristic optimization
engine with 24 ready-made Python models: you describe the problem in Python or JSON, pick and weigh
the constraints, and the search returns a good plan within the time you give it. The Python wheel
includes the precompiled solver, which is written in header-only C++.

<img alt="Five truck routes from one depot through 50 customers in central Seoul, solved in 5 seconds" src="assets/vehicle-routing-routes.png" width="560">

*50 customers in four delivery slots, five trucks, solved in 5 seconds: the route map of the
[vehicle-routing notebook](../examples/vehicle-routing.ipynb)
([open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)).*

**Benchmark:** vehicle routing on CVRPLIB Set X (100 instances, 100–1000 customers) comes within a
mean gap of **1.42%** of the best-known solutions (100/100 complete runs) at **30 s per run**,
single-threaded, seed 0; the OR-Tools Routing solver gets 6.19% at the same budget
([vehicle-routing benchmark](../benchmarks/vehicle-routing/README.md);
measured 2026-12-17, every other use case in [`benchmarks/`](../benchmarks/README.md)).

| Family | Use cases |
| --- | --- |
| Routing and logistics | [vehicle routing](use-cases/vehicle-routing/README.md) (CVRPTW), [pickup and delivery](use-cases/pickup-delivery/README.md) (PDPTW), [order picking](use-cases/order-picking/README.md), [facility location](use-cases/facility-location/README.md) |
| Scheduling | [employee shifts](use-cases/employee-scheduling/README.md), [flight crew](use-cases/flight-crew-scheduling/README.md), [maintenance](use-cases/maintenance-scheduling/README.md), [project jobs](use-cases/project-job-scheduling/README.md) (RCPSP), [semiconductor fab](use-cases/semiconductor-scheduling/README.md), [food packaging](use-cases/food-packaging/README.md), [task assigning](use-cases/task-assigning/README.md), [meetings](use-cases/meeting-scheduling/README.md) |
| Timetabling | [school timetabling](use-cases/school-timetabling/README.md), [conference](use-cases/conference-scheduling/README.md), [sports league](use-cases/sports-league-scheduling/README.md), [tournament](use-cases/tournament-scheduling/README.md) |
| Allocation and packing | [bed allocation](use-cases/bed-allocation/README.md), [bin packing](use-cases/bin-packing/README.md), [box sizing](use-cases/box-sizing/README.md), [container loading](use-cases/container-loading/README.md) (3D), [knapsack](use-cases/knapsack/README.md), [assembly-line balancing](use-cases/assembly-line-balancing/README.md), [quadratic assignment](use-cases/quadratic-assignment/README.md), [max-cut](use-cases/max-cut/README.md) |

Every use case has a [notebook](../examples) that opens
in Colab.

## Quick start

```bash
pip install optimaru
```

Each use case has a subpackage, such as `optimaru.vehicle_routing` and
`optimaru.school_timetabling`. Prebuilt wheels are available for Linux, macOS and
Windows (Python 3.11+). No C++ toolchain is needed.

Give one truck three deliveries with time windows. The example uses a two-second solve budget.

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

# Pick and reweight constraints; the solver does not change.
solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),
    MaxEndTimeCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(weight=10),
])
print(solution.score)                   # 0hard/0medium/-9660soft
```

Every use case works this way: build its model (a pydantic model, so it is JSON too), call
`solve(model, time_limit_seconds=...)`, read the solution that comes back.

Every constraint accepts five common settings: `weight`, `level` (`"hard"`,
`"medium"`, `"soft"`), `exponent`, `offset` and `clip`. You can include a constraint
more than once. Each use case's `constraint_info()` function lists its constraints and
their defaults. See the [use-case guides](use-cases/README.md) and the
[notebooks](https://github.com/optimaru/optimaru/tree/main/examples).

## Where to go next

- **[Use cases](use-cases/README.md)**: the 24 models, the constraint contract
  they share (names, levels, the `weight` / `level` / `exponent` / `offset` /
  `clip` settings), and one guide per use case.
- **[API reference](reference/vehicle-routing.md)**: generated from the package
  sources and the stubs of the compiled extensions, one page per use case.
- **[How a solve runs, in the code](how-it-solves.md)**: a walkthrough of the search loop, with the
  source file and settings for each step, plus instructions for extending the loop.
- **[Moves of your own in C++](move-libraries.md)**: one C++ file with a move for your problem,
  compiled and loaded into the installed package.
- **[Extending a use case](extending.md)**: adding a constraint (a hard, medium
  or soft cost) or a move, step by step. Every use case has a worked example
  of its own, "Adding a constraint" under its name. Contributors start with
  [CONTRIBUTING.md](https://github.com/optimaru/optimaru/blob/main/CONTRIBUTING.md).
- **[Using optimaru from an AI assistant](ai-assistants.md)**: the MCP server
  (`pip install "optimaru[mcp]"`, `python -m optimaru.mcp`) and the site's `llms.txt` /
  `llms-full.txt`.
- **[Coming from another solver](coming-from-another-solver.md)**: for people who model with a
  local-search constraint solver or a MIP/CP modeling tool: their concepts mapped to optimaru's
  names, and how to port a model and a constraint.
- **[Changelog](changelog.md)**.

The source, the benchmarks against OR-Tools and the notebooks are on
[GitHub](https://github.com/optimaru/optimaru). Questions and ideas go to
[GitHub Discussions](https://github.com/optimaru/optimaru/discussions), bugs to the
[issues](https://github.com/optimaru/optimaru/issues).
