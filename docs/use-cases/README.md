# Use cases

Each use case is an independent problem built on the engine in
[`core/optimaru/`](../../core/optimaru) and shipped as a subpackage of
`optimaru`. This directory holds one guide per use case. Competing solvers
(OR-Tools CP-SAT / Routing) never live in the package; they are in
[`benchmarks/`](../../benchmarks).

| Use case (guide) | Python package |
| --- | --- |
| [assembly-line-balancing](assembly-line-balancing) | `optimaru.assembly_line_balancing` |
| [bed-allocation](bed-allocation) | `optimaru.bed_allocation` |
| [bin-packing](bin-packing) | `optimaru.bin_packing` |
| [box-sizing](box-sizing) | `optimaru.box_sizing` |
| [conference-scheduling](conference-scheduling) | `optimaru.conference_scheduling` |
| [container-loading](container-loading) | `optimaru.container_loading` |
| [employee-scheduling](employee-scheduling) | `optimaru.employee_scheduling` |
| [facility-location](facility-location) | `optimaru.facility_location` |
| [flight-crew-scheduling](flight-crew-scheduling) | `optimaru.flight_crew_scheduling` |
| [food-packaging](food-packaging) | `optimaru.food_packaging` |
| [knapsack](knapsack) | `optimaru.knapsack` |
| [maintenance-scheduling](maintenance-scheduling) | `optimaru.maintenance_scheduling` |
| [max-cut](max-cut) | `optimaru.max_cut` |
| [meeting-scheduling](meeting-scheduling) | `optimaru.meeting_scheduling` |
| [order-picking](order-picking) | `optimaru.order_picking` |
| [pickup-delivery](pickup-delivery) | `optimaru.pickup_delivery` |
| [project-job-scheduling](project-job-scheduling) | `optimaru.project_job_scheduling` |
| [quadratic-assignment](quadratic-assignment) | `optimaru.quadratic_assignment` |
| [school-timetabling](school-timetabling) | `optimaru.school_timetabling` |
| [semiconductor-scheduling](semiconductor-scheduling) | `optimaru.semiconductor_scheduling` |
| [sports-league-scheduling](sports-league-scheduling) | `optimaru.sports_league_scheduling` |
| [task-assigning](task-assigning) | `optimaru.task_assigning` |
| [tournament-scheduling](tournament-scheduling) | `optimaru.tournament_scheduling` |
| [vehicle-routing](vehicle-routing) | `optimaru.vehicle_routing` |

A problem that is none of these can be written in Python with `optimaru.modeling`
([Modeling your own problem in Python](../modeling.md)) and solved by the same engine,
with the same `solve`, `calculate_score` and `constraint_costs`.

Every use case is a C++ domain on the optimaru engine with a pybind11 Python
package; they all share one constraint contract (below). Seven of them
(assembly-line-balancing, bin-packing, container-loading, knapsack, max-cut,
quadratic-assignment and semiconductor-scheduling) also carry a pure-Python reference
scorer as `tests/<use case>/reference_<use case>.py`, an independent oracle the C++ costs
are tested against (container loading's scores the positions a solve returned, and checks
that they are a loading at all).

## One way to solve

Every use case has one entry point, `optimaru.<use case>.solve`: it takes the
problem as a pydantic model or as the compiled engine object.
`optimaru.<use case>.solve_request` is the same solve for a pydantic request
(JSON in, JSON out), which carries the solver settings under the names of the
keyword arguments to `solve`.

`solve` takes the problem and the settings as keywords:

```python
solved = uc.solve(
    problem,
    time_limit_seconds=5.0,        # every argument below is optional
    random_seed=42,
    parallel_solver_count=1,
    stop_at_first_feasible=False,  # stop as soon as hard 0 is reached
    full_assert=False,             # check every incremental score (slow; for debugging)
    on_new_best=None,              # called with (step, score) on every new best
    config=None,                   # a SolverConfig; the keywords above override a copy of it
    constraints=None,              # constraint picks; None = the default set
)
```

It returns the solved problem, and the score is on it.

