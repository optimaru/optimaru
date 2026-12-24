# optimaru

optimaru is an optimization engine in which every objective and every constraint is a plugin:
24 Python models for routing, scheduling, timetabling and allocation, 303 constraints between
them, and each one can be picked, weighted, moved between hard rule and preference, used twice
or replaced by one of your own, without touching the solver. The Python wheel includes the
compiled C++ solver.

![Five truck routes from one depot through 50 customers in central Seoul, solved in 5 seconds](https://raw.githubusercontent.com/optimaru/optimaru/main/docs/assets/vehicle-routing-routes.png)

*50 customers in four delivery slots, five trucks, solved in 5 seconds: the route map of the
[vehicle-routing notebook](https://github.com/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)
([open in Colab](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb)).*

**Benchmark:** vehicle routing on CVRPLIB Set X (100 instances, 100–1000 customers) comes within a
mean gap of **1.42%** of the best-known solutions (100/100 complete runs) at **30 s per run**,
single-threaded, seed 0; the OR-Tools Routing solver gets 6.19% at the same budget
([details](https://github.com/optimaru/optimaru/blob/main/benchmarks/vehicle-routing/README.md);
measured 2026-12-17).

Business rules and preferences are constraint plugins. You can choose which constraints to use,
set their weights and levels, and include the same constraint more than once with different settings.

```bash
pip install optimaru
```

Requires Python 3.11+ (wheels for CPython 3.11–3.14) and pydantic 2.11+, which comes with the package. Wheels are published for Linux, macOS and Windows.

Every use case has one entry point, `solve(model, ...)`: the model is the use case's pydantic problem (so it is JSON too) and the solution comes back as a new model.

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.models import DepotModel, RoutingInput, VehicleModel, VisitModel

problem = RoutingInput(
    depots=[DepotModel(id="depot", location=(37.5665, 126.9780))],
    vehicles=[VehicleModel(id="V1", capacity=6, start_depot="depot", departure_time=7 * 3600)],
    visits=[VisitModel(id="C0", location=(37.5700, 126.9820), demand=2, max_end_time=20 * 3600, service_duration=600)],
)
solution = vrp.solve(problem, time_limit_seconds=2)   # a models.RouteSolution
```

`solve_request(request)` is the same solve for a request that carries its settings under the names of `solve`'s keywords (JSON in, JSON out). `solve` also takes the compiled engine objects and solves them in place, which the example below does: it keeps one plan and one solver and scores it several ways.

## Example: vehicle routing

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import (
    TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost, get_constraints,
)

locations = [vrp.Location(37.5665, 126.9780)]          # 0: depot
visits = []
for i, (lat, lon) in enumerate([(37.5700, 126.9820), (37.5512, 126.9882), (37.5133, 127.1001)]):
    locations.append(vrp.Location(lat, lon))
    #            id       name           location demand  ready      due        service (s)
    visits.append(vrp.Visit(f"C{i}", f"Customer {i}", i + 1, 2, 8 * 3600, 20 * 3600, 600))

vehicles = [vrp.Vehicle("V1", 6, 0, departure_time=7 * 3600)]
plan = vrp.VehicleRoutePlan("demo", locations, vehicles, visits)

config = vrp.SolverConfig()
config.stop.time_limit_seconds = 2
solver = vrp.Solver(config)

solver.solve(plan)                                      # default constraints
print(plan.score, plan.routes())

# Pick constraints and reweight them — the solver itself does not change.
# Only the listed constraints are scored: leave out UnassignedVisitsCost() and
# skipping every visit becomes free.
solver.solve_with_constraints(plan, get_constraints([
    VehicleCapacityCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(weight=10),
]))
print(plan.score, plan.routes())

# Pick one constraint twice: every driving second, plus the square of the
# seconds a route drives beyond 10 minutes.
solver.solve_with_constraints(plan, get_constraints([
    VehicleCapacityCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(),
    TravelTimeCost(exponent=2, offset=600),
]))
print(plan.score, plan.routes())
```

Output:

```
0hard/0medium/-966soft {'V1': ['C0', 'C1', 'C2']}
0hard/0medium/-9660soft {'V1': ['C0', 'C1', 'C2']}
0hard/0medium/-134922soft {'V1': ['C0', 'C1', 'C2']}
```

The last score is the 966 driving seconds plus `(966 - 600)**2 = 133956`.

Every constraint accepts five common settings:

- `weight`: `None` is its default weight.
- `level`: `None` is its default level, otherwise a `Level` or its name, such as
  `Level.MEDIUM` or `"medium"`.
- `exponent`: `1.0` by default; it shapes the cost of each unit (a vehicle, an
  employee, ...) as a sign-preserving power.
- `offset` and `clip` (keyword-only): an offset shifts that shaping. With
  `clip=True`, the default, it is a threshold: `TravelTimeCost(offset=10,
  exponent=3)` costs `max(0, x - 10)**3` for a vehicle that drives `x` seconds.
  `clip=False` is the literal formula, `(x - 10)**3`, which is negative, a
  reward, below 10. A negative threshold, `TravelTimeCost(offset=-60)`, is a
  fixed charge: `x + 60` for every vehicle that drives at all, 0 for an idle
  one, and the engine computes the raw cost of such a constraint exactly, so a
  vehicle back at 0 is never charged. That costs speed: the engine recomputes
  the constraint for every unit a move changes instead of updating it by the
  difference, and a routing solve with `TravelTimeCost(offset=-60)` took about
  half as many steps per second as one with `TravelTimeCost()` (100 to 1,000
  visits). A positive threshold and `clip=False` are not recomputed this way.
  Either formula applies per unit: per vehicle, per slot and so on, on every
  unit the constraint evaluates, raw 0 included. It is not one formula over the
  total violation, so with `clip=False` an idle vehicle contributes
  `(0 - 10)**3 = -1000`.
  `clip=False` with a non-zero offset is refused on hard, and on medium where
  medium counts toward the hard score (task assigning), because hard 0 must
  mean no violation: `ValueError: constraint 'vehicle_capacity_cost':
  clip=False with a non-zero offset cannot be hard, because hard 0 must mean no
  violation; use clip=True (a threshold) or another level`.

A constraint may be picked several times. Each pick is its own instance with its
own settings, and the solver adds their costs: `TravelTimeCost(exponent=2)` and
`TravelTimeCost(exponent=3)` together cost `x**2 + x**3`. Picking a constraint
again adds a second instance, so to change a default pick, replace it in the list
rather than appending: `[*get_constraints(), TravelTimeCost(weight=10)]` charges
the travel time 11 times. A further pick usually reuses the raw cost computed
for the first one, so it costs much less than a new constraint. The examples write
every pick as a class call; the `constraints` module also has ready-made default
instances such as `vehicle_capacity_cost`, which is `VehicleCapacityCost()`.
`constraint_info()` on a use case lists its constraints with their default level
and weight.

To replan after the problem changed without moving more than needed, add
`DisruptionCost(reference=<the earlier plan>, weight=...)`: it charges every visit,
shift or item the earlier plan placed that is now elsewhere, and `disruption()` on
the use case reports how many moved
([guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#replanning-with-minimal-disruption)).

## Your own problem, in Python

`optimaru.modeling` solves a problem that none of the use cases covers, written in Python, with
the same engine. Declare the decisions and write each constraint as a function of one unit; the
engine re-asks only the units a move touched:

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

A model can carry scenarios, and a constraint with a risk measure (`om.expected()`,
`om.quantile(a)`, `om.cvar(a)`, `om.worst_case()`) is scored over them. With a C++ compiler on
the machine, `solve` compiles the Python functions (14 to 27 times as many steps per second) and
checks each copy against its function; one that cannot be translated runs in Python, or in C++ that
you write for it. A model solves on your machine, never on the API. The [guide](https://github.com/optimaru/optimaru/blob/main/docs/modeling.md) has the
details.

## Where could this go, and what does each part cost?

Every use case answers two read-only questions about a solution, locally, like
`constraint_costs`: `recommend_placements` scores every place of one element or entity
and returns the best ones, and `explain_placements` says what each placed one costs and
what keeps each unplaced one out, constraint by constraint. Continuing the vehicle routing example above:

```python
best = vrp.recommend_placements(plan, "C1", top=2)
print([(row["list"], row["positions"], row["score_change"]) for row in best])
print(vrp.explain_placements(plan)["placed"][0]["constraints"])
```

Output:

```
[('V1', [1], (0, 0, 0)), ('V1', [0], (0, 0, -205))]
[{'name': 'travel_time_cost', 'label': '', 'level': 'soft', 'before': 966, 'after': 194, 'change': -772}, {'name': 'unassigned_visits_cost', 'label': '', 'level': 'medium', 'before': 0, 'after': 10, 'change': 10}]
```

C1 is best where it is (a change of zero); first in the route it would cost 205 seconds more.
The first explained visit, C2, is the one the plan gains most from dropping: taking it out saves
772 driving seconds but leaves it unassigned (10 penalty minutes on the medium level). The rows are
keyed by the use case's ids. The use-case guide's "Recommend and explain placements" has the row
shapes and what each use case places.

A visit left unassigned raises nothing: it costs medium points. `vrp.unassigned_reasons(plan)`
(and `pickup_delivery.unassigned_reasons`) returns, per unassigned id, the hard and medium
rules that get worse at its best place: `{"C2": ["vehicle_capacity_cost"]}`, for example, had
C2's demand been more than any vehicle carries.

## The optimaru API

The optimaru API is the Enterprise edition: this engine as a hosted service. Its solve
request is the Python call, so one setting moves a program that uses this package onto
it, an API key in the environment or in code:

```bash
export OPTIMARU_API_KEY=om_live_...
```

```python
import optimaru

optimaru.use_api("om_live_...")
```

With a key, `solve(model, ...)` and `solve_request(request, ...)` send the problem to
the API, wait for the solve job and return what they return on your machine. A problem
built from the compiled classes is solved in place and cannot be sent: pass its model, or,
for vehicle routing, pickup and delivery, order picking, employee scheduling and school
timetabling, pass the problem model to `solve` or a request to `solve_request`. The
compiled `Solver` class used directly keeps solving locally, as in the example above.
`optimaru.use_local()` turns the API off again, `OPTIMARU_API_URL` names another API,
and what the API refuses raises `optimaru.ApiError`. A `solve` keyword or a `SolverConfig`
field left at its default takes the default of the engine the API runs, which can be an
earlier release than yours; a request carries all its own fields. The
[guide](https://github.com/optimaru/optimaru/blob/main/docs/use-cases/README.md#solving-on-the-optimaru-api)
has the details.

Twelve use cases also declare constraints of the Enterprise edition, 150 in all
(`<use case>.constraints.enterprise_constraints()`): code names them like any other
constraint and they travel to the API with the other picks, but this package does not score
them, and a local solve with one raises `optimaru.EnterpriseOnlyError`.

## From an AI assistant

`pip install "optimaru[mcp]"` adds an MCP server for AI assistants, `python -m optimaru.mcp` (or
`optimaru-mcp`), on stdio. Its tools list the use cases, give a use case's constraints and the JSON
schema of its input, solve (on your machine, or on the optimaru API when `OPTIMARU_API_KEY` is set;
the time limit is capped by `OPTIMARU_MCP_MAX_SECONDS`, 60 by default), score a solution, recommend
the places of one of its elements and explain what each placement costs. The
documentation site also carries `llms.txt` and `llms-full.txt`. The
[guide](https://optimaru.com/engine-docs/latest/ai-assistants/) has client configuration. The
server is listed in the MCP Registry as `io.github.optimaru/optimaru`, and this repository is a
Claude Code plugin marketplace: `/plugin marketplace add optimaru/optimaru`, then
`/plugin install optimaru@optimaru`.

<!-- mcp-name: io.github.optimaru/optimaru -->

## Use cases

| Family | `optimaru.…` |
| --- | --- |
| Routing & logistics | `vehicle_routing`, `pickup_delivery`, `order_picking`, `facility_location` |
| Scheduling | `employee_scheduling`, `flight_crew_scheduling`, `maintenance_scheduling`, `project_job_scheduling`, `semiconductor_scheduling`, `food_packaging`, `task_assigning`, `meeting_scheduling` |
| Timetabling | `school_timetabling`, `conference_scheduling`, `sports_league_scheduling`, `tournament_scheduling` |
| Allocation & packing | `bed_allocation`, `bin_packing`, `box_sizing`, `container_loading`, `knapsack`, `assembly_line_balancing`, `quadratic_assignment`, `max_cut` |

Each subpackage is loaded on first use, so `import optimaru` stays cheap.
`list_constraints()` on a use case shows the constraint plugins it ships with,
and `constraint_info()` their defaults.

Construction heuristics that a plugin registers for a use case are tried across the parallel
starts with `config.construction.portfolio = "rotate"` (start *i* uses construction *i mod n*)
or `"best"` (every start keeps the best); the default, `"off"`, leaves the solve as it is
([extending guide](https://github.com/optimaru/optimaru/blob/main/docs/extending.md#constructions-of-your-own)).

## Moves of your own

A search step that makes sense in your problem alone can be written in C++, in one file, and loaded
into the installed package. It runs inside the solver, with no Python in the loop:

```python
from optimaru import knapsack, moves

config = knapsack.SolverConfig()
config.custom_moves.libraries = [moves.build("my_moves.cpp")]
solution = knapsack.solve(problem, config=config)
```

It needs a C++17 compiler, on Linux or macOS. The
[guide](https://github.com/optimaru/optimaru/blob/main/docs/move-libraries.md) has two moves to start from.

## Links

- Website: <https://optimaru.com>
- Source, docs and benchmarks against OR-Tools: <https://github.com/optimaru/optimaru>
- Example notebooks, one per use case, each opens in Colab: <https://github.com/optimaru/optimaru/tree/main/examples>
- Documentation: <https://optimaru.com/engine-docs/latest/>
- Questions and ideas: <https://github.com/optimaru/optimaru/discussions>

This package is the free, open-source edition (Apache-2.0). The Enterprise
edition hosts the same engine as the optimaru API.

## License

Apache-2.0. The engine and several use cases are derived from
[Timefold Solver](https://github.com/TimefoldAI/timefold-solver) and
[Timefold Quickstarts](https://github.com/TimefoldAI/timefold-quickstarts)
(both Apache-2.0); the wheel ships `LICENSE`, `NOTICE` and `THIRD-PARTY-LICENSES`, and the
[NOTICE](https://github.com/optimaru/optimaru/blob/main/NOTICE) file lists the
attribution. optimaru is not affiliated with or endorsed by Timefold BV.
The compiled extensions are built with
[pybind11](https://github.com/pybind/pybind11) (BSD-3-Clause), whose license
is reproduced at the end of NOTICE. The musllinux and Windows wheels also
bundle the C++ runtime libraries they load (libstdc++ and libgcc under
GPL-3.0-or-later with the GCC Runtime Library Exception; the Microsoft Visual
C++ runtime); `THIRD-PARTY-LICENSES`, shipped in every wheel, has their terms.
