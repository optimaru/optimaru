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
([table above](#use-cases)) and the constraint contract they share. Each guide in
`docs/use-cases/<slug>/` starts with a short example, and `extending.md` beside it adds a constraint
step by step in that use case's files.

## Features

- **Two solution shapes**: assignment (each entity takes a value) and sequence (ordered lists of
  elements), declared with `SolutionTraits<Solution>`.
- **Constraint plugins**: each constraint is a component `<Subject>Cost` with a default weight and
  level, and a caller sets `weight`, `level`, `exponent`, `offset` and `clip` per solve
  ([the contract](docs/use-cases/README.md)).
- **Incremental scoring**: a step re-costs only what its move changed. `ScoreChecks::Full` compares
  every incremental score with a full recompute and throws `ScoreMismatchError` on a difference.
- **Explanations**: the cost of each constraint (`constraint_costs()`), of each placed item
  (`explain_placements()`), and the best places for an item (`recommend_placements()`).
- **Replanning with few changes**: `DisruptionCost` charges what moved away from a reference plan.
  Every use case has it, off by default, and reports the changes with `disruption()`.
- **Construction**: first fit, first fit decreasing, cheapest insertion.
- **Moves**: change, swap, relocate, 2-opt, Or-opt, 2-opt\*, CROSS-exchange, descent, ejection chain,
  iterated local search, route elimination, and adaptive ruin and recreate (random, related, worst,
  SISR and route ruins with regret-k repair). Each step draws one from a single weighted table, and
  `NeighborSettings::distance` biases moves toward near neighbours.
- **Acceptors**: hill climbing, late acceptance, entity tabu, simulated annealing, great deluge, step
  counting hill climbing, record-to-record travel.
- **Limits**: wall time, stall time, steps, stall steps, target score. The first one reached ends the
  solve; `request_stop()` ends it from another thread.
- **Parallel starts**: `solve_multistart()` runs independent starts and keeps the best.
- **Your own parts**: moves, ruins, repairs, acceptors, constructions and constraints plug in without
  a change to the engine ([Extending](docs/extending.md)), and a move also into an installed optimaru
  ([Moves of your own in C++](docs/move-libraries.md)).

## Repository layout

```
core/optimaru/            the engine: header-only C++, no dependencies, no domain code
optimaru/                 the Python package
├── _*.py, moves.py       what the use cases share, the API client, move libraries
├── modeling/             a problem of your own in Python
├── mcp/                  the MCP server for AI assistants (pip install "optimaru[mcp]")
└── <use case>/           24 subpackages, e.g. vehicle_routing/
    ├── __init__.py, models.py, constraints.py, _constraints/   the Python API
    ├── _core.pyi         stubs of the extension
    └── cpp/              bindings.cpp, main.cpp (the demo) and <ns>/: model/, score/, move/
tests/                    mirrors the package; engine/ and <use case>/cpp/ are C++
docs/                     the documentation site, one guide per use case in use-cases/<slug>/
examples/                 one notebook per use case; extending/ and moves/ for C++
benchmarks/<slug>/        the same problems against OR-Tools; competing solvers live only here
benchmarks/cpsat-common/  the comparison runner they share
CONTRIBUTING.md           setup, adding a constraint or a move, PR rules
setup.py, CMakeLists.txt  the wheel's extensions; the C++ build
```

## Engine layout

`core/optimaru/` has one folder per step of a solve.
[`docs/how-it-solves.md`](docs/how-it-solves.md) follows a solve through them, with the settings and
the way to extend each step.

| Path | What it holds |
| --- | --- |
| `solver.hpp`, `settings.hpp`, `solver_config.hpp` | `Solver` (construction, the step loop, parallel starts) and its settings |
| `construct/` | construction heuristics, and the portfolio that tries several |
| `solution/` | `SolutionTraits`, the editor every write goes through, snapshots, nearest neighbours |
| `stop/` | one file per stop criterion |
| `perturbation/` | when the search has stalled, and the kick it then gets |
| `move/` | `move_table.hpp` (the one draw per step), `small/`, `strategies/` with `ruin_recreate/`, and `custom/`, the plugin points for your own moves |
| `select/` | which ruin and repair to draw next, learned from how they did |
| `score/` | `Score` and its levels; `calculation/` (the incremental objective); `constraint/` (constraint bases, shaping, assembly, and helpers such as `UnitLoads` and `OccupancyGrid`) |
| `accept/` | one file per acceptance rule |
| `analysis/` | read-only questions about a solution: recommend and explain placements |
| `utils/`, `python/`, `testing/` | shared helpers, pybind11 helpers, C++ test helpers |

Everything is in the flat namespace `optimaru::`, apart from the `python`, `testing` and `detail`
helpers. Functions and members are snake_case, types PascalCase.

## Tests

1. Python: `uv sync && uv run pytest`. For some use cases only, run
   `export OPTIMARU_USE_CASES=knapsack` first and keep it exported, then `uv run pytest tests/knapsack`.
2. C++, the engine alone (`none`), every use case (`all`, the default) or a list such as
   `knapsack,vehicle_routing`:

   ```sh
   cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build && ctest --test-dir build
   ```

The engine tests check every feature against brute force on two small problems. Four use cases also
have a C++ quality bench ([benchmarks/README.md](benchmarks/README.md)). CI also measures
[coverage](CONTRIBUTING.md#coverage) and runs the C++ tests with
[sanitizers](CONTRIBUTING.md#sanitizers).

## Building and releasing

[`setup.py`](setup.py) builds one extension per use case; `OPTIMARU_USE_CASES` limits it to the ones
you name, and a release builds all.

1. Bump `version` in [`pyproject.toml`](pyproject.toml) in a PR and merge it.
2. If there is no `v<version>` tag yet, [`wheels.yml`](.github/workflows/wheels.yml) builds the wheels
   and the sdist and uploads them to PyPI.
3. It then creates the tag and the GitHub release, and publishes [`server.json`](server.json) to the
   MCP Registry with that version.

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
