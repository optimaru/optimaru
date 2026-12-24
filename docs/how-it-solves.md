# How a solve runs, in the code

Each use case builds an initial solution and searches for improvements one move at a time.
An acceptor decides which moves to keep. If the search stalls, the solver can perturb the
current solution to explore a different part of the search space. The loop runs until a
stop condition is met. The steps below match the [flowchart on optimaru.com](https://optimaru.com/en/solutions/engine/)
and link to the code, settings and extension points for each step.

![The engine's loop, step by step: construction; then, until a stop condition holds, a stall check with perturbation, the step's move drawn from the move table, its incremental score, the acceptor and a new best](assets/how-it-solves-light.png)

The image above comes from the optimaru.com flowchart. When a step changes there, replace the two
screenshots in `docs/assets/`, `how-it-solves-light.png` and `how-it-solves-dark.png`.

The loop itself is `Solver::run` in
[`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp). It delegates moves to plugins. The folders under `core/optimaru/` follow the steps below
one to one: [`construct/`](../core/optimaru/construct/), [`solution/`](../core/optimaru/solution/),
[`stop/`](../core/optimaru/stop/), [`perturbation/`](../core/optimaru/perturbation/),
[`move/`](../core/optimaru/move/) (the move table and what it draws: built-in strategies, the
use case's own moves, small moves, and the adaptive selection), [`score/`](../core/optimaru/score/)
and [`accept/`](../core/optimaru/accept/). A use case registers its own operators
and acceptors through the same interfaces the built-in ones use.
Use the numbered `// How it solves` comments to find step 1 in `Solver::solve` and
steps 2–9 in `Solver::run`.

Paths are relative to the repository root. Settings are named as Python reads
them (`config.<group>.<name>`, see `optimaru/_config.py`); the C++ `Settings` in
[`core/optimaru/settings.hpp`](../core/optimaru/settings.hpp) has the same groups apart
from `cost`, which a use case reads itself (`stop` is of type `Limits` there).

| Step | Where | To add one |
| --- | --- | --- |
| [1. Construction](#1-construction) | `construct/construction.hpp` | [Construction instead of search](extending.md#construction-instead-of-search) |
| [2. Current and best](#2-current-and-best) | `solver.hpp`, `solution/snapshot.hpp` | |
| [3. Stop condition](#3-stop-condition) | `stop/stop_condition.hpp` | `Solver::add_stop_criterion` |
| [4. Search stalled?](#4-search-stalled) | `solver.hpp`, `accept/history_stages.hpp` | |
| [5. Perturbation](#5-perturbation) | `perturbation/`, `move/strategies/ruin_recreate/` (`ruin/`, `recreate/`), `select/` | [A ruin instead of a move](extending.md#a-ruin-instead-of-a-move) |
| [6. Move choice](#6-move-choice) | `move/move_table.hpp`; `move/strategies/`, `move/custom/`, `move/small/` and `select/` | a strategy or a move-mix move: an engine change; a use-case move: [Adding a move](extending.md#adding-a-move) |
| [7. Incremental score](#7-incremental-score) | `solution/editor.hpp`, `score/` (`score/calculation/`, `score/constraint/`) | [Adding a cost](extending.md#adding-a-cost) |
| [8. Acceptor](#8-acceptor) | `accept/` | `Solver::set_acceptor_factory`, or an engine change |
| [9. New best](#9-new-best) | `solver.hpp` | |

All paths in the table are under `core/optimaru/`. A use case adds moves, ruins
and costs in its own files, `optimaru/<uc>/cpp/<ns>/`, and never edits these.

## Before the loop

### 1. Construction

Construction preserves placements from a supplied solution and fills in the rest.
For the assignment shape, it picks the best value for each entity. For the sequence shape,
cheapest insertion finds the best list and position for each element. Both stop at the
solve's time limit or a stop request and place the rest without a scan: the unassigned
list where the use case has one, else the ends of the lists in turn, or the first value.
Such a start can break hard constraints, and the search has no time left to repair it:
give a solve the time its construction needs. A time limit of 0 asks for the
construction only, which then runs to the end.

- Code: `Construction<Solution>::run` in
  [`core/optimaru/construct/construction.hpp`](../core/optimaru/construct/construction.hpp),
  called by `Solver::solve` before `Solver::run`; each heuristic has its own file in the
  same folder: `first_fit.hpp` (assignment) and `cheapest_insertion.hpp` (sequence).
- Settings: `config.construction`: `portfolio` and `portfolio_seconds` in every use
  case (below), and the use case's own where it has them, such as
  `first_fit_decreasing`. In C++, `ConstructionSettings::difficulty` orders the
  entities (first fit decreasing).
- To change it for one use case: a difficulty order, or a construction of the use
  case's own registered with `Solver::set_construction`
  ([Construction instead of search](extending.md#construction-instead-of-search)).
- To try several: constructions registered for the solution type
  (`ConstructionExtension`), which `config.construction.portfolio` spreads over the
  starts (`"rotate"`) or runs all of, keeping the best (`"best"`)
  ([Constructions of your own](extending.md#constructions-of-your-own)).

### 2. Current and best

The current solution `s` and the best one `s_best` both start from the
construction's. The best is kept as a snapshot apart from the solution the search
works on, so a step that makes things worse never loses it, and it is put back
when the solve ends.

- Code: the start of `Solver::run` in
  [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp), and `SolutionSnapshot` in
  [`core/optimaru/solution/snapshot.hpp`](../core/optimaru/solution/snapshot.hpp).
- Settings: The solver calls `config.run.on_new_best` whenever it finds a new best solution.

## Each step, until a stop condition holds

### 3. Stop condition

At the start of each step, the solver checks the configured stop conditions, which can
include time or step limits, time or steps since the last improvement, and a target score. The first condition met ends the
solve. The time limit counts from the call: the Python `solve()` and `solve_request()`
note when they were called, so reading the problem and the construction are inside it
(`Limits::started_at`; a C++ caller sets it, or the limit counts from the engine's
`solve()`). The limits on time since the last improvement count from the start of the
search. Long-running strategies check the same conditions between batches of evaluations, so
one move cannot run far past the time limit.

- Code: `StopCondition::should_stop` in
  [`core/optimaru/stop/stop_condition.hpp`](../core/optimaru/stop/stop_condition.hpp),
  which assembles the criteria of `config.stop`, one file each in the same folder:
  `max_runtime.hpp`, `no_improvement_time.hpp`, `max_steps.hpp`,
  `no_improvement_steps.hpp`, `target_score.hpp`, `stop_requested.hpp` (all read the
  `StopState` of `stop_state.hpp`); the throttle long moves use is in
  [`stop/stop_throttle.hpp`](../core/optimaru/stop/stop_throttle.hpp).
- Settings: `config.stop` (`time_limit_seconds`, `step_limit`,
  `unimproved_time_limit_seconds`, `unimproved_step_limit`, `target_score`).
- A stop rule of a use case's own: a `StopCriterion` (`stop/stop_criterion.hpp`)
  registered with `Solver::add_stop_criterion`, asked after the built-in ones. The
  factory makes one per solve and per start of a multi-start run, so it is called
  concurrently there.

### 4. Search stalled?

The search has stalled when no new best has come for as many steps as it usually
takes between new bests (eight times their moving average), and at least for the
configured trigger. Each perturbation doubles the wait, up to 4096 times the trigger. A new best
resets it, so the wait grows only while perturbations find no improvement. Where late acceptance
runs in stages with growing history, a stall can start the next stage.

- Code: the `patience` and `stalled` lines of `Solver::run` in
  [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp), and `HistoryStages`
  in [`core/optimaru/accept/history_stages.hpp`](../core/optimaru/accept/history_stages.hpp).
- Settings: `config.perturbation` (`enabled`, `unimproved_steps`). The stages are
  `AcceptanceSettings::history_growth` in C++, which a use case sets in its
  solver where it measured that they pay (facility location and quadratic
  assignment, for two).

<a id="5-ruin-and-recreate-kick"></a>

### 5. Perturbation

Perturbation removes and reinserts part of the current solution so the search can explore
alternatives. An adaptive selector picks a removal operator, which removes 10 to 30% by default.
Regret-k insertion (k = 3 by default) places the item that would lose the most by waiting first.
With `regret_k` below 2, the engine uses cheapest insertion. A short hill climb with the move mix
follows. The result becomes the current solution even if it scores worse. The score helps the
selector choose removal operators in future perturbations.

- Code: `StagnationKick::apply` in
  [`core/optimaru/perturbation/stagnation_kick.hpp`](../core/optimaru/perturbation/stagnation_kick.hpp);
  how many it ruins (shared with the strategies of step 6 that ruin) in
  [`count.hpp`](../core/optimaru/move/strategies/ruin_recreate/ruin/count.hpp);
  the ruin operators and their selection in
  [`pool.hpp`](../core/optimaru/move/strategies/ruin_recreate/ruin/pool.hpp) (random,
  related, worst, and for sequences SISR and route ruins, one file each beside it);
  the rebuild in [`move/strategies/ruin_recreate/recreate/repair.hpp`](../core/optimaru/move/strategies/ruin_recreate/recreate/repair.hpp);
  the selection schemes in [`core/optimaru/select/`](../core/optimaru/select/).
- Settings: `config.perturbation` (`enabled`, `unimproved_steps`, `min_ruin_fraction`,
  `max_ruin_fraction`, `max_ruin_count`, `polish_steps`) and `config.ruin_recreate`
  (`selection_type`, `rewards`, the ruin switches, `regret_k`, ...).
- To add a ruin for one use case: a `RuinOperator` registered with
  `add_ruin_operator()`; it joins the built-in ones in the same pool
  ([A ruin instead of a move](extending.md#a-ruin-instead-of-a-move)).
- To add a repair: a `RepairOperator` registered with `add_repair_operator()`; it joins the
  greedy repair in a pool of its own ([`move/strategies/ruin_recreate/recreate/repair_pool.hpp`](../core/optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp)),
  drawn beside the ruin in every ruin and recreate
  ([A repair of your own](extending.md#a-repair-of-your-own)).
- To pair one ruin with one repair outside the pools: `add_ruin_recreate_move()` registers
  the two as one move of the table (step 6), sized by a count or a mean
  ([A ruin and a repair as one move](extending.md#a-ruin-and-a-repair-as-one-move)).

### 6. Move choice

One draw from the move table picks what the step moves with. Every entry has a
share of all steps:

| Entry | Share of steps | What the step does |
| --- | --- | --- |
| each built-in strategy | its weight, `config.strategies.*_weight` | searches a large neighbourhood in one move |
| each of the use case's own moves | its part of `config.custom_moves.share` | one move written for this problem; one that finds nothing hands the step to a small move |
| each small move (change, swap, relocate, 2-opt, ...) | its `config.moves` weight's part of every step left | one ordinary small move |

Every move is an entry of its own: no entry stands for a group that is drawn from
a second time. The strategies come first: each takes its weight. Of the steps
they leave, the use case's moves take `config.custom_moves.share`, less one part
that stays with the small moves: with `n` moves of equal weight each has
`share × 1 / (n + 1)` of those steps, and a use case can give a move another
weight where it registers it. The small moves divide what is left by their
`config.moves` weights. `share = 1` means every step the strategies do not take
(with the one part kept back). A table with nothing to choose between draws no
random number. A share or weight that is not a finite number is refused before the solve
starts.

The caller's [move libraries](move-libraries.md) come before all of these: their moves take
`config.custom_moves.library_share` of all steps (0.1 by default), and every other entry keeps its share
of the rest. Without a library nothing is set aside.

The shares are fixed for the whole solve by default. A use case can let them
follow what each move finds: with `MoveSelectionSettings::adaptation` above 1,
an entry's share is scaled by its gain per unit of work compared with the
table's mean, by a factor held between `1 / adaptation` and `adaptation`, and the
scaled shares are then brought back to a sum of 1.
The work is counted (writes, scores and previews), not timed, so a seeded solve
still repeats. Vehicle routing sets 2; elsewhere the measurements were level or
behind (the header of `MoveSelectionSettings` in `settings.hpp` has the figures,
and that of `StrategySettings` those of an earlier adaptive weight for the
strategies).

- Code: step 6 of `Solver::run` in [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp)
  and `MoveTable` in
  [`core/optimaru/move/move_table.hpp`](../core/optimaru/move/move_table.hpp).
- Settings: the shares above, and `config.acceptance.later_stage_custom_move_share`,
  which scales the use case's share once staged late acceptance has started over.

#### Built-in strategies

Route elimination, ejection chain and iterated local search (these three on
sequences only), descent, and ruin and recreate as an ordinary move, which the
acceptor judges like any other.

- Code: `BuiltinStrategies`, which puts them in the move table, in
  [`core/optimaru/move/strategies/strategies.hpp`](../core/optimaru/move/strategies/strategies.hpp);
  the strategies in [`core/optimaru/move/strategies/`](../core/optimaru/move/strategies/)
  (`descent.hpp`, `ejection_chain.hpp`, `iterated_local_search.hpp` with the
  descent it runs in `granular_local_search.hpp`, `route_elimination.hpp`) and
  [`move/strategies/ruin_recreate/ruin_recreate_move.hpp`](../core/optimaru/move/strategies/ruin_recreate/ruin_recreate_move.hpp).
- Settings: `config.strategies` (`*_weight` turns one on, the rest tune it).
- A new built-in strategy is a `MoveOperator` in `move/strategies/` and a line in
  `BuiltinStrategies`: an engine change (see
  [Changing the engine](../CONTRIBUTING.md#changing-the-engine)).

#### Use-case moves

Moves a use case adds for its own problem, each an entry of the table with its
part of the use case's share.

- Code: `Solver::add_move_operator` in [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp);
  the interface, `MoveOperator`, in
  [`core/optimaru/move/custom/operators.hpp`](../core/optimaru/move/custom/operators.hpp).
  A use case's own moves are in `optimaru/<uc>/cpp/<ns>/move/custom/`, registered in
  its `registerMoves()` in `solver.cpp`. The engine's one ready-made move of this kind,
  the Kempe chain of the assignment shape
  ([`kempe_chain.hpp`](../core/optimaru/move/small/kempe_chain.hpp)), is drawn only where
  a use case registers it ([A Kempe chain move](extending.md#a-kempe-chain-move)).
  `Solver::add_ruin_recreate_move` makes one of these from a ruin and a repair, with no move
  class (`PairedRuinRecreateMove`, in
  [`paired_ruin_recreate_move.hpp`](../core/optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp),
  beside the built-in destroy-repair move); it
  comes after the `add_move_operator` ones
  ([A ruin and a repair as one move](extending.md#a-ruin-and-a-repair-as-one-move)).
- Settings: `config.custom_moves` (`share`, and the use case's switches; `libraries` and
  `library_share` for moves that are loaded).
- To add one: [Adding a move](extending.md#adding-a-move). This is the most common
  contribution, and it never touches the engine. For a move of your own in an installed
  package, [Moves of your own in C++](move-libraries.md).

#### Small moves

The ordinary small moves, each an entry of the table by its relative weight (the
move mix, `config.moves`). Assignment shape: change
(another value for one entity) and swap. Sequence shape: relocate, swap, 2-opt,
Or-opt, 2-opt* (tail swap) and CROSS-exchange. What it moves is chosen by the
selection rules: nearby candidates first where a distance is configured, and the
use case's entity and value hints.

- Code: `MoveMixSampler` in
  [`core/optimaru/move/small/move_mix.hpp`](../core/optimaru/move/small/move_mix.hpp):
  `kinds` lists the moves for the table and `sample` makes the one the step drew, one file
  each in the same folder: `change.hpp`,
  `swap.hpp`, `relocate.hpp`, `element_swap.hpp`, `two_opt.hpp`, `or_opt.hpp`,
  `two_opt_star.hpp`, `cross_exchange.hpp` (what they draw with is in
  `move_draw.hpp`); the sequence moves' preview, apply and undo in
  [`list_move.hpp`](../core/optimaru/move/small/list_move.hpp).
- Settings: `config.moves` (the weights), `config.selection` (nearby, hints).
- Before writing a move, check whether reweighting these does the job
  ([First, check the built-in moves](extending.md#first-check-the-built-in-moves)).

### 7. Incremental score

The engine recomputes only the parts of the score that the move affects. For
many sequence moves, it uses cached objective data to compute the score
without applying the move (a preview). It applies the move only if the
acceptor approves it. When `config.run.full_assert` is set, the engine compares
every incremental score with a full recomputation.

- Code: `Editor` in [`core/optimaru/solution/editor.hpp`](../core/optimaru/solution/editor.hpp)
  (the only way a move changes the solution), the `Objective` contract in
  [`core/optimaru/score/calculation/objective.hpp`](../core/optimaru/score/calculation/objective.hpp), and
  `DecomposedObjective` in
  [`score/calculation/decomposed_objective.hpp`](../core/optimaru/score/calculation/decomposed_objective.hpp), with its
  per-unit and global constraints in `score/constraint/unit_constraint.hpp` and `score/constraint/global_constraint.hpp`;
  vehicle routing scores every solve with it, on its default constraint assembly.
  A use case's costs are in `optimaru/<uc>/cpp/<ns>/score/constraint/`.
- Settings: `config.cost` where the use case has it; the constraints themselves are
  picked and weighted per solve (`constraints=`).
- To add a cost: [Adding a cost](extending.md#adding-a-cost), and the worked
  example in each use case's `docs/use-cases/<slug>/extending.md`.

### 8. Acceptor

The acceptor decides whether the search moves to the candidate. Late acceptance by
default: a move is taken if it is no worse than the current solution or than the
one a fixed number of steps ago. The engine has seven rules: hill climbing, late
acceptance, entity tabu, simulated annealing, great deluge, step counting hill
climbing and record-to-record travel. A rejected move is undone (a previewed one
was never applied).

A late acceptance search can end on a descent: when the last part of the time or
of the steps begins, it goes back to its best solution and takes no worse one from
there. When that stalls, a kick follows as always, and the kicked solution descends
again. A search that the limit cuts off before it has converged then returns a
solution without improving moves left over.

- Code: one file per rule in
  [`core/optimaru/accept/`](../core/optimaru/accept/), the interface
  in `acceptor.hpp` and the factory, `make_acceptor`, in `acceptors.hpp`; the
  descent at the end in `closing_descent.hpp`.
- Settings: `config.acceptance` (`rule`, and each rule's own settings). The descent is
  `AcceptanceSettings::closing_descent` in C++, which a use case sets in its solver.
- A use case can set its own acceptor with `Solver::set_acceptor_factory`; a new
  built-in rule is a file there, a line in `acceptors.hpp`, a value of
  `AcceptanceRule` and a case in `make_acceptor`.

### 9. New best

If the current solution is better than the best, it becomes the best (the snapshot
is taken again) and the stall counters start over. Then the next step begins.

- Code: the end of the step in `Solver::run` in
  [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp).

## After the loop

The best snapshot is put back into the solution and its score returned. With
`config.run.parallel_solver_count` above 1, `Solver::solve_multistart` (in
[`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp)) runs that
many solves from different seeds on threads and keeps the best. A use case that
registers moves of its own on each start, and a solve on a caller's constraint picks
(in every use case but food packaging), goes through `solve_parallel_starts` in
[`core/optimaru/solver_config.hpp`](../core/optimaru/solver_config.hpp) instead, which
does the same around the use case's own solve.

## Where to extend

- Most extensions are a move (step 6) or a cost (step 7) for one use case:
  [`CONTRIBUTING.md`](../CONTRIBUTING.md) has the setup and the short recipes,
  [`extending.md`](extending.md) the full steps with real code.
- A move for your own problem needs no build of optimaru: [Moves of your own in C++](move-libraries.md).
- A change to steps 3 to 9 in the engine must keep every use case's seeded results
  and speed: see [Changing the engine](../CONTRIBUTING.md#changing-the-engine).
