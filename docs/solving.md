# One way to solve

Every use case has `optimaru.<use case>.solve`. It takes the problem and, as keywords, the settings:

```python
solved = uc.solve(
    problem,
    time_limit_seconds=5.0,        # every argument below is optional
    random_seed=42,
    parallel_solver_count=1,       # independent starts; the best is returned
    stop_at_first_feasible=False,  # stop as soon as hard 0 is reached
    full_assert=False,             # check every incremental score (slow; for debugging)
    on_new_best=None,              # called with (step, score) on every new best
    config=None,                   # a SolverConfig; the keywords above override a copy of it
    constraints=None,              # constraint picks; None = the default set
)
```

**What it takes and returns**

| You pass | You get |
| --- | --- |
| a pydantic model from `optimaru.<use case>.models` | a new, solved model with `score_hard`, `score_soft` and further levels if the use case has them. Yours is not changed |
| the problem model of vehicle routing, pickup and delivery, order picking, employee scheduling or school timetabling | the response model of that use case (`RouteSolution`, ...). `on_new_best` is refused here |
| a compiled problem (`optimaru.<use case>.<Problem>`) | the same object, solved in place, with its score in `score` |

**Time.** `time_limit_seconds` counts from the call. Reading the problem and building the first solution are inside it. If the limit comes before the first solution is complete, the rest is placed without a search, so give a large problem enough time ([How it solves](how-it-solves.md#1-construction)).

**Parallel starts.** Start *i* uses `random_seed + i`. `on_new_best` reports the first start only, so the result can be better than the last score it saw. A start that reaches a target (`stop_at_first_feasible`, `stop.target_score`) stops the others. Which one gets there first depends on the threads, so with a target and several starts the same seed can give different solutions.

**Ids.** Every id in a list must be unique (for a conference talk the `code`, for an employee or a tournament team the `name`). Two shifts with one id raise `ValueError`.

**JSON in, JSON out.** `solve_request` is the same solve for a pydantic request, `optimaru.<use case>.models.<Name>Request`:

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

In 19 use cases it returns a new, solved model, as `solve` does. The other five have requests and responses of their own:

| Use case | Request | Response | What differs |
| --- | --- | --- | --- |
| employee scheduling | `ScheduleRequest` | `ScheduleSolution` | search options in `settings` |
| order picking | `OrderPickingRequest` | `OrderPickingResponse` | `trolleys` and `orders` in the request itself, no `model_input` |
| pickup and delivery | `PdpRequest` | `PdpSolution` | |
| school timetabling | `TimetableRequest` | `TimetableResultModel` | also `mode`, `weights` and `initial_solution` |
| vehicle routing | `RoutePlanRequest` | `RouteSolution` | |

`Solver(config).solve(problem)` and `solve_with_constraints(problem, picks)` run the engine directly on a compiled problem.

## Choosing the acceptance rule

Four use cases let you choose the rule by which the search accepts moves: vehicle routing, pickup and delivery, quadratic assignment (default late acceptance) and semiconductor scheduling (default simulated annealing). Keep the default unless you have measured a better one. The settings are in `SolverConfig.acceptance`:

| `rule` | Its settings | Default |
|---|---|---|
| `LATE_ACCEPTANCE` | `late_acceptance_size` | 0 = automatic |
| `HILL_CLIMBING` | none | |
| `ENTITY_TABU` | `entity_tabu_size`: steps a moved entity stays tabu | 7 |
| `SIMULATED_ANNEALING` | `simulated_annealing_starting_temperature` (hard, soft), cooling to 0 over the solve | (0, 0) = automatic: hard 0, soft = `simulated_annealing_temperature_fraction` (0.01) of the start's soft score, at least 1 |
| `GREAT_DELUGE` | `great_deluge_water_level_step` (hard, soft): how much the bar rises per step, from the start's score | (0, 0) = never rises, so give it a step that fits your instance |
| `STEP_COUNTING_HILL_CLIMBING` | `step_counting_hill_climbing_size`: the bar is reset to the current score every this many steps | 400 |
| `RECORD_TO_RECORD_TRAVEL` | `record_to_record_start_gap`, `record_to_record_end_gap`: the accepted gap below the best score, as a fraction of the start's soft score | 0.02, shrinking to 0.0 |

- Vehicle routing and pickup and delivery have a medium level, which counts 10^9 per unit in the search. An amount you give yourself (a temperature, a water level step) is on that scale. The automatic temperature leaves the medium level out.
- Give the temperature yourself when your picks can make the soft score positive or larger than one medium unit.

## The descent at the end

In 17 of the 24 use cases, the last tenth of the time (or step) limit starts again from the best solution and takes only moves that make nothing worse. This polishes a search that had no time to converge.

It is not done in vehicle routing, pickup and delivery, employee scheduling, school timetabling, bin packing, box sizing and semiconductor scheduling, in a later [stage](#late-acceptance-in-stages), or when you set `acceptance.rule` or `acceptance.late_acceptance_size` yourself.

## Late acceptance in stages

A short late acceptance history converges fast; a long one finds more and needs longer. In bed allocation, facility location, food packaging, knapsack, maintenance scheduling, max-cut, quadratic assignment, sports league scheduling and tournament scheduling the search uses both: when a stage has converged and the perturbations find nothing better for four times the length of the next stage, it starts over with the history doubled, as long as the next stage fits in the limit. The best solution is kept throughout.

- `acceptance.late_acceptance_size` is the history of the first stage. It stops growing at 2^20 entries (16 MB per start).
- An `unimproved_*` limit shorter than a stage ends the solve inside that stage.
- A solve that starts from a solution you give does not run in stages.
- With a time limit, the stage a solve reaches depends on the clock. For a repeatable solve use a step limit and a generous time limit.

## Starting from an existing solution

Every use case can start its search from a solution you already have. Pass what a previous solve returned, as the result model or as its JSON:

```python
from optimaru.vehicle_routing.models import solve_request, with_initial_solution

first = solve_request(request)
better = solve_request(with_initial_solution(request, first))
```

- A complete solution is the exact start of the search.
- A partial solution keeps what it gives, and only the rest is constructed. Quadratic assignment refuses a partial assignment.
- The result of a solve is accepted back even if it breaks hard rules. Two exceptions: pickup and delivery refuses a route with a broken pickup and dropoff pair, and school timetabling a course placed twice at one time.
- Entities are matched by id. Unknown ids and out-of-range values raise `ValueError`.
- `with_initial_solution` returns a new problem. To go on from its result, pass that through `with_initial_solution` again: `solve(result)` alone starts from scratch in some use cases, such as max-cut and knapsack.
- Pinned parts keep the problem's value, whatever the solution says. Employee scheduling, food packaging, pickup and delivery, max-cut and school timetabling raise `ValueError` when the solution contradicts them.

To get the start back without a search, use a time limit of 0. A step limit of 0 means no limit.

## Replanning with minimal disruption

When the problem changes after a plan went out, solving again from scratch may move everything. Pick `disruption_cost` with the old plan as its `reference`: it charges every entity that is now somewhere else.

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

- **Weight.** One changed entity costs `weight` soft units. The default is soft, weight 1; `level=` moves it. It is in no default set.
- **What counts.** On an assignment, an entity whose value differs from the reference. On routes and sequences, an element that is on another list, or unassigned. `predecessor_weight` (routes and sequences, default 0) also charges an element whose predecessor changed, which keeps the order.
- **New entities** are free: what the reference does not place never counts.
- **The reference** is a plan in the use case's own model, or its JSON, matched by id. Vehicle routing and employee scheduling drop what the new request no longer has. Elsewhere a reference that names a missing entity or contradicts a pin raises `ValueError`, so remove those first.
- **A compiled problem** needs `models.disruption_reference(problem, plan)` as the reference.
- `disruption(...)` reports `changed`, `by_unit` (by the unit the entities left) and, on routes and sequences, `reordered`.

The C++ is one component for all use cases: [`disruption_cost.hpp`](../core/optimaru/score/constraint/disruption_cost.hpp).