`time_limit_seconds` counts from the call: reading the problem, building what the
engine reads and the construction of the first solution are inside it, not before
it. A construction that is still running at the limit places the rest without a
search (see [How it solves](../how-it-solves.md#1-construction)), so give a large
problem the time its construction needs. What is left after the limit is writing
the result.

- A problem built from the compiled classes (`optimaru.<use case>.<Problem>`)
  is solved in place and returned, with its score in `solved.score`.
- A pydantic problem model from `optimaru.<use case>.models` is not changed:
  `solve` returns a new, solved model with its score fields (`score_hard`,
  `score_soft`, and one per further level the use case has). The model you
  passed stays the problem it was, so it can be solved again or handed to
  `with_initial_solution(problem, solved)`. (`calculate_score(model)`, where a
  use case accepts a model there, is the one call that writes into it: it fills
  in the model's score fields.)
- In vehicle routing, pickup and delivery, order picking, employee scheduling
  and school timetabling the model is the problem of the use case's request
  (`RoutingInput`, `PdpInput`, `SchedulingInput`, `TimetableProblemModel`; in
  order picking the `OrderPickingRequest`, which holds the problem), and the
  solution comes back as the response model `solve_request` returns
  (`RouteSolution`, ...), with its score in `score` (employee scheduling:
  `score_hard` and `score_soft`; school timetabling: `status`,
  `objective_value` and `penalties`). There `config` travels as
  the settings that differ from the defaults and `on_new_best` is refused: the
  model is solved as a request, which has no callback. To start from an earlier
  solution there, hand the request to `with_initial_solution(request, solution)`
  and its result to `solve_request`.

`parallel_solver_count=N` runs N independent starts, start *i* with
`random_seed + i`, and returns the best of them; with `constraints=...` every start
scores on its own copy of the picks. (In food packaging a solve can run several searches
one after the other, `run.operator_rounds`; its starts then meet after each search and all
go on from the best plan.) `on_new_best` reports the first start only, so the returned
score can be better than the last one it was called with. A start that reaches
a target (`stop_at_first_feasible`, `stop.target_score`) stops the others: they
hand over their best so far, and the best of all starts is returned. Which start
gets there first depends on the threads, so with a target and more than one
start the same seed can give a different solution from run to run.

Results are read by id (the employee of a shift id, the route of a vehicle id), so
within one list of a problem every id is its own (a conference talk's `code`, an
employee's `name` in employee scheduling and a team's `name` in tournament scheduling
are such ids too): two shifts, two rooms or two vehicles with one
id raise `ValueError` on a solve and on a score, for a model and for a compiled
problem alike; vehicle routing, pickup and delivery, order picking, project job
scheduling and task assigning refuse the compiled problem when it is made. A compiled problem's message names the list and the id
(`shift id 'S3' is used more than once: every shift needs its own id`); a model
says it in its own words.

`solve_request` takes a request model, `optimaru.<use case>.models.<Name>Request`,
and the constraint selection:

```python
request = uc.models.KnapsackRequest(  # each use case names its own request
    model_input=problem_model,        # the pydantic problem
    time_limit_seconds=5.0,           # the fields below are optional and mean
    random_seed=42,                   # what solve's keywords of the same name do
    parallel_solver_count=1,
    stop_at_first_feasible=False,
    full_assert=False,
    solver_parameters={},             # further SolverConfig settings by group: {"perturbation": {...}}
)
solved = uc.solve_request(request, constraints=None)
```

Every request has these fields (the shared base is `optimaru._models.SolveRequest`).
Earlier versions named two of them differently, and those names are still
accepted, in JSON, as keywords and as attributes: `timelimit` for
`time_limit_seconds` and `num_workers` for `parallel_solver_count`. The request
is not changed. What comes back:

- In 19 use cases the request wraps the problem model as `model_input`, and
  `solve_request` returns what `solve` returns for that model: a new, solved
  model.
- Employee scheduling, order picking, pickup & delivery, school timetabling and
  vehicle routing each return a distinct response model (`ScheduleSolution`,
  `OrderPickingResponse`, `PdpSolution`, `TimetableResultModel`, `RouteSolution`).
  Their `solve()` also takes the problem model and returns that response model.
  Order picking's request holds `trolleys` and `orders` itself instead of a `model_input`. An employee
  scheduling request also has `settings`, the search options of that use case;
  its `settings.random_seed` and `settings.stop_at_first_feasible` are the
  request's own fields under another name. A school timetabling request,
  `TimetableRequest`, holds the problem as a `TimetableProblemModel` and has three
  more fields: `mode` (`"canonical"` or `"quickstart"`, the approximate model of
  `optimaru.school_timetabling.quickstart`), `weights` (the soft weights
  of a solve without `constraints=`) and `initial_solution`; its compiled problem is the `Timetable` that
  `convert_problem` builds from the problem dict.

`Solver(config).solve(problem)` and `solve_with_constraints(problem, picks)`
run the same solver locally, even when an API key is set. Set solver options on
`config` before constructing the solver.

### Choosing the acceptance rule

Pickup and delivery, quadratic assignment, semiconductor scheduling and
vehicle routing let you choose, in `SolverConfig`, which rule local search uses
to accept moves. All four have the same attributes and defaults:

| `acceptance.rule` | Its parameters | Default |
|---|---|---|
| `LATE_ACCEPTANCE` | `acceptance.late_acceptance_size` | 0 = the use case's automatic size |
| `HILL_CLIMBING` | none | |
| `ENTITY_TABU` | `acceptance.entity_tabu_size`: steps a moved entity stays tabu | 7 |
| `SIMULATED_ANNEALING` | `acceptance.simulated_annealing_starting_temperature` (hard, soft), cooling to 0 over the solve; `acceptance.simulated_annealing_temperature_fraction` | (0, 0) = automatic: hard 0, soft = the fraction (0.01) of the start's soft level, at least 1. The soft level alone: the medium level (unassigned visits in vehicle routing, unassigned requests in pickup and delivery) does not count. Give the temperature yourself when your picks can make the soft level positive (a reward, or an offset without `clip`) or larger than the medium level's unit |
| `GREAT_DELUGE` | `acceptance.great_deluge_water_level_step` (hard, soft): how much the water level, which starts at the start's score, rises per step | (0, 0): the level stays at the start's score |
| `STEP_COUNTING_HILL_CLIMBING` | `acceptance.step_counting_hill_climbing_size`: the bar is reset to the current score every this many steps | 400 |
| `RECORD_TO_RECORD_TRAVEL` | `acceptance.record_to_record_start_gap`, `acceptance.record_to_record_end_gap`: the gap below the best score that is still accepted, as a fraction of the start's soft score | 0.02, shrinking to 0.0 over the solve (an end gap above the start gap is the gap throughout) |

The default rule is late acceptance, and simulated annealing in semiconductor
scheduling. In vehicle routing and pickup and delivery an amount you give
yourself (a starting temperature, a water level step) is on the scale the
search compares in, where the medium level counts 10^9 per unit: only the
automatic temperature leaves the medium level out. The record-to-record gaps
are fractions of that same scale, so a start that leaves work unassigned
widens them. A great deluge needs a step chosen for the instance: at (0, 0) it
takes every move that keeps the score at or above the start's and never
tightens.

### The descent at the end

Late acceptance gets better slowly and evenly, and the larger the problem, the longer it
takes to converge. A time limit that comes first would return a solution that single
moves can still improve. In 17 of the 24 use cases the search goes back to its best solution
when a tenth of the time limit (or of the step limit) is left, and takes only moves that make
nothing worse from there. A descent that stalls is kicked as any search is, and descends
again from there. The routing use cases, employee scheduling and school timetabling
do not (it was not measured there), nor do bin packing, box sizing and semiconductor
scheduling, which search with rules of their own. A search in a later
[stage](#late-acceptance-in-stages) has converged before and has no such end, and neither
has another `acceptance.rule` or an `acceptance.late_acceptance_size` of your own: a length
chosen for the time limit converges as the limit comes, and a descent would cut that short.

### Late acceptance in stages

A late acceptance history is a trade: a short one converges fast, a long one
finds more and needs longer. In bed allocation, facility location, food packaging,
knapsack, maintenance scheduling, max-cut, quadratic assignment and sports league
scheduling the search does not stay with one length. `acceptance.late_acceptance_size`
is the history of the first stage. Once that stage has converged and no new
best has come for a while, late acceptance starts over from the start's score
with the history doubled, then doubled again, as long as the next stage still
fits in the time limit (or the step limit; a stage is taken to last twice as
long as the one before). The best solution is kept throughout, so a solve is
never worse for a later stage, and a small instance uses a budget that one
short history would leave idle. A
history stops growing at 2^20 entries (16 MB per start); from there a stage
starts over with that length. A stage walks below the best for a while and
does not know the `unimproved_*` limits: one shorter than a stage ends the
solve inside it, with the best solution so far.

A use case can also draw its own macro moves less often from the first
restart on (`AcceptanceSettings::later_stage_custom_move_share`): a later stage
takes worse solutions for a long while, and moves that each make a pass over
the whole solution would take the steps of the moves that polish. Facility
location does, at a tenth of `custom_moves.share`.

Only a solve that the construction starts runs in stages. One that starts from
a solution you give (`with_initial_solution`, a request's `initial_solution`),
also one that places only a part and leaves the rest to the construction,
keeps the one history of `acceptance.late_acceptance_size` and searches with the
ruin-and-recreate kicks, as every solve did before the stages: the start's
score is then no lower than where the search stands, so starting over from it
would loosen nothing and take the place of a kick. In 0.5.0 such a solve ran
in stages too, and one whose improvements come from the kicks could return its
start whatever the budget.

Whether a stage fits is judged on how far the solve is: the larger of the time
used over the time limit and the steps used over the step limit. So with a
time limit, which stage a solve reaches depends on the clock. A seeded,
step-limited solve repeats as long as the step fraction is the larger one;
give it a time limit generous enough for the steps.

## Solving on the optimaru API

The optimaru API is the Enterprise edition of the engine: the same engine, run as a
hosted service. The body of its solve request is the Python call (the first argument and
the keywords of `solve` or `solve_request`, as JSON), so a program that uses this
package moves onto it with one setting, an API key. Give it in the environment:

```bash
export OPTIMARU_API_KEY=om_live_...
```

or in code:

```python
import optimaru

optimaru.use_api("om_live_...")
```

With a key, `solve(model, ...)` and `solve_request(request, ...)` send the problem to
the API, wait for the solve job and return what they return on this machine: a new
solved model, or the response model. The rest of the program stays as it is. Without a
key nothing is sent.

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
  limit gives the same result there as here on the same engine version. A `solve` keyword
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

The request the API takes, endpoint by endpoint, is its REST reference; this section is
what the package does with it. A new use case decides where it solves when it is added:
`optimaru/_api.py` has one decorator for each answer (see
[Layout of a use case](#layout-of-a-use-case)).

### From an AI assistant

`pip install "optimaru[mcp]"` adds an MCP server, `python -m optimaru.mcp`, whose `solve` tool
takes the same problem or request JSON as above (time limit capped, one start) and goes to the API
in the same way when `OPTIMARU_API_KEY` is set; [Using optimaru from an AI assistant](../ai-assistants.md)
has its tools and client configuration.

## Constraints: names and knobs

Every constraint is one named component, `<Subject>Cost` in C++ and Python and
`<subject>_cost` as its Python name (`vehicle_capacity_cost`; the C++ registry
name is the camelCase `vehicleCapacityCost`). Its raw cost is `0` when nothing
is violated and positive otherwise; a **reward** (a quantity to maximize, such
as knapsack's `selected_value_cost`) has a raw cost `<= 0`.

A selection is a list of picks, written as class calls
(`[VehicleCapacityCost(), TravelTimeCost(weight=10)]`). Each pick sets five
knobs and nothing else:

- `weight` — `None` keeps the default weight, in units of the constraint's
  level.
- `level` — `None` keeps the default level. Otherwise a `Level` from the
  package's `constraints` module, or its name: `Level.HARD` / `"hard"`,
  `Level.MEDIUM` / `"medium"`, `Level.SOFT` / `"soft"`. `medium` needs a domain
  with a medium level. A reward refuses `"hard"`, and a structural constraint
  (`level_flippable` false, e.g. school timetabling's `fixed_slots_cost`)
  refuses any change of level.
- `exponent` — `1.0` by default, `> 0`, sign-preserving; applied per unit for
  a unit constraint and to the single total for a global one, before the
  weight.
- `offset` — `0.0` by default, any finite number, in the unit of the raw cost;
  keyword-only. It shifts the shaping at the same granularity as `exponent`.
- `clip` — `True` by default; keyword-only. `True` makes the offset a
  threshold, `sign(x) * max(0, |x| - offset) ** exponent`: only the part of a
  raw cost `x` beyond the offset counts. `False` is the literal formula, the
  sign-preserving `(x - offset) ** exponent`, which is negative (a reward)
  below the offset and charges every unit the constraint evaluates, a raw 0
  included. Each use case's README says which units those are. `clip=False`
  with a non-zero offset is refused on hard, and on medium where medium
  counts toward the hard score (task assigning), because hard 0 must mean no
  violation: `ValueError: constraint 'vehicle_capacity_cost': clip=False with
  a non-zero offset cannot be hard, because hard 0 must mean no violation; use
  clip=True (a threshold) or another level`. The threshold (`clip=True`) is
  allowed on every level.

So `TravelTimeCost(offset=10, exponent=3)` adds `max(0, x - 10)**3` per
vehicle, and the soft `TravelTimeCost(offset=10, exponent=3, clip=False)` adds
`(x - 10)**3` per vehicle, an idle one included. Both formulas apply per unit,
not to the total. With `offset=0` both modes are the plain `x ** exponent`. A
weight of 0 contributes exactly 0 at any exponent and offset. A unit constraint
picked at weight 0 is also left out of the moves, so it costs the search no
time, and `constraint_costs()` still reports its raw cost. (A global constraint
is left out only if it declares it can be, and a constraint that school
timetabling or employee scheduling compiles into a shared group is still
evaluated with that group.)

A negative offset with `clip=True` is a fixed charge per unit in use:
`TravelTimeCost(offset=-60)` adds `x + 60` for a vehicle that drives and 0 for
an idle one. That jump at 0 needs the raw cost exactly, so the engine recomputes
such a constraint for every unit a move changes instead of updating it by the
difference. The score is the same, but the solve is slower: in vehicle routing
it took about half as many steps per second as `TravelTimeCost()` on 100 to
1,000 visits. A positive threshold and `clip=False` are not recomputed this
way.

A constraint may be picked several times. Each pick is its own instance with its
own knobs (its level included) and, where the constraint has domain parameters,
its own parameters. The instances are scored independently and add up, so
`[TravelTimeCost(exponent=2), TravelTimeCost(exponent=3)]` is `x**2 + x**3`, and
two identical picks count twice. A further pick of a constraint without
domain parameters usually reuses the raw cost the engine computed for the first
one and only shapes it again, so it costs much less than a new constraint.
An empty list is an error, and so is an
unknown name. Each package's `constraints` module also holds ready-made default
instances under the snake-case names (`vehicle_capacity_cost` is
`VehicleCapacityCost()`); the docs and examples use the class calls.

Some domains also have a **medium** level between hard and soft (unassigned
visits, stays, requests, tasks, ...). Any flippable constraint may be moved onto
it, and a weight is in units of the level in effect. The domain declares once how
medium folds into the engine's hard/soft score (`medium_fold` on every
`constraint_costs()` entry). Where it folds below hard (task assigning), medium is
whole numbers like hard: each unit's contribution is rounded, so a small fractional
weight can round to nothing, and a reward refuses `"medium"`.

Defaults are declared once, in C++ (`kDefaultWeight` / `kDefaultLevel` on the
component). Python reads them from `<package>.constraint_info()`, one
`ConstraintInfo` row per constraint with the fields `name`, `default_level`,
`default_weight`, `level_flippable`, `reward` and `default_enabled`.

- `list_constraints()` lists the names of a use case's constraints, on or off by
  default, without `disruption_cost`. The ones on by default are the
  `default_enabled` rows of `constraint_info()`.
- `constraint_costs(solution, constraints=None)` reports every selected
  constraint's raw costs as `{key: {costs, weight, exponent, offset, clip,
  global, level, reward, level_flippable, name, label, default_weight,
  default_level}}` (`weight` / `level` / `exponent` / `offset` / `clip` are the
  pick's knobs, `default_*` what `None` means). The key of the first pick of a
  name is the name, the k-th is `name#k`, in pick order; a scoped constraint
  also lists the units it evaluates as `units`, and a domain with a medium
  level adds `medium_fold`.
- `constraints.score(costs, picks)` re-prices them in pure Python with the
  engine's arithmetic.

### Parameters and their costs

Many input fields act only through a cost: a vehicle's `max_end_time` matters only
because `vehicle_max_end_time_cost` charges the seconds past it, and a worker's
`unavailable_dates` only because `employee_unavailability_cost` charges a shift on one
of them. A selection that leaves such a cost out would not score the field at all: at
most an insertion heuristic still steers by it, and nothing keeps a move from breaking it. So a request that sets one of these fields away from its default, while the
effective selection holds none of the costs that read it, is refused with
`ValueError`. The message names the field, where it is set, and the costs to add:

```text
vehicle V1 sets max_end_time, but the constraints leave out vehicle_max_end_time_cost,
the cost that scores it: add one, or leave max_end_time at its default (0)
```

- **The effective selection** is the one the solve scores: the defaults when
  `constraints` is None, the picks otherwise (employee scheduling: the request's
  `constraints`; school timetabling: the `constraints=` picks, while the default fast
  path scores every cost). A pick at weight 0 counts: it is a choice the caller
  made, not an omission. So does a cost the defaults hold at weight 0 (an opt-in
  objective): pickup-delivery's `order_time` is accepted with the defaults although
  `squared_order_age_cost` weighs nothing there, as the owner set the rule ("a default
  set that includes the cost changes nothing for default requests"); give that cost a
  weight to use `order_time`. Where several costs read one field, any one of them is enough.
- **Checked where the input is the JSON model**: `solve_request`, and `solve()` given the
  pydantic model. A compiled problem is solved as it is given. A pick that the engine
  refuses (an unknown name, a bad knob) is reported for what it is before the parameter
  check. With an API key set the request is sent as it is and checked where it is
  solved, by a server on this release.
- **Not checked**: required fields (they have no unset state); fields that shape times,
  places or quantities every cost reads (durations, dates, locations, service times,
  start times); rules the engine enforces whatever the selection (school timetabling's
  fixed slots and parallel groups, max cut's fixed partition, semiconductor scheduling's
  decoder rules, routing's forbidden visits and requests, which are always on); fields
  with an effect besides their cost (routing profile `distances` and visit `demand`,
  which the solution reports as driving meters and load; school timetabling's
  `required_room_type`, which the room assignment reads; semiconductor scheduling's lot
  `priority` and option `preference_cost`, which the decoder's dispatch order and default
  machine read); and a field left at a default that already means something
  (pickup-delivery `max_stops=20`, school timetabling's `max_periods_per_day=6`): only a
  value other than the default is checked, so a default limit without its cost is still
  only steered toward by the insertion heuristics, not scored. A value that switches something off, such as
  a tag list emptied of all but one tag, is still a value other than the default: drop the
  field, or keep its cost at weight 0.

The fields each use case checks (`models.parameter_uses(model)` lists the ones an input sets):

| Use case | Field (default) | Cost(s) |
| --- | --- | --- |
| assembly line balancing | `precedences` ([]) | `task_precedence_cost` |
| | `max_stations` (None) | `max_stations_cost` |
| | `same_station_groups` ([]) | `same_station_groups_cost` |
| | `different_station_pairs` ([]) | `different_station_pairs_cost` |
| | task `min_station` (0), `max_station` (None) | `task_station_bounds_cost` |
| | task `fixed_station` (None) | `fixed_task_stations_cost` |
| | task `forbidden_stations` ([]) | `forbidden_task_stations_cost` |
| bed allocation | department `minimum_age`, `maximum_age` (None) | `department_min_age_cost`, `department_max_age_cost` |
| | department `specialty_to_priority` ({}), stay `specialty` ("") | `department_specialty_cost` or `department_specialty_priority_cost` |
| | room `gender_limitation` (ANY_GENDER) | the gender cost of the value set |
| | room `equipment` ([]) | `required_patient_equipment_cost` or `preferred_patient_equipment_cost` |
| | stay `patient_required_equipment`, `patient_preferred_equipment` ([]) | `required_patient_equipment_cost`, `preferred_patient_equipment_cost` |
| | stay `patient_preferred_maximum_room_capacity` (None) | `preferred_max_room_capacity_cost` |
| bin packing | item `color` (None) | `color_conflict_cost` |
| | `conflicts` ([]) | `item_conflict_cost` |
| box sizing | box `max_weight` (None), `cost` (0.0) | `box_weight_cost`, `box_cost` |
| | box `required` (False) | `box_type_limit_cost` or `box_type_cost` |
| | `max_box_types` (None) | `box_type_limit_cost` |
| | box `dim_divisor` (None), parcel `zone` (None), `rate_tables` ([]) | `shipping_cost` |
| container loading | container `max_weight` (None) | `container_weight_cost` |
| | item `max_load_on_top` (None) | `stacking_load_cost` |
| | item `unload_order` (None), `manual_unload` (False), `unloading_policy` ("strict") | `unloading_order_cost` |
| | `stop_zones` ([]) | `stop_zone_cost` |
| | item `group` (None) | `group_split_cost` |
| | item `max_stack_layers`, `stack_group` (None), `stacking_rules` ([]) | `stacking_rule_cost` |
| | container `max_offset_length`, `max_offset_width` (None) | `balance_limit_cost` |
| | container `axle_groups` ([]), `tare_weight` (None) | `axle_load_cost` (a `tare_weight` with `rate_tables`: or `shipping_cost`) |
| | container `dim_divisor`, `zone` (None), `rate_tables` ([]) | `shipping_cost` |
| | item `priority` (1) | `unplaced_item_cost` or `optional_item_cost` |
| | item `optional` (False) | `optional_item_cost` |
| | item `segregation_class` (None), `segregation_rules` ([]) | `segregation_cost` |
| | group rule `all_or_none`, `single_container` (False) | `incomplete_group_cost`, `single_container_cost` |
| conference scheduling | talk `speakers`, tags, `audience_*`, `content_tags`, `language` ("en"), `favorite_count`, `crowd_control_risk`, `prerequisite_talks`, `mutually_exclusive_talks_tags`; speaker and room `unavailable_timeslots` and tag lists; room `capacity`, `talk_types`; timeslot tags; `minimum_consecutive_talks_pause_in_minutes` (30; 0 needs nothing) | the costs that read each field, listed in `_TALK_COSTS`, `_SPEAKER_COSTS`, `_ROOM_COSTS` and `_TIMESLOT_COSTS` of `conference_scheduling/models.py` |
| employee scheduling | shift `required_skill` ("") | `required_skill_cost` |
| | worker `unavailable_dates`, `undesired_dates`, `desired_dates` ([]) | `employee_unavailability_cost`, `undesired_day_cost`, `desired_day_cost` |
| | worker `desired_shifts` ([]) | `desired_shift_cost` (opt-in: not in the defaults) |
| facility location | consumer `distance_weight` (1.0) | `distance_from_facility_cost` |
| flight crew scheduling | assignment `required_skill` ("") | `required_skill_cost` |
| | employee `unavailable_days` ([]) | `employee_unavailability_cost` |
| knapsack | `resource_capacities`, item `resource_usage` ({}) | `resource_capacity_cost` |
| | `mandatory_items`, `forbidden_items` ([]) | `mandatory_items_cost`, `forbidden_items_cost` |
| | item `requires` ([]) | `item_dependency_cost` |
| | selection group `min_selected` (0), `max_selected` (None) | `selection_group_bounds_cost` |
| maintenance scheduling | job `min_start_date`, `max_end_date` (None) | `min_start_date_cost`, `max_end_date_cost` |
| | job `ideal_end_date` (None) | `before_ideal_end_date_cost` or `after_ideal_end_date_cost` |
| | job `tags` ([]) | `tag_conflict_cost` |
| max cut | `same_partition_pairs`, `different_partition_pairs` ([]) | their costs |
| | `min_partition_size`, `max_partition_size` (None) | `partition_size_bounds_cost` |
| meeting scheduling | room `capacity` (0) | `room_capacity_cost` or `larger_room_capacity_cost` |
| | meeting `required_attendees`, `preferred_attendees` ([]) | any of the attendance costs, `room_capacity_cost`, `room_change_cost` |
| pickup-delivery | vehicle `max_travel_time`, `max_route_duration`, `max_end_time` (0), `max_stops` (20; 0, no cap, needs nothing), `min_load_ratio`, `fixed_cost`, `max_route_radius_meters` (0), `pinned_stops` (0) | the matching vehicle cost, `pinned_stops_cost` |
| | request `order_time` (0), `required_vehicle`, `group` (None) | `squared_order_age_cost`, `required_vehicle_cost`, `request_group_cost` |
| | stop `max_end_time` (86400) | `max_end_time_cost` |
| | profile `preferred_requests` ([]) | `profile_preferred_request_cost` |
| project job scheduling | project `release_date`, `critical_path_duration` (0) | `project_delay_cost` |
| | resource `renewable` (True) set to False | `non_renewable_resource_capacity_cost` |
| quadratic assignment | `assignment_costs` (None) | `assignment_cost` |
| | `fixed_assignments` ({}), `forbidden_assignments` ([]) | `pinned_assignments_cost`, `forbidden_assignments_cost` |
| | `facility_demands`, `location_capacities` ({}) | `location_capacity_cost` |
| school timetabling | teacher and class `unavailable`, course `forbidden_slots` ([]) | `disallowed_slot_cost` |
| | teacher `max_periods_per_week` (None), `max_periods_per_day` (6) | `teacher_max_periods_cost` |
| | teacher `max_consecutive_periods` (4), `preferred_free_days` ([]) | `teacher_max_consecutive_periods_cost`, `teacher_free_day_cost` |
| | subject `avoided_periods`, `preferred_periods` ([]) | `avoided_period_cost`, `non_preferred_period_cost` |
| | course `max_periods_per_day` (1), `block_periods` (0 or 1) | `course_max_periods_per_day_cost`, `block_adjacency_cost` |
| semiconductor scheduling | machine `minimum_batch_size` (1) | `min_batch_size_cost` |
| | lot `max_cycle_time` (None), operation `max_queue_time` (None) | `max_cycle_time_cost`, `max_queue_time_cost` |
| sports league scheduling | match `classic_match`, round `weekend_or_holiday` (False) | `workday_classic_matches_cost` |
| | `distance_to_team` ([]) | any of the five hop costs |
| task assigning | task type `required_skills` ([]) | `required_skill_cost` |
| | task `priority` MAJOR or CRITICAL (MINOR) | `major_` / `critical_priority_task_end_time_cost` |
| tournament scheduling | `unavailability_penalties` ([]) | `team_unavailability_cost` |
| vehicle routing | vehicle `max_travel_time`, `max_route_duration`, `max_end_time`, `max_stops` (0), `min_load_ratio`, `fixed_cost`, `max_route_radius_meters` (0) | the matching vehicle cost |
| | vehicle `capacities`, visit `demands` ([]) | `vehicle_capacities_cost` |
| | vehicle `breaks` ([]) | `vehicle_break_cost` |
| | vehicle `unit_distance_cost` (1.0) | `travel_distance_cost` (in the defaults at weight 0, so give it a weight) |
| | visit `max_end_time` (86400), `time_windows` ([]), `unassigned_penalty_minutes` (-1) | `max_end_time_cost`, `max_end_time_cost`, `unassigned_visits_cost` |
| | visit `group` (None), `after` ([]) | `visit_group_cost`, `visit_order_cost` |
| | visit `picked_up_at` (None) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | visit `reload` (False) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | visit `backhaul` (False) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | vehicle `backhauls_last` (False) | `backhaul_order_cost` |
| | profile `preferred_visits` ([]) | `profile_preferred_visit_cost` |

Food packaging and order picking check nothing: every field a cost reads there is
required (order picking's layout has a default, and its response reports the meters walked
from it whatever the constraints). Facility location's `distances` is not checked either:
`total_distance_meters()` reports from it. Some fields are read by nothing at all, so no selection can
give them an effect: food packaging's job `min_start_time` and `priority`, meeting
scheduling's `entire_group_meeting`, school timetabling's `subject_ids`,
`homeroom_class_id` and `grade`, and facility location's map corners.

## Enterprise constraints

Some constraints belong to the Enterprise edition, the engine the optimaru API runs. This
package declares them next to the others, so a program names them, checks their parameters
and sends them in the same way, and moves onto the API with one setting:

```python
import optimaru
from optimaru.vehicle_routing.constraints import (
    IncompatibleVisitsCost, MaxContinuousDrivingCost, get_constraints,
)

picks = [
    *get_constraints(),
    IncompatibleVisitsCost(pairs=[(0, 3), (2, 5)]),  # visits 0 and 3, 2 and 5 never share a vehicle
    MaxContinuousDrivingCost(max_driving_seconds=4.5 * 3600, min_rest_seconds=45 * 60),
]
optimaru.use_api()  # OPTIMARU_API_KEY, an account with the Enterprise edition
solution = optimaru.vehicle_routing.solve_request(request, constraints=picks)
```

- A use case's `constraints.enterprise_constraints()` lists them, one ready-made instance
  each (`incompatible_visits_cost` is `IncompatibleVisitsCost()`). They are
  `EnterpriseConstraint` specs (`optimaru/_constraint.py`): the five knobs of every
  constraint and parameters of their own, checked when the spec is made (an index is an
  int >= 0, a pair a two-item list, a table a list of pairs; lists become tuples). Indices
  are positions in the problem's lists, which are a request's lists in their order; school
  timetabling's name teachers, subjects and classes by id.
- They are not part of `get_constraints()` or `constraint_info()`: the default selection and
  the catalog hold what this engine scores. Each spec states the level it gets with
  `level=None` (`default_level`) and what one unit of its raw cost is (`description_en`).
  `<Spec>.parameter_kinds()` says what each parameter takes: the kind's name and a sentence
  about it, or the allowed words.
- This engine does not score them. A solve on this machine, `constraint_costs()` and
  `score()` with one in the selection raise `optimaru.EnterpriseOnlyError` (a `ValueError`)
  instead of solving without it. The API answers an account without the Enterprise edition
  with the same message, as an `ApiError`. Employee scheduling's request takes them in
  `model_input.constraints` like its other constraints.
- A build that scores them adds their components through the engine's extension point
  (see [Extending a use case](../extending.md#constraints-beyond-the-default-assembly)) and
  sets `scored_here` on their spec classes.

| Use case | Enterprise constraints |
| --- | --- |
| [Bin packing](bin-packing/README.md#enterprise-constraints) | `bin_load_balance_cost`, `item_group_split_cost`, `max_items_per_bin_cost`, `bin_extra_capacity_cost`, `max_distinct_classes_per_bin_cost`, `ship_alone_cost`, `allowed_bin_cost`, `bin_price_cost`, `min_bin_fill_cost` |
| [Box sizing](box-sizing/README.md#enterprise-constraints) | `min_box_fill_cost`, `allowed_box_cost`, `parcel_clearance_cost` |
| [Container loading](container-loading/README.md#enterprise-constraints) | `center_of_gravity_height_cost`, `heavy_on_top_cost`, `preferred_orientation_cost`, `group_contiguity_cost`, `group_mixing_cost`, `max_containers_cost`, `used_height_cost`, `mixed_support_cost` |
| [Employee scheduling](employee-scheduling/README.md#enterprise-constraints) | `weekend_share_imbalance_cost`, `split_weekend_cost`, `backward_rotation_cost`, `max_consecutive_nights_cost`, `night_share_imbalance_cost`, `min_senior_per_day_cost`, `shift_start_variation_cost`, `max_total_minutes_cost`, `max_working_weekends_cost`, `max_consecutive_weekends_cost`, `identical_weekend_shift_cost`, `rolling_window_cost`, `min_consecutive_days_off_cost`, `weekly_continuous_rest_cost`, `min_total_minutes_cost`, `undesired_shift_cost`, `shift_near_day_off_cost`, `max_distinct_locations_cost`, `site_change_rest_cost` |
| [Facility location](facility-location/README.md#enterprise-constraints) | `max_open_facilities_cost`, `max_service_distance_cost`, `facility_utilization_balance_cost`, `required_facility_cost`, `min_open_facilities_cost` |
| [Maintenance scheduling](maintenance-scheduling/README.md#enterprise-constraints) | `crew_workload_balance_cost`, `max_parallel_jobs_cost`, `preferred_crew_cost` |
| [Order picking](order-picking/README.md#enterprise-constraints) | `priority_order_cost`, `trolley_workload_balance_cost`, `max_trolley_distance_cost`, `pick_zone_cost`, `max_orders_per_trolley_cost`, `trolley_weight_cost`, `max_picks_per_trolley_cost`, `trolley_mixing_cost`, `pick_precedence_cost`, `max_trolley_duration_cost`, `min_trolley_load_cost`, `order_deadline_cost`, `order_completion_time_cost` |
| [Pickup and delivery with time windows (PDPTW)](pickup-delivery/README.md#enterprise-constraints) | `max_ride_time_cost`, `last_in_first_out_cost`, `incompatible_requests_cost`, `workload_balance_cost`, `max_waiting_time_cost`, `vehicle_overtime_cost`, `emission_cost`, `territory_cost`, `separate_vehicle_requests_cost`, `direct_shipment_cost`, `first_in_first_out_cost`, `soft_deadline_cost`, `max_route_distance_cost`, `max_continuous_driving_cost`, `driver_consistency_cost`, `min_stops_cost`, `waiting_time_cost`, `request_vehicle_cost` |
| [Project job scheduling](project-job-scheduling/README.md#enterprise-constraints) | `resource_leveling_cost`, `project_deadline_cost`, `weighted_project_delay_cost`, `job_time_window_cost` |
| [School timetabling](school-timetabling/README.md#enterprise-constraints) | `course_day_spread_cost`, `late_subject_cost`, `teacher_room_change_cost`, `teacher_max_days_cost`, `class_last_period_cost`, `teacher_daily_load_balance_cost`, `class_daily_periods_cost`, `teacher_min_daily_periods_cost`, `class_late_start_cost`, `teacher_interval_max_days_cost`, `class_interval_max_days_cost`, `teacher_max_span_cost`, `class_max_span_cost`, `teacher_max_gaps_cost`, `class_max_gaps_cost`, `teacher_lunch_break_cost`, `class_lunch_break_cost`, `teacher_gap_length_cost`, `teacher_split_days_cost`, `teacher_period_balance_cost`, `course_min_days_between_cost`, `course_same_period_cost`, `course_period_variety_cost`, `unintended_double_cost`, `course_pair_relation_cost`, `subject_daily_load_cost`, `subject_succession_cost`, `standby_teacher_cost`, `class_teacher_daily_cost`, `block_across_break_cost` |
| [Task assigning](task-assigning/README.md#enterprise-constraints) | `employee_workload_balance_cost`, `preferred_employee_cost`, `forbidden_employee_cost`, `task_deadline_cost`, `max_tasks_per_employee_cost`, `task_group_split_cost`, `task_precedence_cost` |
| [Vehicle routing](vehicle-routing/README.md#enterprise-constraints) | `workload_balance_cost`, `incompatible_visits_cost`, `max_route_distance_cost`, `max_continuous_driving_cost`, `territory_cost`, `driver_consistency_cost`, `soft_deadline_cost`, `max_waiting_time_cost`, `vehicle_overtime_cost`, `emission_cost`, `route_compactness_cost`, `last_in_first_out_cost`, `visit_time_gap_cost`, `visit_position_cost`, `visit_vehicle_cost`, `direct_sequence_cost`, `synchronized_arrival_cost`, `min_stops_cost`, `group_contiguity_cost`, `zone_switch_cost`, `waiting_time_cost`, `max_continuous_work_cost`, `max_time_in_vehicle_cost`, `planned_arrival_deviation_cost`, `min_route_duration_cost`, `max_visits_per_type_cost`, `required_companion_cost`, `load_distance_cost`, `deadhead_cost`, `max_vehicles_used_cost`, `fleet_makespan_cost` |

## Layout of a use case

```
optimaru/<use case>/
├── __init__.py, models.py,          the Python API: solve, pydantic models,
│   constraints.py, _core.pyi        constraint specs, extension stubs
├── _constraints/                    the spec classes constraints.py lists, one per file
└── cpp/
    ├── bindings.cpp                 pybind11 module optimaru.<use case>._core
    ├── CMakeLists.txt               core library, demo and C++ tests
    ├── main.cpp                     the demo
    └── <ns>/                        the core library: each header with its source
        ├── solver.hpp, solver.cpp   domain Solver: Config -> engine wiring
        ├── constraints.hpp          default constraint assembly
        ├── model/
        │   └── domain.hpp           problem facts, decision variable, Score,
        │                            SolutionTraits specialization
        │                            (also here: demo data, travel times)
        ├── score/
        │   ├── calculation/
        │   │   └── score_calculator.*   full (reference) score
        │   └── constraint/*_cost.hpp  one plugin component per constraint
        └── construct/, move/,       only where the use case has its own
            accept/                  construction, moves (move/custom/;
                                     ruins in move/strategies/
                                     ruin_recreate/ruin/) or acceptor
tests/<use case>/
├── test_*.py                        pytest suite
└── cpp/<ns>_test.cpp, <ns>_plugin_test.cpp
docs/use-cases/<slug>/               README.md, python.md: its guide
```

The constraint-spec base every spec class (in `_constraints/`, listed by `constraints.py`) builds on is
[`optimaru/_constraint.py`](../../optimaru/_constraint.py), shared by all use cases.
The two steps the `solve()` functions share, the keyword overrides on a copy of the
config and the solver call, are in [`optimaru/_solve.py`](../../optimaru/_solve.py), and
what several `models.py` need (the strict model base, the common solver settings, the
checks of `with_initial_solution`) is in [`optimaru/_models.py`](../../optimaru/_models.py).
Where a solve runs is decided in [`optimaru/_api.py`](../../optimaru/_api.py): a use
case decorates its `solve` with `_api.model_solve("<slug>", <Model>)` when the optimaru
API solves it with `solve`, its `solve_request` with `_api.request_solve("<slug>",
"<Response>")` and its `solve` with `_api.compiled_solve(<ProblemModel>, <function>)`
when the API solves it with `solve_request`: the function gets a problem model passed
to `solve`, with the keywords of the call, and solves it as the request they describe.
`tests/test_api.py` fails until a new use
case is in one of the tables of `tests/_api_server.py`.

Build and test one use case, from the repository root:

```sh
cmake -B build -DOPTIMARU_USE_CASES=<use case> && cmake --build build -j
ctest --test-dir build

OPTIMARU_USE_CASES=<use case> uv sync      # builds only that extension, in place
uv run pytest -q tests/<use case>
```

## Starting from an existing solution

Every use case can start its search from a solution you already have instead of
constructing one. Pass what a previous solve returned, as the result model or as
its JSON:

```python
from optimaru.vehicle_routing.models import solve_request, with_initial_solution

first = solve_request(request)
better = solve_request(with_initial_solution(request, first))
```

The contract is the same everywhere:

- A complete solution skips construction: the search starts exactly from it.
- A partial solution keeps what it gives, and only what it leaves out is constructed.
  Quadratic assignment is the exception: its search only swaps, so it refuses a
  partial assignment.
- A solve's result is accepted back, even a hard-infeasible one. The exceptions are
  pickup-delivery, which refuses a route with a broken pickup and dropoff pair, and
  school timetabling, which refuses a course placed twice at one time.
- Entities are matched by id, never by position. Unknown ids and out-of-range values
  raise `ValueError`.
- `with_initial_solution` returns a new problem and leaves its input untouched.
- Pinned parts are problem facts. Most use cases keep the problem's value and
  ignore what the solution says. Employee scheduling, food packaging,
  pickup-delivery, max-cut and school timetabling raise `ValueError` when the
  solution contradicts them.
- A seed is used once: a result edited and solved again starts from construction
  unless you pass it through `with_initial_solution` again.

Each use case's README lists its exceptions. To stop right after the start, use a zero time limit
(`stop.time_limit_seconds = 0`, or `time_limit_seconds=0` where `solve()` takes
one); `stop.step_limit = 0` means no limit, not zero steps.

## Replanning with minimal disruption

When the problem changes after a plan went out (orders added, a vehicle or an
employee lost), solving again from scratch may move everything. Every use case
has the constraint `disruption_cost` (`DisruptionCost`) for this: it charges each
entity the reference plan placed that is now somewhere else. Pick it with the
plan that went out as its `reference`, next to the other constraints:

```python
from optimaru.vehicle_routing import disruption
from optimaru.vehicle_routing.constraints import DisruptionCost, get_constraints
from optimaru.vehicle_routing.models import solve_request

first = solve_request(request)
# ... the request changes: new visits, a vehicle less ...
picks = [*get_constraints(), DisruptionCost(reference=first, weight=500)]
again = solve_request(changed_request, constraints=picks)
disruption(changed_request, again, first)  # DisruptionReport(changed=3, by_unit={'truck-2': 3}, reordered=...)
```

- What counts is the same engine constraint everywhere
  ([`core/optimaru/score/constraint/disruption_cost.hpp`](../../core/optimaru/score/constraint/disruption_cost.hpp)).
  On an assignment (employees, bins, slots, ...) it is the entities whose value
  differs from the reference; on routes and sequences the elements on another
  list than in the reference, unassigned included. `predecessor_weight` (routes
  and sequences only, 0 by default) adds that much for each element whose
  predecessor changed (the element before it, or the list start), so a heavier
  `predecessor_weight` also keeps the order. The raw cost is per unit, at the
  unit the entity left, and it is incremental: a move is priced by what it
  changes.
- Entities the reference does not place (new ones, or ones it left unassigned)
  never count, so a grown problem is planned freely around the kept part.
- The reference is the plan in the use case's own model: what a solve returned,
  or its JSON, matched by id. Vehicle routing and employee scheduling read it
  leniently (`models.disruption_reference`): a vehicle, visit, worker or shift
  the new request no longer has drops out, and so does a shift the new request
  pins to another worker. Elsewhere it is read like `with_initial_solution`, so
  a reference naming an entity the new problem no longer has, or contradicting
  one of its pins, is refused with `ValueError`: drop those from it first. With a compiled problem passed to `solve()`, give
  the reference as the engine reads it: `models.disruption_reference(problem, plan)`
  of a model use case makes it (a request use case's `solve_request` does it
  itself). On routes, a plan's unassigned pool holds nothing to keep.
- It is soft with weight 1 and in no default set. Its weight trades changes
  against the rest of the soft score: one changed entity costs `weight` soft
  units; `level=` moves it to another level like any constraint.
  `constraint_info()` lists it last, with `default_enabled` false; a
  `DisruptionCost()` without a reference is refused.
- `disruption(...)` in every use case reports how far a plan moved from a
  reference: `changed` (what the constraint counts), `by_unit` (by the unit the
  entities left) and, on routes and sequences, `reordered` (elements whose
  predecessor changed).
- On the API the reference travels inside the pick, as the plan's JSON.

## Recommend and explain placements

Two read-only questions every use case answers about a solution, solved or partial,
without solving it again. Like `constraint_costs`, they score locally, on the default
constraints or on `constraints=` picks, change nothing and are never sent to the
optimaru API:

```python
from optimaru import vehicle_routing as vrp

vrp.solve(plan)                                     # or any plan you hold
rows = vrp.recommend_placements(plan, "C7", top=3)  # where could visit C7 go?
rows[0]   # {"list": "V2", "positions": [4], "score": <Score ...>,
          #  "score_change": (0, 0, -312),
          #  "constraints": [{"name": "travel_time_cost", "label": "", "level": "soft",
          #                   "before": 8471, "after": 8783, "change": 312}]}
report = vrp.explain_placements(plan)               # what does each visit cost?
```

- `recommend_placements(solution, target, top=5, constraints=None)` scores every place
  of one element or entity, named by its id (`target`), and returns the best `top`,
  best first. A sequence-shaped use case places an element at every position of every
  list (`"list"`, the list's id, and `"positions"`); an assignment-shaped one tries every
  value (`"value"`). A placed target is taken out first, so its own place is among the
  rows at a change of zero.
- `explain_placements(solution, constraints=None)` returns `{"score", "change",
  "placed", "unplaced", "skipped"}`. A placed row is the solution with that element
  taken out (`"change": "unassign"`, sequence shape: moved to the unassigned pool where
  the use case has one, otherwise out of every list) or with that entity moved to its
  best other value (`"change": "reassign"`, assignment shape; the value is
  `"alternative"`). Placed rows are ranked best change first, so the first rows are the
  elements or entities the score gains most from taking out or moving. An unplaced row
  carries its best place (`"best"`) and `"blocked_by"`: the constraints whose total gets
  worse there, hard first, then medium, then soft, the largest first within a level:
  why it is unassigned. `"skipped"` lists the ids not analysed alone, with the reason
  (a pinned entity, a grouped visit).
- Every row carries `"score"` (the use case's `Score`), `"score_change"` (that score
  minus the current one, level by level, most important first) and `"constraints"`:
  each constraint whose weighted total changes, keyed as `constraint_costs()` keys it,
  with `"before"`, `"after"` and `"change"` in units of its level (positive =
  penalizing; the medium fold is not applied).
- Ties keep the scan order (list by list and position by position, or value by
  value); nothing is random. A `target` that matches no id raises `ValueError`.

Recommending is a full scan: one score per place (sequence shape: through the
objective's move preview where it has one), and the constraint totals only for the
`top` rows kept. Explaining scores every placed element taken out, or every value of
every entity, and one full scan per unplaced element. On a solved random vehicle routing
plan of 200 visits and 16 vehicles a recommendation took 0.2 ms (median over 30 visits,
1.9 ms at most) and explaining the whole plan 4 ms; on 1,000 visits and 83 vehicles,
2.9 ms (8.7 ms at most) and 38 ms (Apple M4 Max, one thread on its efficiency cores,
0.14.0).

Where the use cases differ:

| Use case | What is placed (`target`) | Where (`"list"` / `"value"`) |
|---|---|---|
| assembly line balancing | task id | station index |
| bed allocation | stay id | bed id, or `None` (no bed); a stay with no bed is listed as unplaced |
| bin packing | item id | bin number |
| box sizing | parcel id | box id |
| conference scheduling | talk code | (timeslot id, room id) |
| container loading | item id | container id; a position in its loading order, which the decoder turns into the item's place, as in a solve |
| employee scheduling | shift id | employee name (a worker id in the request) |
| facility location | consumer id | facility id |
| flight crew scheduling | flight assignment id | employee id |
| food packaging | job id | line id; positions count after the line's pinned jobs; the unassigned jobs are the pool |
| knapsack | item id | `True` (selected) or `False`; an unselected item is listed as unplaced |
| maintenance scheduling | job id | (crew id, start date) |
| max-cut | vertex id | side, 0 or 1 |
| meeting scheduling | meeting assignment id | (time grain id, room id) |
| order picking | pick task id | trolley id |
| pickup and delivery | request id | vehicle id; `"positions"` holds the pickup's and the dropoff's, which go into one vehicle together, the pickup first, and are taken out together |
| project job scheduling | allocation id | (execution mode id, delay), each pair once; the decoder schedules from it, as in a solve |
| quadratic assignment | facility id | location id |
| school timetabling | lesson id | (day, period) |
| semiconductor scheduling | (refused) | its decision values are decode priorities, not places, and its score reads the assignments as given: both functions raise `NotImplementedError` |
| sports league scheduling | match id | round index |
| task assigning | task id | employee id; a task in no list is unassigned |
| tournament scheduling | team assignment id | team name |
| vehicle routing | visit id | vehicle id; the unassigned visits are the pool; reload stops are skipped |

A visit (vehicle routing) or a request (pickup and delivery) in a group of several is
refused with `ValueError` by `recommend_placements` and listed under `"skipped"` by
`explain_placements`: its group moves together, and the score of moving one member
alone answers no question anyone asks. An entity the use case pins (employee
scheduling, school timetabling, meeting, conference, flight crew, tournament and
maintenance scheduling, max-cut, project job scheduling's source and sink jobs) is
skipped by `explain_placements` and still answered by `recommend_placements`, which
says what each value would score, not what a solve may do. A reload stop (vehicle
routing) is skipped and refused too: it is placed by the solver around the visits, not
asked for.

Both functions read and briefly edit the solution object they are given, then put it
back: do not use that object from another thread while one runs.

The packages that also take their pydantic model in `calculate_score` (assembly line
balancing, knapsack, max-cut, quadratic assignment, semiconductor scheduling) take it
here too. Vehicle routing and employee scheduling also answer on a request, in JSON
values (scores as strings), on the solution the request holds
(`with_initial_solution` writes one in):

```python
from optimaru.vehicle_routing.models import recommend_request, explain_request, with_initial_solution

seeded = with_initial_solution(request, solution)
recommend_request(seeded, "C7", top=3)    # employee_scheduling: recommend_request(seeded, "Shift 3")
explain_request(seeded)
```

In the other request-based use cases, pass the compiled problem to
`recommend_placements` and `explain_placements`: `models.to_plan()`
(pickup and delivery), `models.to_solution()` (order picking) and `convert_problem(...).table`
(school timetabling).

## Extending a use case

[`docs/extending.md`](../extending.md) is the step-by-step guide: adding a move
(a `MoveOperator` registered in the use case's `solver.cpp`, or the engine's ready-made
Kempe chain move for values that conflict pairwise), a ruin operator,
changing the construction, and adding a hard or soft cost (a component under
`score/constraint/`, the assembly, the full recompute, the Python spec, tests and
docs). Each use case has `extending.md` next to its guide: one new constraint taken
through that use case's own files in six steps, from a pick in Python to a
constraint every solve scores by default, with the steps per second measured on the way.

A move of your own also works in the installed package, in every use case, with nothing of optimaru built
again: [Moves of your own in C++](../move-libraries.md) shows how, and lists what a move changes in each
use case.

## How the extensions are built

[`setup.py`](../../setup.py) builds one extension per use case (and one for the modeling layer, below)
(`optimaru.<use case>._core`, for every subpackage with a `_core.pyi`) from
`optimaru/<use case>/cpp/bindings.cpp` and every `.cpp` under `cpp/<ns>/`
(not `cpp/main.cpp`, the demo), the same sources as the core library in its `CMakeLists.txt`. `uv sync` installs the package in editable mode and
builds the extensions in place, next to the Python files. `OPTIMARU_USE_CASES`
(comma-separated) limits the build to some use cases. uv rebuilds when a
`.cpp` / `.hpp` under `optimaru/`, `setup.py`, `pyproject.toml` or
`OPTIMARU_USE_CASES` changes; `uv sync --reinstall-package optimaru` forces it.
The generic modeling layer, `optimaru/modeling/` ([its guide](../modeling.md)), is not a
use case and has no `_core.pyi`: `setup.py` builds its one extension,
`optimaru.modeling._engine`, from `optimaru/modeling/cpp/bindings.cpp` with every use case,
or when `OPTIMARU_USE_CASES` names `modeling`. The C++ that `optimaru.modeling` writes for a
model's functions is compiled on the user's machine, against `cost_runtime.hpp` there.
