# Modeling your own problem in Python

`optimaru.modeling` solves a problem that no use case covers, without C++. You declare the decisions
and write each constraint as a Python function; the engine does the search.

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

solution = om.solve(model, time_limit_seconds=2, random_seed=0)
print(solution.values, solution.score)  # [0, 1, 1, 0] 0hard/0medium/19soft
```

With a C++ compiler on the machine the functions are [compiled](#functions-that-are-compiled).
Without one they run in Python, [many times slower](#performance). The notebook
[`examples/modeling.ipynb`](https://github.com/optimaru/optimaru/blob/main/examples/modeling.ipynb)
rebuilds a knapsack and a vehicle routing problem this way, and three others write a cost for a problem of
their own: [wedding seating](https://github.com/optimaru/optimaru/blob/main/examples/custom-seating.ipynb),
[a rota](https://github.com/optimaru/optimaru/blob/main/examples/custom-rota.ipynb) and
[deliveries that save fuel](https://github.com/optimaru/optimaru/blob/main/examples/custom-delivery-fuel.ipynb).

## Decisions

A model has one of two shapes:

| Model | The decision | A unit | Moves |
|---|---|---|---|
| `AssignmentModel(entities, values)` | every entity takes one value of `range(values)`: a shift, a machine, a bin | a value, and the entities that have it (in no particular order) | change, swap |
| `ListModel(lists, elements)` | every element goes, in order, into one of the lists: a route, a machine's sequence | a list, and its elements in order | relocate, swap, 2-opt, or-opt, tail swap |

Everything is numbered from 0: keep your data in lists indexed the same way.

| Option | Meaning |
|---|---|
| `allow_unassigned=True` | An entity may have no value, an element may stay out of every list. Each one costs `unassigned_penalties[i]` (1) times `unassigned_weight` (1) on `unassigned_level` (`"medium"`). |
| `distance=f(a, b)` | How far apart two entities or elements are. Moves then prefer near ones (`config.selection.nearby_size`, `nearby_probability`). Called `n * (n - 1)` times per solve. |
| `scenarios=[...]` | The scenarios of a constraint with a [risk](#uncertainty). |
| `pinned=[...]` | `AssignmentModel` only: these entities keep their value of the `initial_solution`, which must give them one. |

## Constraints

`model.constraint(...)` is a decorator, or is called with the function:

```python
@model.constraint(level="hard", weight=1)              # scope="unit", the default
def capacity(vehicle, visits): ...

