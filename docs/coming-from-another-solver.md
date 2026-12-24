# Coming from another solver

This page is for people who already model problems with a local-search constraint solver
or with a mathematical-programming or constraint-programming modeling tool, and want to
know where those ideas live in optimaru. It maps the general concepts to optimaru's names, says
where optimaru works differently, and shows how to bring a constraint of your own into a use case.

## The one big difference: models come built

A general-purpose solver gives you a modeling language and leaves the model to you. optimaru ships
24 finished models instead, one per use case (vehicle routing, employee scheduling, school
timetabling, bin packing, ...), each with its data model, its constraints, its moves and tuned
search settings, behind the same two calls: `solve(problem, ...)` and `solve_request(request)`.
The [use-case overview](use-cases/README.md) lists them.

So the first question is not "how do I write my model" but "which use case is my problem, and which
of its constraints do I keep". Most models ported from elsewhere end as a use case plus a
constraint selection: reweighted, moved between levels, some left out. Writing C++ is the last
step, for a rule no use case has yet, and it adds to an existing use case rather than starting
from nothing.

## Concepts, mapped

| You know it as | In optimaru |
| --- | --- |
| Decision objects (the things the solver changes) and their variables | The use case's entities: a visit, a shift, a lesson, an item. Its pydantic models (`optimaru.<use case>.models`) and compiled classes hold them; you fill in the facts, the solver fills in the decisions. |
| A variable's domain (the values it may take) | Part of the use case's model. An assignment-shaped use case gives each entity one value out of a range (`Shape::Assignment` in `SolutionTraits`, -1 = unassigned); per-entity limits are facts on the model (forbidden assignments, required skills, availability), enforced by the use case's constraints or by its moves. |
| Ordered-list or route variables, successor (next-element) models | Sequence-shaped use cases (`Shape::Sequence`): each list (a vehicle, a trolley, a line) holds an ordered list of elements. Arrival times and loads that follow from the order are computed by the use case, not declared as variables. |
| Hard and soft constraints, weighted objective terms | Constraints with a level and a weight. Every constraint is a component with a default level (`"hard"`, `"medium"` or `"soft"`) and weight; `constraint_info()` lists them. A pick (`TravelTimeCost(weight=10)`) changes them for one solve. |
| A lexicographic or multi-level score (feasibility first, then cost) | Hard and soft, compared in that order: hard 0 means no hard constraint is broken. A use case with a third level, medium, folds it into those two in its own way: into soft at a large fixed weight per unit (10^9 per unassigned visit in vehicle routing and pickup and delivery, so soft totals or rewards beyond that size can outweigh it), or into hard (task assigning, where a broken medium constraint keeps hard below 0). The score is a penalty, so higher is better and 0 is perfect on a level (rewards can make soft positive). |
| Penalty shapes: linear, squared, thresholds, fairness | The five knobs every constraint takes: `weight`, `level`, `exponent`, `offset` and `clip`. With `clip=True` a raw cost `x` costs `sign(x) * max(0, abs(x) - offset) ** exponent`, with `clip=False` the literal `(x - offset) ** exponent`; per unit for a unit constraint, on the one total for a global one. A constraint may be picked several times with different knobs, and the picks add up. |
| Incremental scoring (only what a move touched is re-scored) | Built in. A constraint is written per unit (a vehicle, an employee, a slot) as a `UnitConstraint`, and the engine re-costs only the units a move changed; `delta_cost()` makes it cheaper still. A constraint that spans units is a `GlobalConstraint`. |
| Checking the incremental score against a full recalculation | `full_assert=True` on a solve (`run.full_assert`), `ScoreChecks::Full` in C++: every step's score is compared with a full recompute, and a difference raises. |
| Explaining a score: which constraint costs what | `constraint_costs(solution, constraints)`: per pick, its raw cost on every unit and its knobs; `constraints.score(costs, picks)` re-prices them in Python without solving again. |
| Pinning, fixing variables, frozen parts of a plan | Problem facts in each use case's model, enforced one of two ways. Most assignment-shaped use cases never move a pinned entity (`is_pinned` in `SolutionTraits`): a pinned shift or job, a fixed partition in max-cut. Others score a pin as a hard constraint, which a solve keeps unless it cannot: `pinned_stops` on a pickup-and-delivery vehicle, `fixed_assignments` in quadratic assignment. Each use case's guide names its fields and which way they hold. |
| Warm start, a given starting solution, repairing an existing plan | `with_initial_solution(problem, solution)` (`problem` is the request in vehicle routing, pickup and delivery, order picking, employee scheduling and school timetabling): the next solve starts from that solution instead of constructing one. A complete solution is the exact start; a partial one keeps what it gives and constructs the rest (quadratic assignment needs a complete one, and a few use cases refuse a solution that contradicts their pins). See [Starting from an existing solution](use-cases/README.md#starting-from-an-existing-solution). |
| Construction heuristic (first fit, cheapest insertion) | Construction, run once before the search. Its heuristic follows the solution's shape: first fit for assignment, cheapest insertion for sequences. Where a use case offers more, its `construction` settings choose (`construction.first_fit_decreasing`, or a construction of the use case's own). |
| Local-search moves (change, swap, 2-opt, ...) and their selection | One move table with an entry per move: the small moves (`moves` settings: one relative weight per built-in move), the use case's own moves (`custom_moves`) and the built-in strategies (`strategies`: descent, ejection chains, iterated local search, ruin and recreate), with neighbour lists (`selection`) for what a move picks. [How a solve runs](how-it-solves.md) shows where each is drawn. |
| Acceptance rule (late acceptance, tabu, simulated annealing, ...) | `acceptance.rule` and its parameters, where the use case offers the choice ([Choosing the acceptance rule](use-cases/README.md#choosing-the-acceptance-rule)). |
| Large neighbourhood search, ruin and recreate | `perturbation` (a kick when the search stalls) and `ruin_recreate` (the ruin operators, regret insertion and their adaptive selection). |
| Stop criteria: time limit, unimproved time, step limit, target score | The `stop` group: `time_limit_seconds`, `unimproved_time_limit_seconds`, `step_limit`, `unimproved_step_limit`, `target_score`; the first one reached ends the solve. `stop_at_first_feasible=True` stops at hard 0. |
| Random seed, reproducible runs | `random_seed` (`run.random_seed`). The same seed and a step limit repeat a solve when the time limit is generous enough for the steps (where late acceptance runs in stages, the stages follow whichever of the two budgets is further along) and, with a target such as `stop_at_first_feasible`, with one start. The random draws are the same on every platform; floating-point arithmetic can still differ in the last bit between processor architectures. |
| Multithreading, several workers | `parallel_solver_count=N`: N independent starts with their own seeds, the best one wins; they share no information while they run, and a start that reaches a target stops the others. A solve with a `constraints=` selection runs one start, except in vehicle routing and pickup and delivery. |
| Optimality gap, lower bounds, proof of optimality | None: this is a local search, and it proves nothing. Quality is measured against best-known solutions and exact reference models in [`benchmarks/`](../benchmarks/README.md). |
| A modeling file format, JSON input | Each use case's pydantic models: `model_validate_json(text)` (or `model_validate(dict)`) in, `model_dump(mode="json")` out, and `solve_request` for the request use cases. |

A few things work differently on purpose:

- **No global model to compose.** Constraints do not see each other; each scores its own units.
  Two constraints that overlap simply both cost.
- **The big weight is built in.** Where a use case has a medium level (unassigned visits in
  vehicle routing, for instance), "serve as many as possible, then drive as little as possible" is
  already its default: you do not choose the large weight yourself, though its size still bounds
  what a soft total or a reward can outweigh.
- **Settings are grouped.** `SolverConfig` settings live in groups (`config.stop.time_limit_seconds`,
  `config.acceptance.rule`); a request's `solver_parameters` take the same groups as JSON.

## Porting a model, step by step

1. **Find the use case.** Match the decisions, not the industry: "which vehicle visits which
   customer in which order" is vehicle routing whether the vehicles carry parcels or technicians.
   Read its guide (`docs/use-cases/<slug>/README.md`): its model, its constraints table and what
   each parameter needs.
2. **Map your data onto its model.** Build the problem in Python, or from JSON with `model_validate_json`.
   Pinned or already-decided parts go in as the model's pinning fields; an existing plan goes in
   through `with_initial_solution`.
3. **Map your constraints onto its constraints.** For each rule of yours, find the constraint that
   scores it (`constraint_info()`, and the guide's table), and set its level and weight to match
   your model. A rule that was a soft term with a weight keeps that weight; a rule that was a
   strict constraint becomes hard. Leave out what you did not have, keeping in mind that a pick
   list replaces the default set.
4. **Compare on your own instances.** Score your existing solution with the same picks:
   `constraint_costs(problem, picks)` on the problem holding that solution, then
   `constraints.score(costs, picks)` (`calculate_score` uses the default set in most use cases).
   Then solve and compare; `full_assert=True` on a short solve checks the scoring along the way.
5. **Tune the budget, then the search.** Set the time limit you can afford; then, if needed, the
   acceptance rule, the move weights or the use case's own moves.

## Porting a constraint that no use case has

A rule optimaru does not have becomes a new constraint component in the use case it belongs to. It
does not touch the engine, and it is written the way the engine scores: per unit, re-costed only
when a move touches that unit.

- Start with [Extending, step by step](extending-step-by-step.md): one small program takes a
  constraint from one plain function of one unit (`UnitConstraint::cost()`, already correct and
  already incremental) to `delta_cost()` (the cost of one member joining or leaving) and to a
  constraint across units (`GlobalConstraint`), checking each step with `ScoreChecks::Full`.
- Then [Extending a use case](extending.md#adding-a-cost): the component in
  `optimaru/<use case>/cpp/<ns>/score/constraint/`, its line in the default assembly, its Python spec in
  a file of its own in `_constraints/`, listed by `constraints.py`, its tests and docs.
- Every use case has a worked example of the same steps in its own code,
  `docs/use-cases/<slug>/extending.md` ([knapsack's](use-cases/knapsack/extending.md), for one).

A rule written in another tool as a sum over groups ("per employee, count the night shifts above
three") usually becomes one `UnitConstraint` whose unit is the group (the employee), with
`offset=3` as the threshold instead of code. A rule over pairs of decisions in the same unit
(two lessons of one class at the same time) is a unit constraint on that unit; a rule over the
whole plan (a total budget, a balance between all vehicles) is a `GlobalConstraint`.

A move your old model relied on (swapping two whole days, moving a block of jobs) is a
`MoveOperator` with `apply()` and `undo_last()` ([Adding a move](extending.md#adding-a-move)).
Check first whether the built-in moves and strategies already reach it with other weights. It can stay
outside the package: [Moves of your own in C++](move-libraries.md) loads it into an installed optimaru.

Questions about a port are welcome in
[GitHub Discussions](https://github.com/optimaru/optimaru/discussions).
