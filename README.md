# optimaru

[![PyPI](https://img.shields.io/pypi/v/optimaru)](https://pypi.org/project/optimaru/)
[![Python](https://img.shields.io/pypi/pyversions/optimaru)](https://pypi.org/project/optimaru/)
[![Docs](https://img.shields.io/badge/docs-optimaru.com-2a78d6)](https://optimaru.com/engine-docs/latest/)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)

optimaru plans routes, schedules, timetables and packings. It is one Python package with 24
ready-made models: you describe the problem in Python or JSON, pick and weigh the constraints,
and a metaheuristic search written in C++ returns a good plan within the time you give it.
Released under Apache-2.0.

## Quick start

Install with Python 3.11 or later. Prebuilt wheels for Linux, macOS and Windows include the solver.

```bash
python -m pip install optimaru
```

Give one truck three deliveries with time windows. The example uses a two-second solve budget.

```python
from optimaru import vehicle_routing as vrp

locations = [vrp.Location(37.5665, 126.9780), vrp.Location(37.5700, 126.9820),  # depot first,
             vrp.Location(37.5512, 126.9882), vrp.Location(37.5133, 127.1001)]  # then customers
#                    id    name  location demand ready     due        service (s)
visits = [vrp.Visit(f"C{i}", f"C{i}", i + 1, 2, 8 * 3600, 20 * 3600, 600) for i in range(3)]
vehicles = [vrp.Vehicle("V1", 6, 0, departure_time=7 * 3600)]
plan = vrp.VehicleRoutePlan("demo", locations, vehicles, visits)

solved = vrp.solve(plan, time_limit_seconds=2)
print(solved.score, solved.routes())  # 0hard/0medium/-966soft {'V1': ['C0', 'C1', 'C2']}
```

Try the [interactive routing demo](https://app.optimaru.com/demos/vehicle-routing/) in your
browser, or [run the Python notebook](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb).

<img alt="Five optimized truck routes from one depot through 50 customers in central Seoul, drawn one truck at a time" src="docs/assets/vehicle-routing-demo.gif" width="560">

*Replay of the final routes from the [vehicle-routing notebook](examples/vehicle-routing.ipynb).
Five trucks serve 50 customers across four delivery windows with a five-second solve budget.
[Static route map](docs/assets/vehicle-routing-routes.png).*

## Routing benchmarks

Mean percentage gap to the best-known solution (lower is better). Both solvers completed every
instance with a 30-second budget per run, one thread per solver and seed 0. The optimaru runs
used version 0.19.1 and were measured on 2026-12-17. The
[benchmark session notes](benchmarks/README.md#publishing-results) record the engine version and
how the runs shared the machine.

| Dataset | Instances | optimaru | OR-Tools Routing |
| --- | ---: | ---: | ---: |
| [CVRPLIB Set X (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-x) | 100 | 1.42% | 6.19% |
| [CVRPLIB Set A (CVRP)](benchmarks/vehicle-routing/README.md#cvrplib-set-a-augerat) | 27 | 0.14% | 0.48% |
| [Solomon (VRPTW)](benchmarks/vehicle-routing/README.md#solomon-100-customers) | 56 | 0.63% | 1.78% |
| [Gehring & Homberger (VRPTW)](benchmarks/vehicle-routing/README.md#gehring--homberger-200-to-1000-customers) | 300 | 5.74% | 13.11% |

See the [routing benchmark methodology and reproduction commands](benchmarks/vehicle-routing/README.md)
and the [benchmark suites for other use cases](benchmarks/README.md).

## Enterprise benchmark

<!-- Copied from the homepage's src/data/enterpriseBenchmark.ts (optimaru/homepage); update both together. -->

The Enterprise edition ([Solving on the optimaru API](#solving-on-the-optimaru-api)) against
this open-source engine, on 16 of the 24 use cases. The instances come from the same generators as
the [benchmark suites](benchmarks/README.md), mostly larger than theirs, and every solution was
re-scored by the same evaluators. Both editions ran in the same container image on one machine,
one thread per run, seeds 1 and 2 (each seed's run counts on its own), measured on 2026-12-14.
The open-source column is release 0.18.5 and the Enterprise edition was built on it; later
releases of either may differ. Enterprise was called through the API as a customer calls it,
and its time limit includes the time the job waited in the queue, so the wait counts against it.

Runs are compared level by level (hard before soft). The mean cost change is the mean of
(open source − Enterprise) / open source on the lowest level, over the runs whose higher levels
are equal; positive means Enterprise found the cheaper solutions.

| Use case | Instances | Time limit | Enterprise better | Same | Open source better | Mean cost change |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Vehicle routing | CVRPLIB Set X, 100 to 491 visits | 30 s | 20 | 0 | 0 | 0.87% |
| Facility location | 1,200 to 4,000 consumers | 20 s | 24 | 0 | 0 | 1.29% |
| Bed allocation | 855 to 2,701 stays | 30 s | 24 | 0 | 0 | 4.02% |
| Semiconductor scheduling | 36 to 64 lots | 30 s | 18 | 0 | 0 | 5.73% |
| Max-cut | 400 to 1,600 vertices | 30 s | 24 | 0 | 0 | 0.65% |
| Quadratic assignment | 30 to 100 facilities | 30 s | 20 | 0 | 0 | 1.02% |
| Order picking | 469 to 1,162 picks | 10 s | 23 | 0 | 1 | 0.16% |
| Sports league scheduling | 18 to 24 teams | 30 s | 23 | 0 | 1 | 5.49% |
| Conference scheduling | 266 to 740 talks | 30 s | 22 | 0 | 2 | 0.67% |
| Employee scheduling | 1,344 to 2,520 shifts | 30 s | 21 | 3 | 0 | <0.01% |
| Tournament scheduling | 16 to 30 teams | 30 s | 20 | 4 | 0 | 66.15% |
| Project job scheduling | PSPLIB j90 and j120 | 30 s | 16 | 4 | 0 | 0.00% |
| Pickup and delivery | 50 to 400 requests | 30 s | 14 | 5 | 1 | 0.84% |
| Maintenance scheduling | 120 to 240 jobs | 30 s | 18 | 0 | 6 | 5.29% |
| Meeting scheduling | 240 to 480 meetings | 30 s | 9 | 0 | 3 | 0.73% |
| Food packaging | 350 to 1,000 jobs | 30 s | 5 | 0 | 3 | 0.19% |
| **Total** | 334 runs | | **301** | **16** | **17** | |

Employee and project job scheduling win at a higher level of the score, which the mean cost
change does not show. Tournament scheduling's large change comes from instances where Enterprise
brought the cost to zero. The four runs on the two largest pickup and delivery instances
(400 requests) were larger than one API request may be, so they used the Enterprise build
directly on the same machine. The other eight use cases are left out because their benchmark
instances are below the sizes where the Enterprise edition changes its search, not because of
their results; there it solves as this engine does. The
[Enterprise benchmark page](https://optimaru.com/en/benchmarks/enterprise/) has the per-instance
results, the comparison with OR-Tools CP-SAT and the instances to download.

## Use cases

| Family | Use case (guide) | Notebook | |
| --- | --- | --- | --- |
| Routing and logistics | [vehicle routing](docs/use-cases/vehicle-routing) (CVRPTW) | [`vehicle-routing.ipynb`](examples/vehicle-routing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb) |
|  | [pickup and delivery](docs/use-cases/pickup-delivery) (PDPTW) | [`pickup-delivery.ipynb`](examples/pickup-delivery.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/pickup-delivery.ipynb) |
|  | [order picking](docs/use-cases/order-picking) | [`order-picking.ipynb`](examples/order-picking.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/order-picking.ipynb) |
|  | [facility location](docs/use-cases/facility-location) | [`facility-location.ipynb`](examples/facility-location.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/facility-location.ipynb) |
| Scheduling | [employee shifts](docs/use-cases/employee-scheduling) | [`employee-scheduling.ipynb`](examples/employee-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/employee-scheduling.ipynb) |
|  | [flight crew](docs/use-cases/flight-crew-scheduling) | [`flight-crew-scheduling.ipynb`](examples/flight-crew-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/flight-crew-scheduling.ipynb) |
|  | [maintenance](docs/use-cases/maintenance-scheduling) | [`maintenance-scheduling.ipynb`](examples/maintenance-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/maintenance-scheduling.ipynb) |
|  | [project jobs](docs/use-cases/project-job-scheduling) (RCPSP) | [`project-job-scheduling.ipynb`](examples/project-job-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/project-job-scheduling.ipynb) |
|  | [semiconductor fab](docs/use-cases/semiconductor-scheduling) | [`semiconductor-scheduling.ipynb`](examples/semiconductor-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/semiconductor-scheduling.ipynb) |
|  | [food packaging](docs/use-cases/food-packaging) | [`food-packaging.ipynb`](examples/food-packaging.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/food-packaging.ipynb) |
|  | [task assigning](docs/use-cases/task-assigning) | [`task-assigning.ipynb`](examples/task-assigning.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/task-assigning.ipynb) |
|  | [meetings](docs/use-cases/meeting-scheduling) | [`meeting-scheduling.ipynb`](examples/meeting-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/meeting-scheduling.ipynb) |
| Timetabling | [school timetabling](docs/use-cases/school-timetabling) | [`school-timetabling.ipynb`](examples/school-timetabling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/school-timetabling.ipynb) |
|  | [conference](docs/use-cases/conference-scheduling) | [`conference-scheduling.ipynb`](examples/conference-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/conference-scheduling.ipynb) |
|  | [sports league](docs/use-cases/sports-league-scheduling) | [`sports-league-scheduling.ipynb`](examples/sports-league-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/sports-league-scheduling.ipynb) |
|  | [tournament](docs/use-cases/tournament-scheduling) | [`tournament-scheduling.ipynb`](examples/tournament-scheduling.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/tournament-scheduling.ipynb) |
| Allocation and packing | [bed allocation](docs/use-cases/bed-allocation) | [`bed-allocation.ipynb`](examples/bed-allocation.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bed-allocation.ipynb) |
|  | [bin packing](docs/use-cases/bin-packing) | [`bin-packing.ipynb`](examples/bin-packing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bin-packing.ipynb) |
|  | [box sizing](docs/use-cases/box-sizing) | [`box-sizing.ipynb`](examples/box-sizing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/box-sizing.ipynb) |
|  | [container loading](docs/use-cases/container-loading) (3D) | [`container-loading.ipynb`](examples/container-loading.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/container-loading.ipynb) |
|  | [knapsack](docs/use-cases/knapsack) | [`knapsack.ipynb`](examples/knapsack.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/knapsack.ipynb) |
|  | [assembly-line balancing](docs/use-cases/assembly-line-balancing) | [`assembly-line-balancing.ipynb`](examples/assembly-line-balancing.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/assembly-line-balancing.ipynb) |
|  | [quadratic assignment](docs/use-cases/quadratic-assignment) | [`quadratic-assignment.ipynb`](examples/quadratic-assignment.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/quadratic-assignment.ipynb) |
|  | [max-cut](docs/use-cases/max-cut) | [`max-cut.ipynb`](examples/max-cut.ipynb) | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/max-cut.ipynb) |

Every notebook builds a fictional problem, solves it, draws the result and changes the rules. They
are saved with their outputs, so you can read them on GitHub, or run them in Colab without installing
anything; [`examples/`](examples) says what each one answers.
A problem none of them covers can be written in Python with `optimaru.modeling`
([below](#your-own-problem-in-python); notebook [`modeling.ipynb`](examples/modeling.ipynb),
[open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/modeling.ipynb)).

## Configure constraints

Constraints are plugins. Pick the ones you need, set their weights and choose a hard, medium or
soft level for each. The example below reuses the route plan from the [quick start](#quick-start).

```python
from optimaru.vehicle_routing.constraints import TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost

solved = vrp.solve(plan, time_limit_seconds=2, constraints=[
    VehicleCapacityCost(),            # hard by default
    UnassignedVisitsCost(),           # leave it out and skipping every visit is free
    TravelTimeCost(weight=10),        # every driving second counts ten times
])
print(solved.score)                   # 0hard/0medium/-9660soft
```

Each use case is a subpackage, such as `optimaru.vehicle_routing` and `optimaru.school_timetabling`,
with two entry points: `solve(problem, ...)` for a problem built in Python, and
`solve_request(request)` for a pydantic request (JSON in, JSON out). The compiled `Solver` class
is there too: `vrp.Solver(config).solve(plan)` solves in place, and
`solve_with_constraints(plan, get_constraints([...]))` takes the picks.

An AI assistant can use optimaru too: `pip install "optimaru[mcp]"` adds an MCP server
(`python -m optimaru.mcp`) that lists the use cases, solves, scores, recommends places and explains
what each placement costs, and the docs site carries
`llms.txt` and `llms-full.txt` ([Using optimaru from an AI assistant](docs/ai-assistants.md)).
In Claude Code the server installs as a plugin (`/plugin marketplace add optimaru/optimaru`, then
`/plugin install optimaru@optimaru`; `optimaru-cloud@optimaru` connects to the hosted server of the
optimaru API instead, with an API key).

Every constraint accepts five common settings: `weight`, `level` (`"hard"`,
`"medium"`, `"soft"`), `exponent`, `offset` and `clip`. You can include a constraint
more than once. Each use case's `constraint_info()` function lists its constraints and
their defaults. See also [`docs/pypi.md`](docs/pypi.md) and the
[notebooks](examples).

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
  comes back), the `solve(problem)` of the five use cases whose pydantic layer is a whole
  request (vehicle routing, pickup and delivery, order picking, employee scheduling,
  school timetabling: call `solve_request`), a callback (`on_new_best`, employee
  scheduling's `select`) and a non-finite number.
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
travel times by the CVaR of its lateness, for one. Python costs are slower than C++ ones
(27 to 100 times fewer steps per second with the same moves, on a routing problem and a knapsack); a model solves single-start, on
this machine. [`docs/modeling.md`](docs/modeling.md) is the guide.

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

Constraints and moves both plug into a use case without touching the engine. Start with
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

Then, in a real use case:

| To add | You write | Guide |
| --- | --- | --- |
| A constraint (hard, medium or soft cost) | one `<Subject>Cost` component in `optimaru/<use case>/cpp/<ns>/constraints/`, a line in `defaultConstraints()`, a spec class in `constraints.py` | [Adding a cost](docs/extending.md#adding-a-cost) |
| A move | one `MoveOperator` with `apply()` and `undo_last()`, registered with `add_move_operator()` in the use case's `solver.cpp` | [Adding a move](docs/extending.md#adding-a-move) |
| A ruin operator or a construction heuristic | a `RuinOperator`, or a difficulty order / domain constructor | [A ruin instead of a move](docs/extending.md#a-ruin-instead-of-a-move), [Construction instead of search](docs/extending.md#construction-instead-of-search) |

Each use case also has a worked example in its own files, `docs/use-cases/<slug>/extending.md`
([bed allocation's](docs/use-cases/bed-allocation/extending.md), for one): a constraint changed
from Python, then a new one written as a component, tested, made cheaper per move and moved to the
default fast path, with the steps per second measured at each stage.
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

## Benchmarks

[`benchmarks/README.md`](benchmarks/README.md) lists every comparison. In
short: every use case but vehicle routing is compared with OR-Tools CP-SAT on
the same instances and rescored by the use case's own evaluator (container
loading: by where the items stand, since its CP-SAT model places them freely); vehicle
routing is compared with the OR-Tools Routing solver on CVRPLIB Set X and
Augerat's Set A, and with time windows on Solomon's and Gehring & Homberger's
VRPTW instances. Pickup & delivery, project-job scheduling, bin
packing, quadratic assignment and assembly-line balancing also run on public
instance sets (Li & Lim, RG30, Falkenauer, QAPLIB, SALBP).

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
- **Minimal-disruption replanning**: `DisruptionCost` (`score/disruption_cost.hpp`)
  charges, per value or list, the entities a reference plan placed there that are
  now elsewhere (plus an optional `predecessor_weight` per element whose
  predecessor changed); it works on any assignment or sequence solution and is
  in no default assembly. Every use case takes it with its earlier plan as the
  reference and reports the changes with `disruption()`.
- **Recommend and explain placements** (`insert/placement_analysis.hpp`):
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
- **One move per step** (`search/move_table.hpp`): each step draws one entry of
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
  (`search/operators.hpp`) or `RepairOperator` (`insert/repair_pool.hpp`) and register them
  with `Solver::add_move_operator` / `add_ruin_operator` / `add_repair_operator`, or pair one
  ruin with one repair as a move with `add_ruin_recreate_move`;
  `set_acceptor_factory` swaps the acceptor; `ConstructionExtension`
  (`construct/construction_extension.hpp`) adds constructions that
  `config.construction.portfolio` tries across the starts. (Simulated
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
├── modeling/                      a problem of your own in Python (not a use case):
│                                  __init__.py, _engine.pyi and cpp/ (bindings.cpp and the
│                                  header-only modeling/ it compiles into optimaru.modeling._engine)
├── mcp/                           the MCP server for AI assistants (pip install "optimaru[mcp]")
└── <use case>/                    24 subpackages, e.g. vehicle_routing/
    ├── __init__.py, models.py,    the Python API: solve, pydantic models,
    │   constraints.py, _core.pyi  constraint specs, stubs of the extension
    └── cpp/
        ├── bindings.cpp           the pybind11 module optimaru.<use case>._core
        ├── <ns>/                  the core library, headers and sources side by side:
        │                          solver, model/, score/, constraints/, search/
        ├── main.cpp               the demo
        └── CMakeLists.txt         core library, demo and C++ tests
tests/                             mirrors the package
├── engine/                        engine tests (C++)
├── test_constraint.py             the constraint-spec base
├── test_enterprise_constraints.py the Enterprise constraints: declared, sent, refused here
├── test_api.py                    solving on the optimaru API, against a local stand-in
├── modeling/                      the modeling layer, and two use cases rebuilt with it
└── <use case>/                    pytest suite; cpp/ holds the C++ tests
docs/                              the documentation site (mkdocs.yml): how a
                                   solve runs, the extending guides, one guide
                                   per use case
                                   (docs/use-cases/<slug>/), the PyPI page
CONTRIBUTING.md                    setup, adding a constraint or a move, PR rules
examples/                          one Jupyter notebook per use case; extending/,
                                   the step-by-step constraint and move example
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
├── solution/                     the solution as the engine sees it
│   ├── solution_traits.hpp       SolutionTraits, Shape (Assignment | Sequence),
│   │                             pinning
│   ├── editor.hpp                every write, bracketed by the objective's hooks
│   ├── element_index.hpp         element -> (list, position)
│   ├── snapshot.hpp              whole and list-wise restore
│   └── neighborhoods.hpp         k-nearest-neighbour lists
├── score/                        scoring
│   ├── score.hpp                 Score, ScoreChecks, ScoreMismatchError
│   ├── levels.hpp                Level (hard / medium / soft), MediumFold
│   ├── hard_medium_soft_score.hpp  a use case's three-level Score,
│   │                             to and from the engine's Score
│   ├── objective.hpp             Objective: the incremental scoring contract
│   ├── decomposed_objective.hpp  per-unit and global constraint plugins
│   └── constraint_assembly.hpp   default constraint set: weight / level /
│                                 exponent / offset / clip / drop by name,
│                                 repeated instances, info() catalog
├── insert/                       placing elements, shared by building and
│   │                             rebuilding a solution
│   ├── placement.hpp             one element at its best place by a full
│   │                             scan (best value / cheapest insertion)
│   ├── placement_analysis.hpp    recommend and explain placements, read-only:
│   │                             the best N places of an element or entity,
│   │                             the cost of each placed one
│   ├── repair.hpp                GreedyRepair: ruin a set and put it back
│   │                             (cheapest insertion over nearby candidates,
│   │                             or regret-k)
│   └── repair_pool.hpp           RepairOperator: a caller's repair, drawn
│                                 beside the greedy one in every ruin and
│                                 recreate (RepairPool)
├── construct/                    the initial solution, one file per heuristic:
│                                 first_fit (decreasing), cheapest_insertion
│                                 (both place with insert/placement.hpp);
│                                 construction, which picks by shape and is
│                                 replaced by Solver::set_construction;
│                                 construction_extension, the constructions
│                                 a use case or plugin registers and the
│                                 portfolio that tries them
├── stop/                         when a solve ends, one file per criterion:
│                                 max_runtime, no_improvement_time, max_steps,
│                                 no_improvement_steps, target_score,
│                                 stop_requested; StopCondition, which assembles
│                                 them from the settings and any StopCriterion a
│                                 use case adds; the throttle long-running moves
│                                 consult it through
├── search/                       the operators the solver's step loop
│   │                             (Solver::run) draws; it holds no loop of its own
│   ├── operators.hpp             the plugin points for custom operators
│   │                             (MoveOperator / RuinOperator)
│   ├── move_table.hpp            the step's one draw among every move: each
│   │                             strategy, use-case move and small move
│   ├── moves/                    the ordinary small moves, one file each:
│   │                             change, swap, relocate, element swap, 2-opt,
│   │                             Or-opt, 2-opt*, CROSS-exchange; list_move, the
│   │                             sequence moves' preview / apply / undo;
│   │                             kempe_chain, the Kempe chain move a use
│   │                             case registers (never drawn by default)
│   ├── move_mix/                 move_mix, the weighted draw among the small
│   │                             moves, and move_draw, where they draw from
│   ├── strategies/               the built-in strategies, large moves with a
│   │                             fixed share of steps: strategies.hpp (their
│   │                             move table entries), descent, ejection chain, iterated
│   │                             local search (with granular_local_search, its
│   │                             descent), route elimination, ruin_recreate_move
│   ├── ruin/                     the ruin operators (random, related, worst,
│   │                             SISR, route) and pool, the adaptive selection
│   │                             over them; count, how many a ruin removes
│   └── perturbation/             stagnation_kick: when the search stalls, a
│                                 large ruin and repair taken whatever it scores
├── accept/                       whether the step loop keeps a move: Acceptor
│                                 and one file per rule: hill climbing, late
│                                 acceptance, entity tabu, simulated annealing,
│                                 great deluge, step counting, record-to-record
│                                 travel; the factory (make_acceptor);
│                                 history_stages, late acceptance in stages of
│                                 growing history
├── select/                       adaptive operator selection, which operator
│                                 the step loop draws next: MoveOutcome,
│                                 roulette wheel, segmented roulette, alpha-UCB,
│                                 uniform
├── utils/                        what the folders above share
│   ├── random.hpp                random_index, and seeded draws that match on
│   │                             every standard library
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