model.constraint(lambda values: ..., name="balance", scope="global", level="soft")
```

| Scope | The function | When the engine calls it |
|---|---|---|
| `"unit"` | `fn(unit, members) -> cost` | for the one or two units a move touched |
| `"global"` | `fn(solution) -> cost`: the value of every entity (None = unassigned), or every list | after every change |

Prefer unit constraints: their cost per step does not grow with the problem.

- A cost is a finite number: positive is a penalty, negative a reward.
- The score has three levels, `hard`, `medium` and `soft` (the default). Each is minus its weighted
  costs, higher is better, and hard is compared first.
- A hard cost cannot be negative (`ValueError`). It is rounded up to a whole number, so 0.3 counts
  as 1. A hard weight is a whole number.
- One medium unit outweighs any soft total below 10^9: the search compares `medium * 10**9 + soft`.
- A function keeps no state between calls. The engine calls it in any order, also for moves it then
  rejects.

## Uncertainty

Give the model `scenarios`: any Python objects, one per sampled outcome (travel times, demands).
A constraint with a `risk` is called once per scenario, with the scenario as its last argument. The
costs are summed over the units per scenario, and the measure turns the S totals into one cost:

| Measure | Cost of the totals `t` (every scenario equally likely) |
|---|---|
| `om.expected()` | the mean |
| `om.quantile(a)` | the value at risk, `sorted(t)[ceil(a * S) - 1]`: at least a share `a` of the scenarios is at or below it |
| `om.cvar(a)` | the mean of the worst `1 - a` share: `VaR + sum(max(0, t - VaR)) / ((1 - a) * S)`; `cvar(0)` is the mean |
| `om.worst_case()` | the largest total |

Routing with random travel times, scored by the CVaR of its lateness:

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

- A global constraint takes a risk too: `fn(solution, scenario)`.
- With `batch=True` the function takes no scenario and returns one cost per scenario, in order: one
  call instead of S, for numpy. Such a function always runs in Python.
- `om.risk_value(risk, totals)` computes a measure in Python.

## Solving and scoring

- `om.solve(model, ...)` takes [the keywords of every use case](solving.md),
  [`compile`](#functions-that-are-compiled) and `initial_solution`. It returns a `Solution`:
  `values` or `lists`, `unassigned`, and `score`, an `om.Score(hard, medium, soft)`.
- `initial_solution` is a warm start: a `Solution`, the values or the lists. What it leaves out
  (None, or an element in no list) is constructed.
- `on_new_best(step, score)` reports the first start only, from another thread when there are several.
- `om.calculate_score(model, solution)` scores a `Solution`, values or lists.
- `om.constraint_costs(model, solution)` gives, per constraint name, the `level`, the `weight`, the
  raw `costs` and the weighted `total`.
- `om.SolverConfig` has the settings by group (`config.stop`, `config.moves`, ...). The defaults are
  30 s, late acceptance, and ruin and recreate when the search stalls.
- Two strategies are off and worth trying: `strategies.descent_weight` and, for lists,
  `strategies.iterated_local_search_weight`. Keep the second one small with costs in Python: a draw
  tries up to 20,000 moves (`strategies.iterated_local_search_max_evaluations`).

Limits:

- `parallel_solver_count` above 1 needs every constraint [compiled](#functions-that-are-compiled),
  otherwise `ValueError`.
- A model solves on this machine only. With an API key set, `solve` raises `ValueError`; call
  `optimaru.use_local()` first.
- Ctrl-C stops a solve. An exception in a constraint function ends it and reaches the caller.

## Functions that are compiled

`om.solve` translates the functions to C++ and has the engine call the compiled copies. You mark
nothing. It needs a compiler: `xcode-select --install` on macOS, the `g++` or `clang` package on
Linux, or your own in `$CXX`. On Windows and with the musl Linux wheels nothing is compiled.

The Python function stays the reference. A copy that gives another cost is not used, and the engine
asks the function wherever Python would raise or an int grows past 64 bits.

`om.compile_report(model)` compiles without solving and says how each function runs:

```python
print(om.compile_report(model))
# travel    compiled
# lateness  Python: `try` (routes.py, line 41)
```

The first solve of a model waits for the compiler, about a second. Later ones, also with other
numbers of the same types, find the result in the user's cache (`$OPTIMARU_NATIVE_CACHE` names
another directory).

| `compile=` | |
|---|---|
| `None` (default) | Compiles when the time limit is at least 0.3 s and any step limit at least 2,000. It waits for half of the time limit at most. What is not compiled by then runs in Python, with a warning. |
| `True` | Compiles everything, or raises `ValueError` with the reasons. The time limit begins once the copies are there. |
| `False` | Runs the functions in Python, except for copies given with [`native=`](#a-cost-in-c). |

With `parallel_solver_count` above 1, `None` waits as `True` does. No solve waits longer than ten
minutes. `native=False` on a constraint keeps that one in Python without a warning.

### What can be compiled

Ordinary Python: loops, comprehensions, generators, sorting, the built-in containers, calls of other
functions, `math`, `itertools`, `heapq`, `bisect`, `Counter`, `defaultdict`, and numpy arrays of
float64, int64 and bool. The data can be anything, also objects of your own classes.

A function stays in Python, with a warning that names the line, when it

- changes something outside itself, or answers differently each time (`random`, the clock);
- has a `try`, `with`, `match`, `global` or `nonlocal`;
- hands a list of its own to a helper that changes it, or makes a `deque` of its members;
- uses other numpy types (float32, int32, strings), calls such as `einsum` or `percentile` on its
  members, or changes an array that has a view;
- has no source file, because it was typed at a prompt or made by `exec`.

A copy reads the data as it was when the solve began. What numpy computes with the machine's
own instructions (`a @ b`, `np.linalg.norm`, `np.exp`, `np.log1p`) may differ in the last digits.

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

The Python function is still the reference. For a constraint with a risk, use
`OPTIMARU_SCENARIO_COST(name, unit, members, scenario, data)`; `scenario` is its number.

`data=` is copied when the library is built or loaded:

| Python | C++ |
|---|---|
| a bool, an int, a float | `bool`, `long long`, `double` |
| a list of numbers, an array | `data.demand[i]`, `.size()`, a range to loop over |
| a list of rows, of any lengths | `data.needs[i][k]`, `data.needs[i].size()` |
| an array with two dimensions | `data.minutes[a][b]`, `.size()`, `.cols()` |

- Sum in a `double`. A `long long` that would drop a fraction does not compile, and `/` of two whole
  numbers drops it, as C++ does.
- An index out of range has no answer, and Python is asked. Python's `x[-1]` is `x.back()`. Where
  having no answer is usual, `return NAN`: a `throw` is far slower.
- The code runs on several threads at once: keep no state between calls. Put large arrays in a
  `std::vector`, since the stacks are small.
- `build_costs(..., output="costs.so")` also writes the library to a file.
  `om.load_costs("costs.so", data=...)` loads it, with data of the same types, on a machine like
  this one without a compiler. Load only files you trust: loading runs their code.

Any language that exports C functions works too: `load_costs` takes its library, `native=` and a
model's `native_distance=` take a ctypes function. The signatures and the layout of the data are in
the docstring of
[`optimaru/modeling/_cost_library.py`](https://github.com/optimaru/optimaru/blob/main/optimaru/modeling/_cost_library.py).

## Performance

Steps per second on an Apple M1, one start, 500,000 steps, seed 0. The models are in
`tests/modeling/test_parity.py`; the built-in use cases ran without their own moves and strategies.

| | in Python | compiled | built-in |
|---|---:|---:|---:|
| knapsack, 200 items | 114,000 | 3,107,000 (27x) | 4,133,000 |
| CVRP, 100 visits, 10 vehicles | 180,000 | 2,591,000 (14x) | 4,737,000 |

Measured on 2026-12-24 as CPU time, the median of three runs, without the compiler's time.

To make a model fast, prefer unit constraints to global ones and use few scenarios (a function is
called once for each). In Python, also precompute what a function reads into lists.

A compiled list model is fast enough for strategies that are off by default. On routing problems of
100 and 400 visits, these settings brought one from 2 to 5% behind the built-in use case to equal on
the smaller and at most 2.3% behind on the larger:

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

To put a constraint into the engine itself, see [Extending a use case](extending.md).

## Not yet

- Both shapes in one model.
- Different values per entity: forbid a value with a hard constraint.
- Moves in Python: write them [in C++](move-libraries.md).
- An incremental (`delta`) form of a Python constraint.
