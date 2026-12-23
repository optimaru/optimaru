# Modeling your own problem in Python

Each use case under `optimaru/` has a model written in C++. `optimaru.modeling` lets you
describe a problem that none of them covers without writing C++: you declare the
decisions, write each constraint as a Python function, and the engine solves it with the
same construction, move mix, search strategies, ruin & recreate, acceptors, limits and
score levels as the use cases. A model can also carry scenarios (sampled data), and a
constraint can then be scored by its expected value, a quantile, its CVaR or its worst
case over them.

The price is speed: a constraint is a Python call. [Performance](#performance) has the
numbers, and when a model has to run faster, [Extending a use case](extending.md) is the
way to write its constraints in C++.

```python
from optimaru import modeling as om

weights, values, capacity = [4, 3, 5, 2], [10, 7, 12, 3], 8
model = om.AssignmentModel(entities=4, values=2)  # item -> 0 (left out) or 1 (packed)

@model.constraint(level="hard")
def capacity_cost(value, items):  # one unit: a value, and the items that have it
    return max(0, sum(weights[i] for i in items) - capacity) if value == 1 else 0

@model.constraint(level="soft")
def value_cost(value, items):  # a negative cost is a reward
    return -sum(values[i] for i in items) if value == 1 else 0

solution = om.solve(model, time_limit_seconds=1, random_seed=0)
print(solution.values, solution.score)  # [0, 1, 1, 0] 0hard/0medium/19soft
```

## Decisions

A model has one of the engine's two shapes of decision (`SolutionTraits` in
`core/optimaru/solution/solution_traits.hpp`):

| Model | The decision | A unit | Moves |
|---|---|---|---|
| `AssignmentModel(entities, values)` | every entity takes one value of `range(values)`: a shift, a machine, a bin | a value, and the entities that have it (in no particular order) | change, swap |
| `ListModel(lists, elements)` | every element goes, in order, into one of the lists: a route, a machine's sequence | a list, and its elements in order | relocate, swap, 2-opt, or-opt, tail swap |

Entities, values, lists and elements are numbered from 0; keep your data in lists or
arrays indexed the same way and read it from the constraint functions. One model has
one shape: a problem that needs both (say, a machine per job and an order on each
machine) is a list model (the lists are the machines), and a problem that mixes two
independent decisions is not covered yet.

Options both models take:

- `allow_unassigned=True`: an entity may have no value, an element may stay out of
  every list. What is left out costs `unassigned_penalties[i]` (1 each by default) times
  `unassigned_weight` (1) on `unassigned_level` (`"medium"`), under the name
  `unassigned`. The construction and the search choose to leave something out when
  that costs less than placing it.
- `distance=f(a, b)`: how far apart two entities or elements are. With it, the moves
  pick partners near each other (`config.selection.nearby_size`, `nearby_probability`)
  and the related ruin takes near ones together. It is asked `n * (n - 1)` times, once
  per solve.
