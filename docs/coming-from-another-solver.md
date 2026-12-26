# Coming from another solver

This page maps the concepts of local-search constraint solvers and of MIP/CP modeling tools to
optimaru's names, and shows how to port a model and a constraint.

## The one big difference: models come built

optimaru ships 24 finished models, one per use case (vehicle routing, employee scheduling, bin packing,
...). Each has its data model, constraints, moves and tuned search settings, behind `solve(problem, ...)`.
So first find the use case that is your problem, then choose which of its constraints to keep:

```python
from optimaru import knapsack
from optimaru.knapsack.constraints import KnapsackCapacityCost, SelectedValueCost
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

problem = KnapsackProblemModel(capacity=8, items=[
    ItemModel(id="a", weight=4, value=10), ItemModel(id="b", weight=3, value=7), ItemModel(id="c", weight=5, value=12),
])
solved = knapsack.solve(problem, time_limit_seconds=1, constraints=[KnapsackCapacityCost(), SelectedValueCost()])
```

The [use-case overview](use-cases/README.md) lists the models. If none fits, write
[a model of your own in Python](modeling.md). C++ is only for [a new constraint](#porting-a-constraint-that-no-use-case-has)
or move in a use case.

## Concepts, mapped

**The model**

| You know it as | In optimaru |
| --- | --- |
| Decision variables | The use case's entities: a visit, a shift, a lesson, an item. You fill in the facts of its pydantic model (`optimaru.<use case>.models`), the solver fills in the decisions. |
| A variable's domain | Part of the use case. Limits per entity are facts on the model: forbidden assignments, required skills, availability. |
| List or route variables, successor models | Sequence-shaped use cases: each vehicle, trolley or line holds an ordered list. Arrival times and loads follow from the order and are computed for you. |
| Hard and soft constraints, weighted objective terms | Constraints with a level (`"hard"`, `"medium"`, `"soft"`) and a weight. `constraint_info()` lists the defaults; a pick such as `TravelTimeCost(weight=10)` changes them for one solve. |
| A lexicographic score, a big M | Hard before soft: hard 0 means no hard constraint is broken. Higher is better, and rewards can make soft positive. Medium, where a use case has it, is folded into one of the two: into soft at a large fixed weight (10^9 per unassigned visit in vehicle routing and pickup and delivery, so a larger soft total outweighs it), or into hard (task assigning). |
| Squared penalties, thresholds, fairness | The settings every constraint takes: `weight`, `level`, `exponent`, `offset` and `clip` ([how they work](use-cases/README.md#constraints-names-and-knobs)). A constraint may be picked several times, and the picks add up. |
| Pinned or fixed variables | Facts on the model. Most assignment-shaped use cases never move a pinned entity. `pinned_stops` in pickup and delivery and `fixed_assignments` in quadratic assignment are hard constraints instead, which a solve keeps unless it cannot. Each guide names its fields. |
| Warm start, repairing a plan | `with_initial_solution(problem, solution)` ([Starting from an existing solution](use-cases/README.md#starting-from-an-existing-solution)). What the solution leaves out is constructed; quadratic assignment needs a complete one. |
| A model file format | JSON of the pydantic models: `model_validate_json(text)` in, `model_dump(mode="json")` out. |

**The search**

| You know it as | In optimaru |
| --- | --- |
| Construction heuristic | Runs once before the search: first fit for assignments, cheapest insertion for sequences. Some use cases offer more in the `construction` settings, such as `construction.first_fit_decreasing`. |
| Moves and their selection | One relative weight per move: `moves` (change, swap, 2-opt, ...), `strategies` (descent, ejection chains, iterated local search, ruin and recreate) and `custom_moves`. `selection` sets the neighbour lists. |
| Acceptance rule (late acceptance, tabu, simulated annealing, ...) | `acceptance.rule`, [where the use case offers the choice](use-cases/README.md#choosing-the-acceptance-rule). |
| Large neighbourhood search | `perturbation`, a kick when the search stalls, and `ruin_recreate`, how it is done. |
| Stop criteria | `stop`: `time_limit_seconds`, `unimproved_time_limit_seconds`, `step_limit`, `unimproved_step_limit`, `target_score`. The first one reached ends the solve. `stop_at_first_feasible=True` stops at hard 0. |
| Random seed | `random_seed`. A solve repeats with the same seed and a step limit that is reached well before the time limit (with a target score, also with one start only). Processor architectures can differ in the last bit. |
| Several workers | `parallel_solver_count=N`: N independent starts with their own seeds, the best one wins. |
| Optimality gap, lower bounds | None: this is a local search and proves nothing. [`benchmarks/`](../benchmarks/README.md) compares it with best-known solutions and exact models. |

**The score**

| You know it as | In optimaru |
| --- | --- |
| Incremental scoring | Built in. A constraint is written per unit (a vehicle, an employee, a slot), and only the units a move changed are scored again. |
| Checking it against a full recalculation | `full_assert=True` on a solve (`ScoreChecks::Full` in C++) compares every step's score and raises on a difference. |
| Explaining a score | `constraint_costs(solution, constraints)` gives the raw cost of each constraint on every unit. `constraints.score(costs, picks)` prices them with other weights without solving. |

[How a solve runs](how-it-solves.md) shows where each setting acts.

## Porting a model, step by step

1. **Find the use case.** Match the decisions, not the industry: "which vehicle visits which customer
   in which order" is vehicle routing, whether the vehicles carry parcels or technicians.
2. **Map your data** onto its model, in Python or JSON. Decided parts go into the pinning fields, an
   existing plan into `with_initial_solution`.
3. **Map your constraints.** Find the constraint that scores each rule (`constraint_info()` and the
   guide's table) and set its level and weight. A strict rule becomes hard, a weighted term keeps its
   weight. A pick list replaces the default set, so list every constraint that should count.
4. **Compare on your own instances.** Score your existing solution with
   `constraints.score(constraint_costs(problem, picks), picks)`. `calculate_score` uses the default set
   in most use cases. Then solve and compare, once with `full_assert=True` and a short limit.
5. **Tune.** First the time limit, then the acceptance rule and the move weights.

## Porting a constraint that no use case has

A new constraint is a C++ component in the use case it belongs to. The engine does not change.

| Your rule | In optimaru |
| --- | --- |
| A sum over groups: "per employee, the night shifts above three" | A `UnitConstraint` whose unit is the group, picked with `offset=3` |
| A rule over pairs in one group: two lessons of one class at the same time | A `UnitConstraint` on that group |
| A rule over the whole plan: a total budget, a balance between all vehicles | A `GlobalConstraint` |

1. [Extending, step by step](extending-step-by-step.md) takes one constraint from a plain function,
   `cost()`, to an incremental `delta_cost()`, and checks each step.
2. [Extending a use case](extending.md#adding-a-cost) says which files a constraint needs in the
   package.
3. `docs/use-cases/<slug>/extending.md` does the same steps in each use case's own code, for example
   [knapsack's](use-cases/knapsack/extending.md).

If your old model relied on a move of its own, such as swapping two whole days, first try the built-in
moves and strategies with other weights. Otherwise write a `MoveOperator`:
[in the use case](extending.md#adding-a-move), or
[in one C++ file](move-libraries.md) loaded into the installed package.

Ask about a port in [GitHub Discussions](https://github.com/optimaru/optimaru/discussions).
