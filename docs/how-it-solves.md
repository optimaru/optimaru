# How a solve runs, in the code

The steps of a solve, each with its file, its settings and where to add to it. For anyone who tunes a solve or
extends one.

![The engine's loop, step by step: construction; then, until a stop condition holds, a stall check with perturbation, the step's move drawn from the move table, its incremental score, the acceptor and a new best](assets/how-it-solves-light.png)

The steps are those of the [flowchart on optimaru.com](https://optimaru.com/en/solutions/engine/). The loop is
`Solver::run` in [`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp); step 1 is in `Solver::solve`.
Comments there, `// How it solves, <n>`, mark each step.

| Step | Where, under `core/optimaru/` | To add one |
| --- | --- | --- |
| [1. Construction](#1-construction) | `construct/` | [Construction instead of search](adding-a-move.md#construction-instead-of-search) |
| [2. Current and best](#2-current-and-best) | `solution/snapshot.hpp` | |
| [3. Stop condition](#3-stop-condition) | `stop/` | [A stop rule of your own](adding-a-move.md#a-stop-rule-of-your-own) |
| [4. Search stalled?](#4-search-stalled) | `solver.hpp`, `accept/history_stages.hpp` | |
| [5. Perturbation](#5-perturbation) | `perturbation/`, `move/strategies/ruin_recreate/`, `select/` | [A ruin](adding-a-move.md#a-ruin-instead-of-a-move), [a repair](adding-a-move.md#a-repair-of-your-own), [both as one move](adding-a-move.md#a-ruin-and-a-repair-as-one-move) |
| [6. Move choice](#6-move-choice) | `move/` | [Adding a move](adding-a-move.md); in an installed package, [a move library](move-libraries.md) |
| [7. Incremental score](#7-incremental-score) | `solution/editor.hpp`, `score/` | [Adding a cost](adding-a-cost.md), and `docs/use-cases/<slug>/extending.md` |
| [8. Acceptor](#8-acceptor) | `accept/` | `Solver::set_acceptor_factory` |
| [9. New best](#9-new-best) | `solver.hpp` | |

A use case adds its parts in its own files, `optimaru/<uc>/cpp/<ns>/`, and never edits the engine's.

Settings have their Python names here, `config.<group>.<name>`. A use case has only those that apply to it:
`print(config)` lists them. The C++ `Settings` ([`core/optimaru/settings.hpp`](../core/optimaru/settings.hpp)) has the
same groups, without `cost` and with `move_selection`; some fields have other names.

## Before the loop

### 1. Construction

Construction keeps what is placed already and fills in the rest: each entity gets its best value (first fit), each
list element its best list and position (cheapest insertion).

At the time limit or a stop request, the rest is placed without a search: in the unassigned list where there is one,
else at the ends of the lists in turn, or at the first value. Such a start can break hard constraints with no time
left to repair it, so give a solve the time its construction needs. With a time limit of 0 only the
construction runs, to its end.

- Code: [`core/optimaru/construct/construction.hpp`](../core/optimaru/construct/construction.hpp), with
  `first_fit.hpp` and `cheapest_insertion.hpp` beside it.
- Settings: `config.construction`. With [constructions of your own](build-extensions.md#constructions-of-your-own),
  `portfolio` is `"rotate"` (each parallel start takes another one) or `"best"` (runs all, keeps the best). It is
  `"off"` by default.
- In C++, `ConstructionSettings::difficulty` orders the entities, and `Solver::set_construction` replaces the
  construction.

### 2. Current and best

Both start as the construction's solution. The best is a separate copy, so no later step can lose it.

- Code: `SolutionSnapshot` in [`core/optimaru/solution/snapshot.hpp`](../core/optimaru/solution/snapshot.hpp).
- Settings: `config.run.on_new_best`, a function called at every new best.

## Each step, until a stop condition holds

### 3. Stop condition

The first limit that is reached ends the solve:

| `config.stop` | Ends the solve | Counted from |
| --- | --- | --- |
| `time_limit_seconds` | after this time | the call of the Python `solve()` or `solve_request()`, so reading the problem and the construction count too. In C++, `Limits::started_at`, or the engine's `solve()` |
| `step_limit` | after this many steps | the first step |
| `unimproved_time_limit_seconds`, `unimproved_step_limit` | after this time, or this many steps, without a new best | the last new best. Before the first one, the time counts from the engine's `solve()`, construction included |
| `target_score` | when the best score reaches it | |

Long moves check the limits while they run, so one cannot go far past the time limit.

- Code: `StopCondition` in
  [`core/optimaru/stop/stop_condition.hpp`](../core/optimaru/stop/stop_condition.hpp), one file per rule beside it.
- In C++, `Solver::add_stop_criterion` adds a rule, asked after the built-in ones. Parallel starts call its
  factory concurrently.

### 4. Search stalled?

A run is what lies between two perturbations, and it is judged by itself, not by the best of the solve. It has
stalled when it has not beaten its own best for `config.perturbation.unimproved_steps` steps, and for eight times the
usual number of steps between two bests of a run (a moving average). Each perturbation doubles the first of the two, up
to eight times the setting or 1,000 steps per entity (in lists: per element), whichever is more. A new best of the solve
resets it.

Where a use case runs late acceptance in stages (`AcceptanceSettings::history_growth` in C++), a stall can start the
next stage, with a longer history, instead of a perturbation.

- Code: [`core/optimaru/perturbation/stall_watch.hpp`](../core/optimaru/perturbation/stall_watch.hpp) and
  [`core/optimaru/accept/history_stages.hpp`](../core/optimaru/accept/history_stages.hpp).

<a id="5-ruin-and-recreate-kick"></a>

### 5. Perturbation

A perturbation takes part of a solution out and puts it back another way. Half the time that is the current solution,
half the time the best one:

1. A ruin operator picks what to take out: by default 10 to 30 % of the solution, at most 60 entities or elements.
   On a small problem it can take out up to 6 whatever the share.
2. The repair puts it back. In lists this is regret-k insertion (k = 3 by default): what would lose the most by
   waiting goes first. With `regret_k` below 2 it is cheapest insertion.
3. A short hill climb with the small moves follows.

The result becomes the current solution even if it scores worse. Ruins that did well are drawn more often.

- Code: [`core/optimaru/perturbation/stagnation_kick.hpp`](../core/optimaru/perturbation/stagnation_kick.hpp); the
  ruins (random, related, worst, and for lists SISR and route) and the repair in
  [`move/strategies/ruin_recreate/`](../core/optimaru/move/strategies/ruin_recreate/); the ways to choose among
  them in [`select/`](../core/optimaru/select/).
- Settings: `config.perturbation` (`enabled`, when, how much, `polish_steps`) and `config.ruin_recreate` (which ruins,
  how they are chosen, `regret_k`).

### 6. Move choice

Each step draws one move from the move table. Every move is an entry of its own, with a share of the steps:

| Entry | Its share |
| --- | --- |
| each move of a [move library](move-libraries.md) you loaded | its part of `config.custom_moves.library_share` (0.1 by default) of all steps; the entries below keep their proportions in the rest |
| each built-in strategy | its weight, `config.strategies.*_weight`. Weights that add up to 1 or more leave no steps for the entries below |
| each of the use case's own moves | its part of `config.custom_moves.share` of the steps the strategies leave |
| each small move | the part its `config.moves` weight gives it of the steps left |

- The small moves keep one part of `custom_moves.share`: with `n` moves of equal weight, each gets
  `share / (n + 1)`.
- When a move of the use case or of a library finds nothing to do, a small move takes the step.
- A share or weight that is not a finite number is refused before the solve starts.
- The shares are fixed, except in vehicle routing: there they follow what each move gains for its work, between
  about half and twice the configured share. Work is counted, not timed, so a seeded solve still repeats. A use case
  turns this on with `MoveSelectionSettings::adaptation`, where the measurements are.

Code: `MoveTable` in [`core/optimaru/move/move_table.hpp`](../core/optimaru/move/move_table.hpp).

#### Built-in strategies

They search a large neighbourhood in one move: descent, and ruin and recreate judged by the acceptor like any
move. On lists there are also route elimination, ejection chain and iterated local search.

- Code: [`core/optimaru/move/strategies/strategies.hpp`](../core/optimaru/move/strategies/strategies.hpp), one file
  per strategy beside it.
- Settings: `config.strategies`. A `*_weight` above 0 turns one on.
- To add one: a `MoveOperator` there and a line in `BuiltinStrategies`, which is
  [a change to the engine](../CONTRIBUTING.md#changing-the-engine).

#### Use-case moves

Moves written for one problem, such as "empty the lightest bin" in bin packing.

- Code: the interface, `MoveOperator`, in
  [`core/optimaru/move/custom/operators.hpp`](../core/optimaru/move/custom/operators.hpp). A use case keeps its moves
  in `move/custom/` and registers them in its `solver.cpp` with `Solver::add_move_operator` or
  `Solver::add_ruin_recreate_move`. The engine has one ready to register,
  [the Kempe chain](adding-a-move.md#a-kempe-chain-move).
- Settings: `config.custom_moves` (`share`, and a switch per move).

#### Small moves

- For values: change (another value for one entity) and swap.
- For lists: relocate, swap, 2-opt, Or-opt, 2-opt\* (tail swap) and CROSS-exchange.

What they move comes from `config.selection`: nearby candidates more often, where there is a distance, and the use
case's hints.

- Code: `MoveMixSampler` in [`core/optimaru/move/small/move_mix.hpp`](../core/optimaru/move/small/move_mix.hpp), one
  file per move beside it.
- Settings: `config.moves`, the weights. Try other weights [before you write a
  move](adding-a-move.md#first-check-the-built-in-moves).

### 7. Incremental score

Only the parts of the score that the move touched are computed again. Many moves are scored without being made (a
preview) and are made only if the acceptor takes them. With `config.run.full_assert`, every incremental score is
compared with a full recompute.

- Code: `Editor` in [`core/optimaru/solution/editor.hpp`](../core/optimaru/solution/editor.hpp), the only way a move
  changes the solution, and `DecomposedObjective` in
  [`core/optimaru/score/calculation/decomposed_objective.hpp`](../core/optimaru/score/calculation/decomposed_objective.hpp).
  The two kinds of constraint are in [`score/constraint/`](../core/optimaru/score/constraint/):
  `unit_constraint.hpp` and `global_constraint.hpp`.
- Settings: the constraints and their weights, per solve (`constraints=`).

### 8. Acceptor

The acceptor decides whether the candidate becomes the current solution. A rejected move is undone. The default
rule is late acceptance: take a move that is no worse than the current solution, or than the one a fixed number of
steps ago. The others are hill climbing, entity tabu, simulated annealing, great deluge, step counting hill climbing
and record-to-record travel.

A use case can end late acceptance on a descent (`AcceptanceSettings::closing_descent` in C++): for the last part of
the time or steps, the search goes on from its best solution and takes nothing worse.

With `AcceptanceSettings::adaptive_penalty` (vehicle routing: `config.acceptance.adaptive_penalty`) the acceptor compares
hard points at a price in soft ones, so the search can pass through infeasible solutions. The best solution is still
chosen hard before soft.

- Code: one file per rule in [`core/optimaru/accept/`](../core/optimaru/accept/); the interface is `acceptor.hpp`.
- Settings: `config.acceptance`, with `rule` where the use case lets you choose it.
- To add one: `Solver::set_acceptor_factory` for one use case. A built-in rule is a file there, a line in
  `acceptors.hpp`, a value of `AcceptanceRule` and a case in `make_acceptor`.

### 9. New best

If the current solution is better than the best, it is copied as the new best and the stall counters start over
([`core/optimaru/solver.hpp`](../core/optimaru/solver.hpp)). Then the next step begins.

## After the loop

The best solution is put back and its score returned.

With `config.run.parallel_solver_count` above 1, that many solves with different seeds run on threads, each with
the whole time limit, and the best result wins. In C++ this is `Solver::solve_multistart`, which does not copy moves
registered on that solver to the starts. A use case with moves of its own uses `solve_parallel_starts`
([`core/optimaru/solver_config.hpp`](../core/optimaru/solver_config.hpp)).

## Where to extend

Most additions are a move (step 6) or a cost (step 7) for one use case: [Extending a use case](extending.md) has the
steps. A change to the engine itself must keep every use case's seeded results and speed:
[Changing the engine](../CONTRIBUTING.md#changing-the-engine).