- `scenarios=[...]`: the scenarios a scenario constraint is evaluated on
  ([Uncertainty](#uncertainty)).

An `AssignmentModel` also takes `pinned=[...]`: those entities keep the value the initial
solution gives them.

## Constraints

`model.constraint(...)` adds one, as a decorator or called with the function:

```python
@model.constraint(level="hard", weight=1.0)              # scope="unit", the default
def capacity(vehicle, visits): ...

model.constraint(lambda values: ..., name="balance", scope="global", level="soft")
```

| Scope | The function | When the engine calls it |
|---|---|---|
| `"unit"` | `fn(unit, members) -> cost`: one value and its entities, or one list and its elements | for the units a move touched (one or two), and once per unit when a solve starts |
| `"global"` | `fn(solution) -> cost`: the value of every entity (None = unassigned), or every list | after every change: for what does not split per unit, such as a balance between units |

The engine keeps a unit constraint's cost per unit and re-asks only the units a move
changed (the decomposed objective of `core/optimaru/score/calculation/decomposed_objective.hpp`), so
its cost per step does not grow with the size of the problem. Write a constraint per
unit whenever it can be written that way.

A cost is a finite number. Positive is a penalty, negative a reward: a reward may be
soft or medium, never hard (a hard cost is a violation, so a negative one would cancel
another; the engine raises ValueError). The score is three levels, higher is better and
compared hard first: each level is minus the weighted costs on it, `weight` in units of
the level. A hard cost is rounded up to a whole number (a violation of 0.3 counts as 1,
so a solution with any violation is never reported feasible) and a hard weight is a whole
number; medium and soft stay floats.
During the search medium is folded into soft as `medium * 10**9 + soft`, as in vehicle
routing, so one medium unit outweighs any soft total below 10^9.

A constraint function reads only its arguments and your data: no state of its own
between calls. The engine calls it on candidate units before a move is applied (to
preview the move), in any order.

## Uncertainty

A model can carry scenarios: any Python objects, one per sampled outcome of the data
(travel times, demands, durations). A constraint with a `risk` is evaluated once per
scenario, with the scenario as its last argument, the costs summed over the units per
scenario, and the per-scenario totals turned into one cost by the risk measure:

| Measure | Cost of the totals t1..tS (every scenario equally likely) |
|---|---|
| `om.expected()` | the mean |
| `om.quantile(a)` | the value at risk: `sorted(t)[ceil(a * S) - 1]`, the smallest total with at least a share `a` of the scenarios at or below it |
| `om.cvar(a)` | the conditional value at risk, the mean of the worst `1 - a` share: `VaR + sum(max(0, t - VaR)) / ((1 - a) * S)` (Rockafellar and Uryasev), so a scenario on the boundary counts in part; `cvar(0)` is the mean |
| `om.worst_case()` | the largest total |

The measure applies to the whole solution's total per scenario, not to each unit: a
quantile or a CVaR of a sum is not the sum of the units' quantiles. The engine still
keeps the costs per unit and scenario, so a move re-evaluates only the units it touched
(once per scenario each) and then the measure over S totals.

A routing problem with random travel times, scored by the CVaR of its lateness:

```python
import math, random
from optimaru import modeling as om

rng = random.Random(0)
points = [(rng.uniform(-10, 10), rng.uniform(-10, 10)) for _ in range(30)]
due = [rng.uniform(10, 40) for _ in points]
# 50 scenarios: each leg takes its distance times a random slowdown.
scenarios = [[rng.lognormvariate(0, 0.3) for _ in points] for _ in range(50)]

model = om.ListModel(lists=4, elements=len(points), scenarios=scenarios,
                     distance=lambda a, b: math.dist(points[a], points[b]))

@model.constraint(level="soft", weight=0.1)
def travel(vehicle, stops):
    route = [(0, 0), *(points[s] for s in stops), (0, 0)]
    return sum(math.dist(a, b) for a, b in zip(route, route[1:]))

@model.constraint(level="soft", risk=om.cvar(0.9))
def lateness(vehicle, stops, slowdown):
    clock, here, late = 0.0, (0, 0), 0.0
    for s in stops:
        clock += math.dist(here, points[s]) * slowdown[s]
        here = points[s]
        late += max(0.0, clock - due[s])
    return late

solution = om.solve(model, time_limit_seconds=10, random_seed=0)
```

With `batch=True` the function takes no scenario and returns one cost per scenario, in
the model's order: one call instead of S, which pays off when the scenarios fit in a
numpy array. A global constraint takes a risk too: `fn(solution, scenario)`.
`om.risk_value(risk, totals)` computes a measure in Python, as the engine does.

## Solving and scoring

The entry points are those of every use case ([One way to solve](use-cases/README.md#one-way-to-solve)):

- `om.solve(model, *, time_limit_seconds, random_seed, parallel_solver_count,
  stop_at_first_feasible, full_assert, on_new_best, config, initial_solution)` returns a
  `Solution`: `values` (an assignment model: one per entity, None = unassigned) or `lists`
  (a list model), `unassigned`, and `score`, an `om.Score(hard, medium, soft)`.
  `on_new_best(step, score)` gets that `Score` too. `initial_solution` is a warm start: a
  `Solution`, the values (None = left to the construction) or the lists (an element in
  none is left to the construction).
- `om.calculate_score(model, solution)` scores a `Solution`, values or lists.
- `om.constraint_costs(model, solution)` says what every constraint costs, by name:
  `level`, `weight`, `global`, the raw `costs` (one per unit for a unit constraint) and the
  weighted `total`.
- `om.SolverConfig` has the engine's settings by group (`config.stop`, `config.moves`,
  `config.strategies`, `config.acceptance`, `config.perturbation`, ...). The defaults: a
  30 s budget, late acceptance, the ruin & recreate kick on; the descent
  (`strategies.descent_weight`), and for list models the iterated local search
  (`strategies.iterated_local_search_weight`), are off and worth trying. A draw of the
  iterated local search previews up to `strategies.iterated_local_search_max_evaluations`
  moves (20,000 here, against the use cases' 5,000,000): with Python costs one draw takes
  tens of milliseconds, so give it a small weight.

Two differences from the use cases, both because the constraints are Python functions:

- a model solves single-start, on the calling thread (the functions run one at a time):
  `parallel_solver_count` above 1 is refused;
- a model solves on this machine only. With an API key set (`optimaru.use_api`,
  `OPTIMARU_API_KEY`), `solve` refuses it with ValueError instead of solving here without
  notice: `optimaru.use_local()` turns the API off.

Ctrl-C stops a solve (the engine checks every 256 steps), and an exception raised in a
constraint function ends the solve and reaches the caller as it is.

## Two use cases, rebuilt

`tests/modeling/test_parity.py` writes two built-in use cases as models and checks that
they score the same on the same solutions: a knapsack (`optimaru.knapsack`, capacity and
value) as an assignment model, and a capacitated vehicle routing problem
(`optimaru.vehicle_routing`, capacity and driving time) as a list model. The notebook
[`examples/modeling.ipynb`](https://github.com/optimaru/optimaru/blob/main/examples/modeling.ipynb)
walks through both and the stochastic routing above.

## Performance

The engine's work per step is the same as for a use case; what differs is the cost of
the constraints. Steps per second on an Apple M4 Max, the same instance and step limit
for the built-in use case and its model from `tests/modeling/test_parity.py`:

| 100,000 steps, one seed | built-in | generic model | ratio |
|---|---:|---:|---:|
| knapsack, 200 items: the generic move mix, the use case's own moves and strategies off | 1,085,000 steps/s | 11,000 steps/s | about 100x |
| CVRP, 100 visits, 10 vehicles: the same | 930,000 steps/s | 34,000 steps/s | about 27x |
| knapsack, each with its defaults | 416,000 steps/s | 3,400 steps/s | |
| CVRP, each with its defaults | 485 steps/s | 26,000 steps/s | |

Measured on 2026-12-03 on the efficiency cores (`taskpolicy -b`) of a shared machine, so
read the ratios, not the figures. A knapsack unit holds about a hundred items, so each
call sums a hundred numbers in Python, and the ruin & recreate kicks re-cost many units at
once: the longer the run, the more of them. The built-in vehicle routing spends its default
steps on its strategies (ejection chains, the iterated local search), each step doing far
more work than a move, which is why it makes fewer steps than the generic model and still
finds better routes (12,890 s of driving against 13,872 s here).

The tiers, fastest first:

1. a use case's C++ constraint (with an incremental `delta_cost` where it has one):
   [Extending a use case](extending.md) and [Extending, step by step](extending-step-by-step.md);
2. a unit constraint here: a Python call per touched unit, so a few per step;
3. a scenario constraint: S calls per touched unit (one with `batch=True`);
4. a global constraint: a call over the whole solution after every change.

Keep the functions cheap: precompute what they read into lists indexed by entity or
element, and avoid building objects per call.

## Not yet

- A model has one shape: assignment or lists, not both.
- Every entity has the same values. Forbid a value for an entity with a hard constraint.
- No incremental (`delta`) form for Python constraints, no moves in Python (in C++:
  [Moves of your own in C++](move-libraries.md)), no parallel starts, no API solving.
- Scenarios are equally likely.
