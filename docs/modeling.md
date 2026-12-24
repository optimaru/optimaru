# Modeling your own problem in Python

Each use case under `optimaru/` has a model written in C++. `optimaru.modeling` lets you
describe a problem that none of them covers without writing C++: you declare the
decisions, write each constraint as a Python function, and the engine solves it with the
same construction, move mix, search strategies, ruin & recreate, acceptors, limits and
score levels as the use cases. A model can also carry scenarios (sampled data), and a
constraint can then be scored by its expected value, a quantile, its CVaR or its worst
case over them.

Where there is a C++ compiler the functions are [compiled](#functions-that-are-compiled) when the
model is solved, without a change to them; the others run in Python, many times slower
([Performance](#performance)), and can be [written in C++](#a-cost-in-c) one by one.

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
  stop_at_first_feasible, full_assert, on_new_best, config, initial_solution, compile)` returns a
  `Solution`: `values` (an assignment model: one per entity, None = unassigned) or `lists`
  (a list model), `unassigned`, and `score`, an `om.Score(hard, medium, soft)`.
  `on_new_best(step, score)` gets that `Score` too; with several parallel starts it is called
  from another thread than the one that called `solve`. `initial_solution` is a warm start: a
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
  moves (20,000 here, against the use cases' 5,000,000): with costs in Python one draw takes
  tens of milliseconds, so give it a small weight there.

Two differences from the use cases, both because the constraints are Python functions:

- `parallel_solver_count` above 1 needs every constraint [compiled](#functions-that-are-compiled):
  in Python they run one at a time;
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

## Functions that are compiled

You write Python, and the search does not have to run it. Where there is a C++ compiler
(`xcode-select --install` on macOS, the distribution's `g++` or `clang` package on Linux),
`om.solve` translates the functions of a model to C++, compiles them and has the engine call
the copies. The functions stay as they are, and nothing has to be marked:

1. Whatever Python can work out beforehand, it does: `shifts[s].start.date()` is asked for every
   shift and kept in a table. Only the loops, the sums and the running variables become C++.
2. Each copy is compared with its function, on units and solutions of many sizes. A copy that
   answers anything else is not used.
3. Where Python would raise, or an int grows past 64 bits, the copy has no answer and the engine
   asks the Python function.
4. The solution that is found is compared once more, and its score is Python's if they differ.

`om.compile_report(model)` compiles a model without solving it and says how each function runs:

```python
print(om.compile_report(model))
# travel    compiled
# lateness  Python: `try` (routes.py, line 41)
```

The first solve of a model waits for the compiler, a fraction of a second to a second. What it
makes is kept in the user's cache directory (`$OPTIMARU_NATIVE_CACHE` names another), and a model
with other numbers of the same types finds it there.

`solve(compile=...)` decides:

| `compile=` | |
|---|---|
| `None` (default) | compiles when the solve is long enough to gain by it (0.3 s and 2,000 steps), and waits half of the time limit at most; what is not compiled runs in Python, with a warning at the line that stopped it |
| `True` | compiles everything, or raises ValueError with the reasons; the time limit begins when the copies are there |
| `False` | runs the functions in Python |

`native=False` on a constraint keeps that one in Python without a warning.
`parallel_solver_count` above 1 needs every constraint compiled, since Python functions run one
at a time: with `None` too, such a solve waits for the compiler as with `True`, and its time limit
begins when the copies are there. No solve waits longer than ten minutes for the compiler. Functions are not compiled on Windows, nor with the musl Linux wheels.

### What can be compiled

Loops, conditions, comprehensions, sorting, lists, sets, dicts, tuples, slices, generators,
functions that call other functions, `math`, `itertools`, `heapq`, `bisect`, `collections.Counter`
and `defaultdict`, and numpy arrays of float64, int64 and bool. The data can be anything: lists,
dicts, dates, enums, dataclasses, objects of your own classes with their methods.

A function stays in Python when it

- does more than answer (it appends to a list outside, counts its calls), or answers differently
  each time (`random`, the clock);
- has a `try`, `with`, `match`, `global` or `nonlocal`;
- hands a list of its own to a helper that changes it, or changes a `deque`;
- uses other numpy types (float32, int32, strings) or functions such as `einsum` and `percentile`,
  or changes an array that has a view.

The warning names the line. Often a small change is enough; otherwise write that one function in
C++, below.

Two things to know: a copy reads the data as it was when the solve began, and what
numpy computes with the instructions of the machine (`a @ b`, `np.linalg.norm`, `np.exp`, `np.log1p`)
may differ from numpy's in the last digits.

## A cost in C++

For a function that cannot be translated, or that you want to write yourself:

```cpp
// costs.cpp
OPTIMARU_COST(capacity, vehicle, visits, data) {
    double load = 0;
    for (int visit : visits) load += data.demand[visit];
    return std::max(0.0, load - data.capacity);
}
```

```python
costs = om.build_costs("costs.cpp", data={"demand": demand, "capacity": 40})

@model.constraint(level="hard", native=costs["capacity"])
def capacity(vehicle, visits):
    return max(0, sum(demand[v] for v in visits) - 40)
```

The Python function stays, as the reference: the copy is compared with it like a translated one,
and it is asked wherever the C++ has no answer. `OPTIMARU_SCENARIO_COST(name, unit, members,
scenario, data)` is the cost in one scenario, given by its number.

`data=` holds numbers, lists and arrays, copied when the library is built or loaded:

| Python | C++ |
|---|---|
| a bool, an int, a float | `bool`, `long long`, `double` |
| a list of numbers, an array | `data.demand[i]`, `.size()`, a range to loop over |
| a list of rows, of any lengths | `data.needs[i][k]`, `data.needs[i].size()` |
| an array with two dimensions | `data.minutes[a][b]`, `.size()`, `.cols()` |

- Whole numbers in the data become fractions one day. A `double` sum holds both; a `long long`
  that would drop a fraction does not compile. `/` of two whole numbers drops it, as C++ does.
- An index out of range is no crash: the cost has no answer and Python is asked. Python's `x[-1]`
  is `x.back()`. Where having no answer is usual, `return NAN`: a `throw` takes far longer.
- The code runs on several threads at once: no state between calls, and large arrays in a
  `std::vector`, since the stacks are small.
- `build_costs(..., output="costs.so")` copies the library to a file, and `om.load_costs("costs.so",
  data=...)` loads it with other data of the same types on a machine without a compiler.

**Another language** does as well: any that exports C functions. `load_costs` takes the library, and
`native=` also takes a ctypes function. The signatures and the layout of the data are in the
docstring of
[`optimaru/modeling/_cost_library.py`](https://github.com/optimaru/optimaru/blob/main/optimaru/modeling/_cost_library.py).
A global constraint and `native_distance=` take such a C function too.

## Performance

The engine's work per step is the same as for a use case; what differs is the cost of the
constraints. Steps per second on an Apple M1, one start, 500,000 steps with seed 0 of the models in
`tests/modeling/test_parity.py`, and of the built-in use case with its own moves and strategies off:

| | in Python | compiled | built-in |
|---|---:|---:|---:|
| knapsack, 200 items | 114,000 | 3,107,000 (27x) | 4,133,000 |
| CVRP, 100 visits, 10 vehicles | 180,000 | 2,591,000 (14x) | 4,737,000 |

Measured on 2026-12-24 as CPU time, the median of three runs, without the compiler's time. In
Python and compiled, the solves take the same steps and return the same score.

A use case is still ahead where it has moves and strategies made for its problem. A list model
whose functions are compiled has the speed for some of them, which are off by default because
they ask for thousands of costs at a time. On routing problems of 100 and 400 visits, these
settings of vehicle routing's brought such a model from 2 to 5% behind the built-in use case to
equal on the smaller and at most 2.3% behind on the larger:

```python
config = om.SolverConfig()
config.moves.relocate_weight, config.moves.list_swap_weight = 0.4, 0.2
config.moves.two_opt_weight, config.moves.or_opt_weight, config.moves.tail_swap_weight = 0.15, 0.15, 0.1
config.strategies.ruin_recreate_weight = 0.05
config.strategies.descent_weight = 0.03
config.strategies.iterated_local_search_weight = 0.05
config.strategies.iterated_local_search_max_evaluations = 5_000_000
config.selection.nearby_size, config.selection.nearby_probability = 25, 1.0  # with a distance
config.perturbation.enabled = False
config.acceptance.late_acceptance_size = 400
```

What makes a function cheap, compiled or not:

1. a unit constraint is asked for the units a move touched, a few per step;
2. a scenario constraint S times as often (in Python, `batch=True` makes that one call);
3. a global constraint reads the whole solution after every change.

In Python also precompute what a function reads into lists indexed by entity or element, and
avoid building objects per call. To put a constraint into the engine itself, with an incremental
`delta_cost`, see [Extending a use case](extending.md).

## Not yet

- A model has one shape: assignment or lists, not both.
- Every entity has the same values. Forbid a value for an entity with a hard constraint.
- No incremental (`delta`) form for Python constraints, no moves in Python (in C++:
  [Moves of your own in C++](move-libraries.md)), no API solving.
- Scenarios are equally likely.
