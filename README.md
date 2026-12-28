# optimaru

[![PyPI](https://img.shields.io/pypi/v/optimaru)](https://pypi.org/project/optimaru/)
[![Python](https://img.shields.io/pypi/pyversions/optimaru)](https://pypi.org/project/optimaru/)
[![Docs](https://img.shields.io/badge/docs-optimaru.com-2a78d6)](https://optimaru.com/engine-docs/latest/)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)

optimaru is an optimization engine in which every objective and every constraint is a plugin.
It ships 24 ready-made models for routes, rosters, timetables, packings and production schedules,
with 303 constraints between them, and each one is a separate piece: pick the ones your problem
has, say how much each weighs and whether it is a hard rule or a preference, use one twice with
different settings, or write a new one, in Python or C++, without touching the solver. You describe
the problem in Python or JSON, and a metaheuristic search written in C++ returns a good plan within
the time you give it. Released under Apache-2.0.

<!-- The same figures as the tables under Benchmarks and Enterprise results below, docs/pypi.md and
     docs/index.md: update them together. -->

On the 100 routing instances of CVRPLIB Set X (100 to 1000 customers), optimaru ends **1.42%** above
the best-known distance on average, in 30 seconds on one thread. OR-Tools Routing in its recommended
setup ends 6.22% above. [All results, and how to run them yourself](#benchmarks).

**[Try it in your browser](https://app.optimaru.com/demos/?lang=en)** (all 24 use cases, on sample data, no sign-up) ·
[Docs](https://optimaru.com/engine-docs/latest/) ·
[Add a cost or a move](#contributing-add-a-constraint-or-a-move)

## Quick start

Install with Python 3.11 or later. Prebuilt wheels for Linux, macOS and Windows include the solver.

```bash
python -m pip install optimaru
```

Give one truck three deliveries with time windows. The example uses a two-second solve budget.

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

The score above is three rules at work: capacity and time windows are hard, a skipped visit costs
medium points, and driving time is the soft objective. None of them is built into the solver. Pass
`constraints=` and the solve scores exactly what you list:

```python
from optimaru.vehicle_routing.constraints import (
    LatencyCost, MaxEndTimeCost, TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost,
)

# Another objective: reach customers early instead of driving little.
vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(), MaxEndTimeCost(), UnassignedVisitsCost(),
    LatencyCost(weight=1),                     # seconds from departure to each arrival
])

# The same rules, shaped differently.
solution = vrp.solve(problem, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),                     # a hard rule, as by default
    MaxEndTimeCost(level="soft", weight=5),    # being late is now a preference: 5 per minute
    UnassignedVisitsCost(),                    # leave it out and skipping every visit is free
    TravelTimeCost(),                          # driving seconds...
    TravelTimeCost(weight=0.01, exponent=2),   # ...and again, squared: a long route costs more than its share
])
print(solution.score)                          # 0hard/0medium/-10298soft
```

- **Every constraint has the same five settings**, in all 24 use cases: `weight`, `level` (`"hard"`,
  `"medium"`, `"soft"`), `exponent`, and `offset` / `clip` for a threshold. A constraint may be listed
  several times, each time with its own settings, and the instances add up.
- **`constraint_info()` lists what a use case has** (23 in vehicle routing: route duration, stops per
  route, route radius, fixed vehicle cost, visit order, minimum load, breaks, ...), with each default
  level and weight.
- **A rule that is not there can be written**: as a Python function with
  [`optimaru.modeling`](#your-own-problem-in-python), compiled when the model is solved, or as one C++ component that plugs into a use
  case ([Contributing](#contributing-add-a-constraint-or-a-move)); neither touches the engine.
- **The solution explains itself by constraint**: for the `problem` and `solution` above,
  `vrp.explain_request(vrp.with_initial_solution(vrp.models.RoutePlanRequest(model_input=problem), solution))`
  returns what each routed visit costs and what keeps each unassigned one out, constraint by constraint
  (by the default rules; `constraints=[...]` prices it by yours). On a compiled problem
  ([Entry points](#entry-points)), `constraint_costs()` gives each constraint's cost,
  `explain_placements()` what each placed item costs, and `unassigned_reasons()` (routing) which rules
  keep a visit out.

Try the [interactive routing demo](https://app.optimaru.com/demos/vehicle-routing/?lang=en) in your
browser (change the constraints and the solver settings and see what the plan becomes; there is
[one for every use case](https://app.optimaru.com/demos/?lang=en)), or [run the Python notebook](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb).

<img alt="Five optimized truck routes from one depot through 50 customers in central Seoul, drawn one truck at a time" src="docs/assets/vehicle-routing-demo.gif" width="560">

*Replay of the final routes from the [vehicle-routing notebook](examples/vehicle-routing.ipynb).
Five trucks serve 50 customers across four delivery windows with a five-second solve budget.
[Static route map](docs/assets/vehicle-routing-routes.png).*

## Use cases

| Family | Use case (guide) | Demo | Notebook | |
| --- | --- | --- | --- | --- |
| Routing and logistics | [vehicle routing](docs/use-cases/vehicle-routing) (CVRPTW) | [try it](https://app.optimaru.com/demos/vehicle-routing/?lang=en) | [`vehicle-routing.ipynb`](examples/vehicle-routing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb) |
|  | [pickup and delivery](docs/use-cases/pickup-delivery) (PDPTW) | [try it](https://app.optimaru.com/demos/pickup-delivery/?lang=en) | [`pickup-delivery.ipynb`](examples/pickup-delivery.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/pickup-delivery.ipynb) |
|  | [order picking](docs/use-cases/order-picking) | [try it](https://app.optimaru.com/demos/order-picking/?lang=en) | [`order-picking.ipynb`](examples/order-picking.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/order-picking.ipynb) |
|  | [facility location](docs/use-cases/facility-location) | [try it](https://app.optimaru.com/demos/facility-location/?lang=en) | [`facility-location.ipynb`](examples/facility-location.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/facility-location.ipynb) |
| Scheduling | [employee shifts](docs/use-cases/employee-scheduling) | [try it](https://app.optimaru.com/demos/employee-scheduling/?lang=en) | [`employee-scheduling.ipynb`](examples/employee-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/employee-scheduling.ipynb) |
|  | [flight crew](docs/use-cases/flight-crew-scheduling) | [try it](https://app.optimaru.com/demos/flight-crew-scheduling/?lang=en) | [`flight-crew-scheduling.ipynb`](examples/flight-crew-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/flight-crew-scheduling.ipynb) |
|  | [maintenance](docs/use-cases/maintenance-scheduling) | [try it](https://app.optimaru.com/demos/maintenance-scheduling/?lang=en) | [`maintenance-scheduling.ipynb`](examples/maintenance-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/maintenance-scheduling.ipynb) |
|  | [project jobs](docs/use-cases/project-job-scheduling) (RCPSP) | [try it](https://app.optimaru.com/demos/project-job-scheduling/?lang=en) | [`project-job-scheduling.ipynb`](examples/project-job-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/project-job-scheduling.ipynb) |
|  | [semiconductor fab](docs/use-cases/semiconductor-scheduling) | [try it](https://app.optimaru.com/demos/semiconductor-scheduling/?lang=en) | [`semiconductor-scheduling.ipynb`](examples/semiconductor-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/semiconductor-scheduling.ipynb) |
|  | [food packaging](docs/use-cases/food-packaging) | [try it](https://app.optimaru.com/demos/food-packaging/?lang=en) | [`food-packaging.ipynb`](examples/food-packaging.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/food-packaging.ipynb) |
|  | [task assigning](docs/use-cases/task-assigning) | [try it](https://app.optimaru.com/demos/task-assigning/?lang=en) | [`task-assigning.ipynb`](examples/task-assigning.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/task-assigning.ipynb) |
|  | [meetings](docs/use-cases/meeting-scheduling) | [try it](https://app.optimaru.com/demos/meeting-scheduling/?lang=en) | [`meeting-scheduling.ipynb`](examples/meeting-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/meeting-scheduling.ipynb) |
| Timetabling | [school timetabling](docs/use-cases/school-timetabling) | [try it](https://app.optimaru.com/demos/school-timetabling/?lang=en) | [`school-timetabling.ipynb`](examples/school-timetabling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/school-timetabling.ipynb) |
|  | [conference](docs/use-cases/conference-scheduling) | [try it](https://app.optimaru.com/demos/conference-scheduling/?lang=en) | [`conference-scheduling.ipynb`](examples/conference-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/conference-scheduling.ipynb) |
|  | [sports league](docs/use-cases/sports-league-scheduling) | [try it](https://app.optimaru.com/demos/sports-league-scheduling/?lang=en) | [`sports-league-scheduling.ipynb`](examples/sports-league-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/sports-league-scheduling.ipynb) |
|  | [tournament](docs/use-cases/tournament-scheduling) | [try it](https://app.optimaru.com/demos/tournament-scheduling/?lang=en) | [`tournament-scheduling.ipynb`](examples/tournament-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/tournament-scheduling.ipynb) |
| Allocation and packing | [bed allocation](docs/use-cases/bed-allocation) | [try it](https://app.optimaru.com/demos/bed-allocation/?lang=en) | [`bed-allocation.ipynb`](examples/bed-allocation.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bed-allocation.ipynb) |
|  | [bin packing](docs/use-cases/bin-packing) | [try it](https://app.optimaru.com/demos/bin-packing/?lang=en) | [`bin-packing.ipynb`](examples/bin-packing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bin-packing.ipynb) |
|  | [box sizing](docs/use-cases/box-sizing) | [try it](https://app.optimaru.com/demos/box-sizing/?lang=en) | [`box-sizing.ipynb`](examples/box-sizing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/box-sizing.ipynb) |
|  | [container loading](docs/use-cases/container-loading) (3D) | [try it](https://app.optimaru.com/demos/container-loading/?lang=en) | [`container-loading.ipynb`](examples/container-loading.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/container-loading.ipynb) |
|  | [knapsack](docs/use-cases/knapsack) | [try it](https://app.optimaru.com/demos/knapsack/?lang=en) | [`knapsack.ipynb`](examples/knapsack.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/knapsack.ipynb) |
|  | [assembly-line balancing](docs/use-cases/assembly-line-balancing) | [try it](https://app.optimaru.com/demos/assembly-line-balancing/?lang=en) | [`assembly-line-balancing.ipynb`](examples/assembly-line-balancing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/assembly-line-balancing.ipynb) |
|  | [quadratic assignment](docs/use-cases/quadratic-assignment) | [try it](https://app.optimaru.com/demos/quadratic-assignment/?lang=en) | [`quadratic-assignment.ipynb`](examples/quadratic-assignment.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/quadratic-assignment.ipynb) |
|  | [max-cut](docs/use-cases/max-cut) | [try it](https://app.optimaru.com/demos/max-cut/?lang=en) | [`max-cut.ipynb`](examples/max-cut.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/max-cut.ipynb) |

Every notebook builds a fictional problem, solves it, draws the result and changes the rules. They
are saved with their outputs, so you can read them on GitHub, or run them in Colab without installing
anything; [`examples/`](examples) says what each one answers.
A problem none of them covers can be written in Python with `optimaru.modeling`
([below](#your-own-problem-in-python); notebook [`modeling.ipynb`](examples/modeling.ipynb),
[open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/modeling.ipynb)).

## Your own problem, in Python

A problem that none of the use cases covers can be written in Python with `optimaru.modeling`
and solved by the same engine: declare the decisions (an `AssignmentModel`, every entity takes
a value, or a `ListModel`, elements in ordered lists), write each constraint as a function of
one unit (a value and its entities, a list and its elements) or of the whole solution, on the
hard, medium or soft level:

```python
from optimaru import modeling as om

weights, values, capacity = [4, 3, 5, 2], [10, 7, 12, 3], 8
model = om.AssignmentModel(entities=4, values=2)  # item -> 0 (left out) or 1 (packed)

@model.constraint(level="hard")
def capacity_cost(value, items):
    return max(0, sum(weights[i] for i in items) - capacity) if value == 1 else 0

@model.constraint(level="soft")
def value_cost(value, items):  # a negative cost is a reward
    return -sum(values[i] for i in items) if value == 1 else 0

solution = om.solve(model, time_limit_seconds=1, random_seed=0)
```

The engine re-asks a unit constraint only for the units a move touched. A model can carry
scenarios (sampled data), and a constraint with a risk measure (`om.expected()`,
`om.quantile(a)`, `om.cvar(a)`, `om.worst_case()`) is scored over them: routing with random
travel times by the CVaR of its lateness, for one.

With a C++ compiler on the machine, `solve` translates the Python functions to C++ and checks each
copy against its function: 14 and 27 times as many steps per second on a routing problem and a
knapsack, more than half of the built-in use cases' with the same moves. A function that cannot be
translated runs in Python, with a warning that names the line, and can be written in C++ by
itself (`om.build_costs`). A model solves on this machine only.
[`docs/modeling.md`](docs/modeling.md) is the guide.

## Benchmarks

Mean percentage gap to the best-known solution (lower is better), on every instance of each
set. One run per instance with a 30-second budget, one thread and seed 0, on one machine,
measured on 2026-12-27 (optimaru 0.22.0, OR-Tools 9.15 with its recommended routing setup).

| Dataset | Instances | optimaru | OR-Tools |
| --- | ---: | ---: | ---: |
| [CVRPLIB Set X (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-x) | 100 | **1.42%** | 6.22% |
| [CVRPLIB Set A (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-a-augerat) | 27 | **0.19%** | 0.49% |
| [Solomon (VRPTW)](benchmarks/vehicle-routing/README.md#solomon-100-customers) | 56 | **0.70%** | 1.80% |
| [Gehring & Homberger (VRPTW)](benchmarks/vehicle-routing/README.md#gehring--homberger-200-to-1000-customers) | 300 | **4.66%** | 13.41% |

[`benchmarks/`](benchmarks/README.md) has the method, the comparisons of the other use cases and the
commands to reproduce them ([routing](benchmarks/vehicle-routing/README.md)). The hosted Enterprise
edition is measured [on its own](#enterprise-results).

## Entry points

Each use case is a subpackage, such as `optimaru.vehicle_routing` and `optimaru.school_timetabling`,
with one entry point, `solve(model, ...)`: the model is the use case's pydantic problem and the
solution comes back as a new model. `solve_request(request)` is the same solve for a request that
carries its settings (JSON in, JSON out), which is what the optimaru API takes. Underneath are the
compiled engine objects, for code that wants to stay in C++ types: `solve` takes them too and
solves them in place (`vrp.solve(plan)` on a `VehicleRoutePlan`), and the compiled `Solver` class
is there (`vrp.Solver(config).solve(plan)`, `solve_with_constraints(plan, get_constraints([...]))`).

An AI assistant can use optimaru too: `pip install "optimaru[mcp]"` adds an MCP server
(`python -m optimaru.mcp`) that lists the use cases, solves, scores, recommends places and explains
what each placement costs, and the docs site carries
`llms.txt` and `llms-full.txt` ([Using optimaru from an AI assistant](docs/ai-assistants.md)).
In Claude Code the server installs as a plugin (`/plugin marketplace add optimaru/optimaru`, then
`/plugin install optimaru@optimaru`; `optimaru-cloud@optimaru` connects to the hosted server of the
optimaru API instead, with an API key).

See also [`docs/pypi.md`](docs/pypi.md) and the [notebooks](examples).

## Documentation and help

- Documentation: <https://optimaru.com/engine-docs/latest/> (built from [`docs/`](docs)
  with MkDocs, which generates the API reference from the source code). Each minor release
  has its own documentation in the version menu. `latest/` shows the most recent
  release, `dev/` shows `main`, and paths such as `0.13/` and `0.12/` show their respective releases.
- Questions and ideas: [GitHub Discussions](https://github.com/optimaru/optimaru/discussions).
  Bugs: [issues](https://github.com/optimaru/optimaru/issues).
- This repository contains the free, open-source edition. The Enterprise edition hosts the same
  engine as the optimaru API. To switch an existing Python program to the API, configure your API
  key ([Solving on the optimaru API](#solving-on-the-optimaru-api)).

## Solving on the optimaru API

The Enterprise edition runs the engine as a hosted service. The Python package
sends the first argument and keyword arguments of `solve` or `solve_request` as JSON.
Set the API key in your environment:

```bash
export OPTIMARU_API_KEY=om_live_...
```

or in code:

```python
import optimaru

optimaru.use_api("om_live_...")
```

With an API key, `solve(model, ...)` and `solve_request(request, ...)` wait for the
remote job and return a new solved model or a response model, respectively. Without
an API key, both functions run locally.

- `OPTIMARU_API_URL`, or `optimaru.use_api(key, url=...)`, names another API than
  `https://app.optimaru.com`. It must be an https URL (http is accepted for localhost).
  `optimaru.use_api()` without a key reads `OPTIMARU_API_KEY`, and
  `optimaru.use_local()` solves on this machine again, whatever the environment says.
- What cannot be sent is refused instead of being solved here without notice: a problem
  built from the compiled classes (it is solved in place, which a result that comes back
  as JSON cannot do; pass its model, `Model.from_core(problem)`, and use the model that
  comes back; in vehicle routing, pickup and delivery, order picking, employee scheduling
  and school timetabling, whose compiled problem has no such model, pass the problem
  model to `solve` or a request to `solve_request`), a callback (`on_new_best`, employee
  scheduling's `select`), a move library (`config.custom_moves.libraries`) and a non-finite
  number.
- The setting moves `solve` and `solve_request`. The compiled `Solver` class
  (`Solver(config).solve(problem)`, `solve_with_constraints`) is the engine itself and
  always runs on this machine.
- `config` travels as the `SolverConfig` fields that differ from the defaults and
  `constraints` as the picks in their order, so a solve with the same seed and a step
  limit gives the same result there as here on the same engine version. The random draws
  are the same on every platform (they go through `core/optimaru/utils/random.hpp`);
  floating-point arithmetic on top of them can still differ in the last bit between
  processor architectures, and that can make two runs part ways. A `solve` keyword
  or a `SolverConfig` field left at its default takes the default of the engine the API
  runs; a request carries all its own fields.
- `use_api()` applies to the process that calls it. Worker processes that start fresh
  (spawn, forkserver: the default on macOS and Windows, and on Linux from Python 3.14)
  need their own call; the environment variable reaches them by itself.
- What the API refuses or fails at raises `optimaru.ApiError`: the HTTP `status`, the
  API's error `code` (`"INVALID_CREDENTIALS"`, `"PLAN_LIMIT_EXCEEDED"`,
  `"VALIDATION_ERROR"`, ...; `"JOB_FAILED"` carries the engine's own message for an input
  it refused), its `detail`, and `retry_after` when the API said how long to wait.
- A solve is a job on the API that the call waits for, from when the job is created, for
  at most twice its time limit (times its parallel starts, for a request) and ten minutes
  more; then it is cancelled and `ApiError` says so (`"JOB_TIMEOUT"`). A look at the job
  that fails for a reason that passes (the network, a 5xx, a 408, a 429) is tried again for
  a tenth of that wait, and at least a minute, but not past the wait (give or take one
  request); the read of the result is tried again the same way. Creating the job is not tried again, since that could solve it twice.
  Interrupting a solve (Ctrl-C) once its job exists cancels the job.
- The problem and the settings leave the machine, over https, to the API; the first
  solve sent there is logged at INFO on the `optimaru` logger. No redirect is followed,
  so the key goes to that API only. `calculate_score`, `constraint_costs` and the other
  helpers keep running here.
- A dict in what comes back (routes by vehicle, an assignment by location) has the same
  entries as here, possibly in another order: the API keeps a JSON object's keys
  unordered. Read it by key.
- The API has limits of its own: how long one job may run, how many parallel starts it
  may take, and what the plan of the key allows. Past one it answers with an `ApiError`
  that says which.
- The API runs a released engine. A `SolverConfig` field or a model field that a newer
  source checkout has and the API's engine does not is refused there by its name.

### Enterprise constraints

Twelve use cases also declare constraints of the Enterprise edition (150 in all, such as
vehicle routing's `incompatible_visits_cost` and `max_continuous_driving_cost`, pickup and
delivery's `max_ride_time_cost`, employee scheduling's `max_consecutive_nights_cost`):
`<use case>.constraints.enterprise_constraints()` lists them. Code names them, and their
parameters are checked, like any other constraint, and they travel to the API with the other
picks. This engine does not score them: a local solve with one raises
`optimaru.EnterpriseOnlyError`. See
[Enterprise constraints](docs/use-cases/README.md#enterprise-constraints).

### Enterprise results

<!-- The Enterprise column and the larger-instance counts are copied from the homepage's
     src/data/enterpriseResults.ts and enterpriseBenchmark.ts (optimaru/homepage); update them together. -->

The routing sets of [Benchmarks](#benchmarks) on the Enterprise edition (built on 0.22.0), measured on
2026-12-27 with the same budget, thread count and machine: mean gap to the best-known solution.

| Dataset | Instances | Enterprise | optimaru |
| --- | ---: | ---: | ---: |
| CVRPLIB Set X (CVRP) | 100 | 0.52% | 1.42% |
| CVRPLIB Set A (CVRP) | 27 | 0.00% | 0.19% |
| Solomon (VRPTW) | 56 | 0.05% | 0.70% |
| Gehring & Homberger (VRPTW) | 300 | 1.25% | 4.66% |

On larger instances of 15 use cases besides vehicle routing (314 runs, 2026-12-27, release
0.22.0), Enterprise found the better solution in 280 runs, the same in 20 and a worse one in 14.
The [benchmarks page](https://optimaru.com/en/benchmarks/enterprise/) has every use case and instance.

## How it solves

Every use case runs the same loop. Construction builds a first solution once; then each step
draws one move, scores only what it changed, and an acceptor keeps or undoes it, with a
perturbation when the search stalls, until a stop condition holds. The best solution is kept
apart, so a step that makes things worse never loses it.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/how-it-solves-dark.png">
  <img alt="The engine's loop: construction, then each step until a stop condition holds: a stall check with perturbation, one move drawn from the move table, an incremental score, the acceptor, and a new best" src="docs/assets/how-it-solves-light.png" width="560">
</picture>

The flowchart is the one on [optimaru.com](https://optimaru.com/en/solutions/engine/).
[`docs/how-it-solves.md`](docs/how-it-solves.md) follows it through the code, step by step: where
each step is, which settings change it and how to add to it.

## Contributing: add a constraint or a move

Contributions are welcome, and the two that fit best are a **constraint** (a cost) and a **move**.
Both plug into one use case under `optimaru/<use case>/`; the engine in `core/` stays as it is.
Two draft pull requests show a complete one each, file by file, to copy from:

| Example | What it adds to bin packing |
| --- | --- |
| [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) | a constraint that spreads the weight evenly over the bins |
| [Example of adding a move](https://github.com/optimaru/optimaru/pull/377) | a move that takes two items apart that must not share a bin |

**AI-assisted pull requests are welcome.** optimaru itself is built with heavy use of AI coding agents.
Point yours at [`AGENTS.md`](AGENTS.md); the same rules and tests apply to every change, whoever wrote it.
[`CONTRIBUTING.md`](CONTRIBUTING.md) says [what goes where](CONTRIBUTING.md#what-goes-where) and the
rules a cost and a move keep.

To learn it step by step, start with
[`docs/extending-step-by-step.md`](docs/extending-step-by-step.md): one small program,
[`examples/extending/tutorial.cpp`](examples/extending/tutorial.cpp), that builds with the engine
alone and takes a constraint from the easiest way to write it to the fastest, then adds a move:

| Step | You write | |
| --- | --- | --- |
| 1 | nothing: reweight, re-level, shape or drop a constraint that exists | a Python call |
| 2 | a new constraint as one plain function of one unit (`UnitConstraint::cost()`) | correct already: the engine re-costs only the units a move touched |
| 3 | a solve with `ScoreChecks::Full` | proof that the incremental score is right |
| 4 | `delta_cost()`, the cost of one member joining or leaving | 8.6 times the steps per second in the example, the same results |
| 5, 6 | a constraint across units (`GlobalConstraint`), then O(1) per change | |
| 7, 8 | the built-in moves' weights, then a `MoveOperator` of your own | |

A move also goes into an installed optimaru, with nothing built but the move: one C++ file, which
`optimaru.moves.build("my_moves.cpp")` compiles and loads and `config.custom_moves.libraries` puts into a
solve. [Moves of your own in C++](docs/move-libraries.md) is the guide.

Then, in a real use case:

| To add | You write | Guide |
| --- | --- | --- |
| A constraint (hard, medium or soft cost) | one `<Subject>Cost` component in `optimaru/<use case>/cpp/<ns>/score/constraint/`, a line in `defaultConstraints()`, a spec class in a file of its own in `_constraints/`, listed in `constraints.py` | [Adding a cost](docs/extending.md#adding-a-cost) |
| A move | one `MoveOperator` with `apply()` and `undo_last()`, or a `BatchMove` (on lists a `ListBatchMove`) with `propose()` alone for a move that only says what changes, registered with `add_move_operator()` in the use case's `solver.cpp` | [Adding a move](docs/extending.md#adding-a-move) |
| A rule of a common shape: overlapping pairs on a resource over time, runs in a row, an uneven load, several rules over one projection | the rule's own cost on an engine helper that keeps the counts: `UnitLoads`, `OccupancyGrid`, `RunRows`, `unfairnessFromAggregates`, `ContextGlobalConstraint` | [The component](docs/extending.md#2-the-component) |
| A ruin operator or a construction heuristic | a `RuinOperator` (alone, or paired with one repair as a move by `add_ruin_recreate_move()`), or a difficulty order / domain constructor | [A ruin instead of a move](docs/extending.md#a-ruin-instead-of-a-move), [A ruin and a repair as one move](docs/extending.md#a-ruin-and-a-repair-as-one-move), [Construction instead of search](docs/extending.md#construction-instead-of-search) |

Each use case also has a worked example in its own files, `docs/use-cases/<slug>/extending.md`
([bed allocation's](docs/use-cases/bed-allocation/extending.md), for one): a constraint changed
from Python, then a new one written as a component, tested, made cheaper per move and turned on by
default, with the steps per second measured at each stage.
[`CONTRIBUTING.md`](CONTRIBUTING.md) has the setup and the rules for a pull request, and
[`docs/extending.md`](docs/extending.md) the full contracts. Coming from another solver or modeling
tool? [`docs/coming-from-another-solver.md`](docs/coming-from-another-solver.md) maps its concepts
to optimaru's names.

## Use-case guides

[`docs/use-cases/README.md`](docs/use-cases/README.md) lists all 24 use cases
([table above](#use-cases)) and the constraint contract they share. Each use case's guide in
`docs/use-cases/<slug>/` has a short usage example, and `extending.md` beside it
adds a constraint step by step in that use case's files.

```sh
uv sync                                    # editable install; builds all 24 extensions (and modeling's) in place
uv run pytest                              # every Python test
export OPTIMARU_USE_CASES=knapsack         # or build only the use cases you work on
uv sync && uv run pytest tests/knapsack    # (uv rebuilds when the variable changes)
cmake -B build && cmake --build build -j && ctest --test-dir build   # engine + use-case C++ tests
```

## Features

- **Solution shapes** (`SolutionTraits<Solution>`): assignment (each entity
  takes a value) and sequence (ordered lists of elements).
- **Scoring**: `Score` (int64 hard, double soft); constraints are written as an
  incremental `Objective` (assignment and list hooks). Move evaluation stays
  incremental (O(change)).
- **Constraint plugins**: `DecomposedObjective` scores named unit and
  global components (`<Subject>Cost`). Each declares its default weight and
  level (`kDefaultWeight` / `kDefaultLevel`: hard, medium or soft); a caller
  re-states only five knobs per solve (`ConstraintAssembly`): `weight`,
  `level`, `exponent`, and `offset` / `clip`, which shift the shaping of a
  raw cost `x >= 0` as a threshold (`max(0, x - offset) ** exponent`) or as
  the literal `(x - offset) ** exponent`, per unit (each vehicle, slot, ...),
  not on the total. A constraint may be added several times
  (`add_instance()`), each instance with its own knobs, and the instances add
  up; instances that are the same component with other knobs
  (`add_repeats()`) have their raw cost computed once where the engine
  handles them the same way; a name held several times is edited per instance
  (`weight(name, instance, w)`, `drop_all(name)`), and its name alone throws.
  Rewards (raw cost <= 0) never go hard, the literal formula with an offset
  never lands on a level that counts toward the hard score (so hard 0 still
  means no violation), structural constraints keep their level, and a domain
  with a medium level declares once how it folds into the hard/soft score
  (`MediumFold`).
- **Score explanation**: `DecomposedObjective::constraint_totals()` gives the
  weighted total of each constraint, and `constraint_costs()` the raw per-unit
  costs, from which a caller re-prices an assembly without scoring again.
- **Minimal-disruption replanning**: `DisruptionCost` (`score/constraint/disruption_cost.hpp`)
  charges, per value or list, the entities a reference plan placed there that are
  now elsewhere (plus an optional `predecessor_weight` per element whose
  predecessor changed); it works on any assignment or sequence solution and is
  in no default assembly. Every use case takes it with its earlier plan as the
  reference and reports the changes with `disruption()`.
- **Recommend and explain placements** (`analysis/placement_analysis.hpp`):
  read-only questions about a solution, solved or partial. `recommend_places()`
  / `recommend_values()` score every place of one element (or an ordered pair,
  such as a pickup and its dropoff) or every value of one entity and keep the
  best N with their constraint totals; `explain_places()` / `explain_values()`
  give each placed element the score with it taken out, each placed entity the
  score at its best other value, and each unplaced one its best place. Every
  use case binds them as `recommend_placements()` and `explain_placements()`
  (`python/placement_binding.hpp`), keyed by its own ids.
- **Verification**: `ScoreChecks::Full` compares every incremental score with
  a full recompute and throws `ScoreMismatchError` on a difference.
- **Construction**: first fit, first fit decreasing, cheapest insertion for
  sequences.
- **Acceptors**: hill climbing, late acceptance, entity tabu, simulated
  annealing, great deluge, step counting hill climbing, record-to-record travel.
  Late acceptance can run in stages of growing history
  (`AcceptanceSettings::history_growth`), which fits its length to the budget;
  in the stages after the first, a use case's own move operators can be drawn
  less often (`later_stage_custom_move_share`).
- **Limits** (`Limits`): wall time, stall time, steps, stall steps, target
  score; the first one reached ends the solve.
- **Moves**: change / swap (assignment); relocate / swap / 2-opt / Or-opt /
  2-opt\* tail swap / CROSS-exchange (sequence), mixed by weight in `MoveMix`.
- **One move per step** (`move/move_table.hpp`): each step draws one entry of
  the move table, and every move is an entry: each built-in strategy (descent,
  ejection chain, iterated local search, route elimination, ruin and recreate as
  a move) on its weight, each of the use case's own moves on its part of
  `CustomMoveSettings::share`, and each small move on its `MoveMix` weight's part
  of the steps left. The shares are fixed unless a use case lets them follow each
  move's gain per unit of work (`MoveSelectionSettings::adaptation`; vehicle
  routing does).
- **Nearby selection**: `NeighborSettings::distance` biases moves toward
  k-nearest neighbours.
- **Ruin & recreate**: adaptive ALNS — random/related/worst/SISR/route ruin +
  regret-k (default k=3, nearby-restricted) recreate + polish, adaptive operator
  weights (roulette wheel by default; segmented roulette, alpha-UCB, uniform).
- **Solving**: `Solver<Solution>(settings).solve(solution, objective)`;
  `solve_multistart()` (N independent starts, best wins); `request_stop()`
  ends a running solve from another thread.
- **Custom operators**: implement `MoveOperator` / `RuinOperator`
  (`move/custom/operators.hpp`), `BatchMove` (`move/custom/batch_move.hpp`: a move that is a
  list of entities and their new values), `ListBatchMove` (`move/custom/list_batch_move.hpp`:
  lists and their new contents) or `RepairOperator`
  (`move/strategies/ruin_recreate/recreate/repair_pool.hpp`) and register them
  with `Solver::add_move_operator` / `add_ruin_operator` / `add_repair_operator`, or pair one
  ruin with one repair as a move with `add_ruin_recreate_move`;
  `set_acceptor_factory` swaps the acceptor; `ConstructionExtension`
  (`construct/construction_extension.hpp`) adds constructions that
  `config.construction.portfolio` tries across the starts. A move library
  (`move/custom/move_library.hpp`) holds moves, ruins and repairs that are built apart and loaded
  into a running program, in `CustomMoveSettings::libraries`. (Simulated
  annealing needs none for its starting temperature: with
  `start_temperature_fraction` the engine sizes it from the start's soft level.)

## Repository layout

The layout follows the usual pattern for a compiled Python package: one package,
`optimaru/`, with the C++ next to the Python it backs, and one `tests/` tree that
mirrors it. The engine is dependency-free, header-only C++ and contains **no
domain code**; every use case is a subpackage that consumes it as a library.

```
core/optimaru/                     the engine (header-only C++), below
optimaru/                          the Python package (pip install optimaru)
├── __init__.py                    loads each use case on first access
├── _constraint.py                 the constraint-spec base every use case shares, and the
│                                  Enterprise constraints' base (EnterpriseConstraint)
├── _solve.py                      the steps the use cases' solve() functions share
├── _models.py                     what the use cases' pydantic models share
├── _api.py                        solving on the optimaru API: the key, the request, the job
├── moves.py                       move libraries: moves of the caller's own in C++, built and
│                                  loaded into an installed optimaru
├── _native.py, _headers.py        compiling and loading a C++ file; the headers it is compiled
│                                  against and their id
├── modeling/                      a problem of your own in Python (not a use case):
│                                  __init__.py, _engine.pyi and cpp/ (bindings.cpp and the
│                                  header-only modeling/ it compiles into optimaru.modeling._engine);
│                                  _compiler/ (Python cost functions to C++), _compiled.py (when a
│                                  model is solved), _cost_library.py (costs of the caller's in C++)
├── mcp/                           the MCP server for AI assistants (pip install "optimaru[mcp]")
└── <use case>/                    24 subpackages, e.g. vehicle_routing/
    ├── __init__.py, models.py,    the Python API: solve, pydantic models,
    │   constraints.py, _core.pyi  constraint specs, stubs of the extension
    ├── _constraints/              the spec classes, one per file
    └── cpp/
        ├── bindings.cpp           the pybind11 module optimaru.<use case>._core
        ├── <ns>/                  the core library, headers and sources side by side:
        │                          solver, model/, score/ (calculation/,
        │                          constraint/), move/ (custom/, strategies/)
        ├── main.cpp               the demo
        └── CMakeLists.txt         core library, demo and C++ tests
tests/                             mirrors the package
├── engine/                        engine tests (C++)
├── test_constraint.py             the constraint-spec base
├── test_enterprise_constraints.py the Enterprise constraints: declared, sent, refused here
├── test_api.py                    solving on the optimaru API, against a local stand-in
├── test_moves.py                  move libraries, for every solution type; moves/ holds their C++
├── modeling/                      the modeling layer, two use cases rebuilt with it, and the cost
│                                  functions its compiler is tested on (cost_functions/)
└── <use case>/                    pytest suite; cpp/ holds the C++ tests
docs/                              the documentation site (mkdocs.yml): how a
                                   solve runs, the extending guides, one guide
                                   per use case
                                   (docs/use-cases/<slug>/), the PyPI page
CONTRIBUTING.md                    setup, adding a constraint or a move, PR rules
examples/                          one Jupyter notebook per use case; extending/,
                                   the step-by-step constraint and move example;
                                   moves/, two move libraries
benchmarks/<slug>/                 the same problems against OR-Tools (CP-SAT,
                                   or the Routing solver for VRP); competing
                                   solvers live only here. cpp/ holds the use
                                   case's C++ quality bench, where it has one
benchmarks/cpsat-common/           comparison runner; checks external-solver
                                   runs against this checkout
setup.py, CMakeLists.txt           the wheel's extensions; the C++ build
```

## Engine layout

The engine is header-only C++ in `core/optimaru/`. The name is the engine's alone: the `_core`
extension module each use case compiles (`optimaru.<use case>._core`) and a use case's own "core
library" are built from `optimaru/<use case>/cpp/` against these headers.

```
core/optimaru/
├── solver.hpp                    Solver: construction, then the step loop
│                                 (Solver::run); multi-start
├── settings.hpp                  Settings and its groups: Limits (stop),
│                                 PerturbationSettings, StrategySettings,
│                                 CustomMoveSettings, MoveMix, AcceptanceSettings,
│                                 RuinRecreateSettings, RunSettings, ...
├── solver_config.hpp             what every use case's Solver::Config shares:
│                                 its bases, their Settings, parallel starts
├── construct/                    1. construction, one file per heuristic:
│                                 first_fit (decreasing), cheapest_insertion
│                                 (both place with placement.hpp, one element
│                                 at its best place by a full scan, which
│                                 recreate builds on too); construction, which
│                                 picks by shape and is replaced by
│                                 Solver::set_construction;
│                                 construction_extension, the constructions
│                                 a use case or plugin registers and the
│                                 portfolio that tries them
├── solution/                     2. the current and best solution as the
│   │                             engine sees it
│   ├── solution_traits.hpp       SolutionTraits, Shape (Assignment | Sequence),
│   │                             pinning
│   ├── editor.hpp                every write, bracketed by the objective's hooks
│   ├── element_index.hpp         element -> (list, position)
│   ├── snapshot.hpp              whole and list-wise restore
│   └── neighborhoods.hpp         k-nearest-neighbour lists
├── stop/                         3. when a solve ends, one file per criterion:
│                                 max_runtime, no_improvement_time, max_steps,
│                                 no_improvement_steps, target_score,
│                                 stop_requested; StopCondition, which assembles
│                                 them from the settings and any StopCriterion a
│                                 use case adds; the throttle long-running moves
│                                 consult it through
├── perturbation/                 4., 5. stall_watch: when the search has
│                                 stalled; stagnation_kick: what it does then,
│                                 a large ruin and repair taken whatever it
│                                 scores
├── move/                         6. the step's move, drawn from one table
│   ├── move_table.hpp            the step's one draw among every move: each
│   │                             strategy, use-case move and small move
│   ├── strategies/               the built-in strategies, large moves with a
│   │   │                         fixed share of steps: strategies.hpp (their
│   │   │                         move table entries), descent, ejection chain,
│   │   │                         iterated local search (with
│   │   │                         granular_local_search, its descent), route
│   │   │                         elimination
│   │   └── ruin_recreate/        ruin_recreate_move, paired_ruin_recreate_move
│   │       │                     and the step they share (ruin_recreate_step)
│   │       ├── ruin/             the ruin operators (random, related, worst,
│   │       │                     SISR, route) and pool, the adaptive selection
│   │       │                     over them; count, how many a ruin removes
│   │       └── recreate/         repair.hpp, GreedyRepair: put a ruined set
│   │                             back (cheapest insertion over nearby
│   │                             candidates, or regret-k); repair_pool.hpp,
│   │                             RepairOperator: a caller's repair, drawn
│   │                             beside the greedy one (RepairPool)
│   ├── custom/                   the use case's own moves: operators.hpp, the
│   │                             plugin points (MoveOperator / RuinOperator),
│   │                             batch_move.hpp, a move that is a list of
│   │                             entities and their new values, and
│   │                             list_batch_move.hpp, one that is lists and
│   │                             their new contents,
│   │                             move_extension.hpp, moves a build adds,
│   │                             move_library.hpp, moves built apart and
│   │                             loaded, and contract_check.hpp, what a
│   │                             caller's move promises, checked in every step
│   │                             under ScoreChecks::Full and in the first
│   │                             ones of a library's
│   └── small/                    the ordinary small moves, one file each:
│                                 change, swap, relocate, element swap, 2-opt,
│                                 Or-opt, 2-opt*, CROSS-exchange; list_move, the
│                                 sequence moves' preview / apply / undo;
│                                 kempe_chain, the Kempe chain move a use case
│                                 registers with its relation; move_mix,
│                                 the weighted draw among them, and move_draw,
│                                 where they draw from
├── select/                       5., 6. which ruin and repair to draw next,
│                                 learned from how they did: MoveOutcome,
│                                 roulette wheel, segmented roulette, alpha-UCB,
│                                 uniform
├── score/                        7. the incremental score
│   ├── score.hpp                 Score, ScoreChecks, ScoreMismatchError
│   ├── levels.hpp                Level (hard / medium / soft), MediumFold
│   ├── hard_medium_soft_score.hpp  a use case's three-level Score,
│   │                             to and from the engine's Score
│   ├── calculation/              what computes it, move by move
│   │   ├── objective.hpp         Objective: the incremental scoring contract
│   │   └── decomposed_objective.hpp  DecomposedObjective: scores an assembly
│   │                             of constraint plugins, unit by unit
│   └── constraint/               the constraints it sums, each at the level
│       │                         its settings give it
│       ├── unit_constraint.hpp   UnitConstraint: a cost summed over units
│       ├── global_constraint.hpp GlobalConstraint: a cost over the whole
│       │                         solution
│       ├── member_change_global_constraint.hpp  a global kept from joins and
│       │                         leaves
│       ├── constraint_metadata.hpp  name, weight, level and shaping of a plugin
│       ├── cost_shaping.hpp      shape_cost, weighted_cost: exponent, offset,
│       │                         clip
│       ├── shared_constraint_context.hpp  state several constraints share
│       ├── context_global.hpp    base of globals that read one shared context
│       ├── preview_pieces.hpp    ListPiece, PreviewedUnit: a move's candidate
│       │                         lists
│       ├── unit_loads.hpp        UnitLoads, LoadConstraint: a cost of a unit's
│       │                         load (a capacity), an O(1) delta
│       ├── occupancy_grid.hpp    members per (resource, time cell): the pairs
│       │                         a join or leave makes or breaks
│       ├── run_rows.hpp          runs of occupied positions, repriced one run
│       │                         at a time
│       ├── fairness.hpp          unfairness of a load from its running sums
│       ├── group_placement.hpp   GroupPlacement: elements kept together
│       ├── disruption_cost.hpp   DisruptionCost: changes from a reference plan
│       └── constraint_assembly.hpp  default constraint set: weight / level /
│                                 exponent / offset / clip / drop by name,
│                                 repeated instances, info() catalog
├── accept/                       8. whether the step loop keeps a move:
│                                 Acceptor and one file per rule: hill
│                                 climbing, late acceptance, entity tabu,
│                                 simulated annealing, great deluge, step
│                                 counting, record-to-record travel; the
│                                 factory (make_acceptor); history_stages, late
│                                 acceptance in stages of growing history
├── analysis/                     outside the loop: placement_analysis.hpp,
│                                 recommend and explain placements, read-only
│                                 (the best N places of an element or entity,
│                                 the cost of each placed one)
├── utils/                        what the folders above share
│   ├── random.hpp                random_index, and seeded draws that match on
│   │                             every standard library
│   ├── unique_ids.hpp            require_unique_ids: an input check for results read by id
│   ├── value_range.hpp           require_value_in_range: an input check for -1 or a position
│   │                             below the value count
│   └── worker_threads.hpp        thread start-up / shutdown for parallel pools
├── python/                       pybind11 helpers: constraint specs ->
│                                 ConstraintAssembly, constraint_info(),
│                                 constraint_costs(), recommend_placements()
│                                 and explain_placements(), names, the level
│                                 guard, the Score class
└── testing/                      for the C++ tests: check(), and the
                                  preview-vs-applied-score harness for a use
                                  case's objective tests
```

`optimaru::` is one flat namespace apart from the `optimaru::testing` and
`optimaru::python` helpers (and small `detail` helper namespaces);
the directories organize the headers, the namespaces don't. Functions and
members are snake_case, types PascalCase.

## Tests

`tests/engine/engine_test.cpp` verifies every feature against brute force on two toy
domains (task assignment, TSP): six of the seven acceptors (all but
record-to-record travel), all five limits, FFD ordering, multi-start
(and its exception safety), `ScoreChecks::Full` catching a deliberately
corrupted objective, list moves under `ScoreChecks::Full`, adaptive operator-weight
convergence, LNS escaping a local optimum that traps hill climbing, and the
nearby+LNS quality win on 100-city random TSP. `tests/engine/constraint_level_test.cpp`
covers the constraint contract: levels, both medium folds, constraint
validation (rewards, structural levels, the restriction on literal offsets
in the hard score, and checks for weight, exponent, offset and clip), the
catalog, exponent and offset / clip shaping, repeated instances,
incremental-vs-recompute and preview parity with a medium level and with
repeated and shifted components, and the score range (a saturating hard total,
out-of-range contributions).

```sh
cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build && ctest --test-dir build
```

`OPTIMARU_USE_CASES` takes `all` (the default), `none` or a list such as
`knapsack,vehicle_routing` (commas, spaces or `;` between the names); each use case adds its core library, demo
and the C++ tests in `tests/<use case>/cpp/`, built under `build/<use case>/`. Four use cases
(bed allocation, conference scheduling, meeting scheduling, school timetabling) also build a
quality bench, `<ns>_quality_bench`, from `benchmarks/<slug>/cpp/`; it solves instance files
that Python writes ([benchmarks/README.md](benchmarks/README.md)).

CI also measures line and function coverage of the C++ (the tests above) and of the Python (the
pytest suite) and shows both in the run's summary; [CONTRIBUTING.md](CONTRIBUTING.md#coverage)
says what is counted and how to measure it locally.
It builds and runs the same C++ tests with the address, undefined-behaviour and thread sanitizers
too (`-DOPTIMARU_SANITIZE=address,undefined` or `=thread`;
[CONTRIBUTING.md](CONTRIBUTING.md#sanitizers)).

## Building and releasing

The distribution is built from this repository by [`setup.py`](setup.py): one
extension per use case, from its `cpp/bindings.cpp` and every `.cpp` under `cpp/<ns>/`
(`cpp/main.cpp`, the demo, is left out).
`OPTIMARU_USE_CASES=knapsack,vehicle_routing` builds only those extensions (CI
tests one use case per job that way); a release builds all of them.

**Releasing:** bump `version` in [`pyproject.toml`](pyproject.toml) in a PR and
merge it. On the push to `main`, if there is no `v<version>` tag yet,
[`wheels.yml`](.github/workflows/wheels.yml) builds the wheels and sdist, uploads
them to PyPI, then creates the `v<version>` tag and GitHub release, and last publishes
[`server.json`](server.json) to the MCP Registry with that version written in. An unchanged
version neither builds nor publishes on `main`; PRs always build.

## License

[Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for attribution.

The engine began as a C++ port of parts of
[Timefold Solver](https://github.com/TimefoldAI/timefold-solver) and has since
been restructured with its own layout, names and API; portions still derive
from it. Several use cases derive from examples in
[Timefold Quickstarts](https://github.com/TimefoldAI/timefold-quickstarts).
Both are Apache-2.0; [NOTICE](NOTICE) lists exactly which parts derive from
which. When you redistribute optimaru or a derivative of it, include both
[LICENSE](LICENSE) and [NOTICE](NOTICE). optimaru is not affiliated with or
endorsed by Timefold BV.

The musllinux and Windows wheels on PyPI also bundle the C++ runtime libraries
their extensions load (libstdc++ and libgcc, GPL-3.0-or-later with the GCC
Runtime Library Exception; the Microsoft Visual C++ runtime).
[THIRD-PARTY-LICENSES](THIRD-PARTY-LICENSES) carries their terms and ships in
every wheel; pass it on with those wheels.
