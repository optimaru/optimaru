# Extending a use case

How to add a move or a cost to one of the use cases under `optimaru/`. The
steps are the same for all 24, with the few differences in file names listed
under the table below. The examples use real code you can open next to this
guide: bin packing's `EmptyBinMove` for a move and vehicle routing's
`LatencyCost` for a cost.

This page is the reference for the contracts. To learn them on a toy program
that builds with the engine alone, read [Extending, step by step](extending-step-by-step.md):
a constraint written as one plain function, checked, then made incremental, a
global constraint, and a move, each step measured. To see a cost added from start to
finish in one use case, read that use case's `use-cases/<slug>/extending.md`
([bed allocation's](use-cases/bed-allocation/extending.md), for one): it takes a new
constraint from a pick in Python to every default solve in six steps and measures
the steps per second at each.

This page changes the source of optimaru and builds it. For a move of your own in an installed
optimaru, one C++ file is enough: [Moves of your own in C++](move-libraries.md).

A problem that is none of the use cases does not need C++ at first:
[Modeling your own problem in Python](modeling.md) writes its constraints as Python
functions on the same engine, compiled when the model is solved. This page is where such a
model goes once it needs an incremental cost or strategies made for its problem.

## In short

A cost and a move are independent: adding one never touches the other, and neither
touches the engine in `core/`.

**Only a cost** (an opt-in one, weight 0 until a caller picks it):

1. `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`: the component, its raw
   `cost()` and the deltas ([details](#2-the-component)).
2. `optimaru/<uc>/cpp/<ns>/constraints.hpp`: include it, and one line in
   `defaultConstraints()`: `assembly.emplace<MyRuleCost>();`.
3. `optimaru/<uc>/_constraints/my_rule_cost.py`: the spec class (`name`, labels,
   descriptions), one class per file; in `optimaru/<uc>/constraints.py`, its import, its
   default instance in `_DEFAULTS` and both names in `__all__`.
4. Tests, and the row in the use case's constraint table.

Python then picks it: `solve(problem, constraints=get_constraints([..., MyRuleCost(weight=5)]))`.
It also shows in the rows of `recommend_placements` and `explain_placements` with no step of its
own: they score the same objective `constraint_costs` builds
([`placement_binding.hpp`](../core/optimaru/python/placement_binding.hpp)).
A cost that should be **on by default** adds one more step, the full recompute
([step 4](#4-the-full-recompute-on-by-default-costs-only)).

**Only a move:**

1. `optimaru/<uc>/cpp/<ns>/move/custom/<name>.hpp`: an `optimaru::MoveOperator<Solution>`
   (`apply()` and `undo_last()`), or with `propose()` alone an `optimaru::BatchMove<Solution>`
   when the move only gives entities new values and an `optimaru::ListBatchMove<Solution>` when it
   only gives lists new contents; [details](#1-write-the-operator).
2. `optimaru/<uc>/cpp/<ns>/solver.cpp`: one line in the use case's `registerMoves()`,
   `if (config.my_moves) engine.add_move_operator(std::make_unique<MyMove>(...));`.
   Every use case with moves of its own registers them there and nowhere else.
3. Its switch: a field of the `Solver::Config`, its binding, its row in
   `optimaru/_config.py` (`"my_moves": ("custom_moves", "my")`) and the stub
   ([details](#3-expose-a-switch-recommended)).
4. Tests: `full_assert`, undo, and the same seeds with the move on and off.

Each of a use case's moves is an entry of the step's move table, beside the built-in
strategies and the small moves, with an equal part of the use case's share of steps
(`config.custom_moves.share`; `MoveTable` in
[`move_table.hpp`](../core/optimaru/move/move_table.hpp)), so a move needs no weight
unless it should run more or less often than the others.
Python then switches it: `config.custom_moves.my = False`.

## Where things are

To place a change in the search by what it does (a move, a ruin, the acceptor, the
stop), [How a solve runs, in the code](how-it-solves.md) follows one solve step by step
with the engine file of each step. This table is the use case's side.

For a use case `<uc>` (the subpackage name, such as `vehicle_routing`) with the
C++ namespace `<ns>` (such as `vrp`):

| What | Where |
| --- | --- |
| Problem facts, decision variable, `SolutionTraits`, and the `Score` it reports: the engine's `optimaru::Score`, or `optimaru::HardMediumSoftScore` with a `MediumFold` where there is a medium level (`score/hard_medium_soft_score.hpp`) | `optimaru/<uc>/cpp/<ns>/model/domain.hpp` |
| Engine wiring: settings, construction, and the use case's own moves (`registerMoves()`) | `optimaru/<uc>/cpp/<ns>/solver.hpp`, `optimaru/<uc>/cpp/<ns>/solver.cpp` |
| One file per constraint | `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp` |
| The default constraint set | `optimaru/<uc>/cpp/<ns>/constraints.hpp` (`defaultConstraints()`) |
| The full recompute the default assembly is checked against, and the default score of a finished solution | `optimaru/<uc>/cpp/<ns>/score/calculation/score_calculator.cpp` (vehicle routing scores on the assembly here too). Every use case solves on the constraint assembly |
| The Python module `optimaru.<uc>._core` | `optimaru/<uc>/cpp/bindings.cpp`, stubs in `optimaru/<uc>/_core.pyi`. The parts every use case binds come from the engine's helpers: `opy::bind_score<Score>(m)`, `opy::bind_solver_config(...)`, `opy::bind_constraints<Solution>(...)` for `constraint_costs()`, `list_constraints()` and `constraint_info()`, and `opy::solve_with_constraints(solver, problem, defaults, constraints)` for a solve on picks. That one needs a `Solver` with a constructor from its `Config` and a `config()` that returns it, as every start is a `Solver` of its own on the start's seed; a binding that makes its calculators another way calls the two halves, `opy::calculators_for` and `opy::solve_starts` (employee scheduling does) |
| Constraint specs for Python | `optimaru/<uc>/constraints.py` (the public module: instances, defaults, `get_constraints()`, `score()`), one spec class per file in `optimaru/<uc>/_constraints/` |
| Python models (`to_core()` / `from_core()`) | `optimaru/<uc>/models.py` |
| What the use cases' Python shares | `optimaru/_constraint.py` (the constraint-spec base), `optimaru/_solve.py` (the steps of `solve()`), `optimaru/_models.py` (the model base and helpers), `optimaru/_api.py` (solving on the optimaru API) |
| C++ tests | `tests/<uc>/cpp/<ns>_test.cpp`, `tests/<uc>/cpp/<ns>_plugin_test.cpp` |
| Python tests | `tests/<uc>/test_*.py` |
| The use case's guide | `docs/use-cases/<slug>/README.md` and `python.md` |

Where a use case differs from the table:

- School timetabling keeps `defaultConstraints()` in
  `st/canonical_constraints.hpp`, its constraints in subdirectories of
  `st/score/constraint/`, and its plugin tests in `st_canonical_plugin_test.cpp`.
- Employee scheduling has `es_plugin_test.cpp` only, and a second catalog of
  opt-in constraints (see [step 3](#3-add-it-to-the-assembly) of adding a cost).
- Employee scheduling and school timetabling also bind
  `Solver.solve(x, calculator)`, which takes the picks as a calculator and runs
  one start. `solve(x, constraints=picks)` is the same for all 24.

The engine is header-only, in `core/optimaru/`. You never edit it to add a
move or a cost: both plug in from the use case.

### Moved headers

In 0.20.0 the engine's folders and every use case's follow the steps of a solve
([How a solve runs, in the code](how-it-solves.md)). The old paths have no forwarding
headers: an extension written against 0.19.1 or earlier changes its includes as below.

In a use case, `<ns>/` keeps `solver.*`, `constraints.hpp`, `model/`, `construct/` and
`accept/`; the rest moved by folder, file names unchanged:

| Before | Now |
| --- | --- |
| `<ns>/constraints/` (and its subfolders) | `<ns>/score/constraint/` |
| `<ns>/score/` | `<ns>/score/calculation/` |
| `<ns>/search/moves/` | `<ns>/move/custom/` |
| `<ns>/search/ruin/` | `<ns>/move/strategies/ruin_recreate/ruin/` |

A use case's moves are `MoveOperator`s it registers with `add_move_operator`, the engine's
`move/custom/` plug-in point, so they sit in `move/custom/`; the engine's built-in small
moves are in its own `move/small/`. Include guards follow the new paths
(`VRP_SCORE_CONSTRAINT_COMMON_HPP`).

In the engine (`core/`):

| Before | Now |
| --- | --- |
| `optimaru/insert/placement.hpp` | `optimaru/construct/placement.hpp` |
| `optimaru/insert/placement_analysis.hpp` | `optimaru/analysis/placement_analysis.hpp` |
| `optimaru/insert/repair.hpp` | `optimaru/move/strategies/ruin_recreate/recreate/repair.hpp` |
| `optimaru/insert/repair_pool.hpp` | `optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp` |
| `optimaru/score/constraint_assembly.hpp` | `optimaru/score/constraint/constraint_assembly.hpp` |
| `optimaru/score/constraint_metadata.hpp` | `optimaru/score/constraint/constraint_metadata.hpp` |
| `optimaru/score/context_global.hpp` | `optimaru/score/constraint/context_global.hpp` |
| `optimaru/score/cost_shaping.hpp` | `optimaru/score/constraint/cost_shaping.hpp` |
| `optimaru/score/decomposed_objective.hpp` | `optimaru/score/calculation/decomposed_objective.hpp` |
| `optimaru/score/disruption_cost.hpp` | `optimaru/score/constraint/disruption_cost.hpp` |
| `optimaru/score/fairness.hpp` | `optimaru/score/constraint/fairness.hpp` |
| `optimaru/score/global_constraint.hpp` | `optimaru/score/constraint/global_constraint.hpp` |
| `optimaru/score/group_placement.hpp` | `optimaru/score/constraint/group_placement.hpp` |
| `optimaru/score/member_change_global_constraint.hpp` | `optimaru/score/constraint/member_change_global_constraint.hpp` |
| `optimaru/score/objective.hpp` | `optimaru/score/calculation/objective.hpp` |
| `optimaru/score/occupancy_grid.hpp` | `optimaru/score/constraint/occupancy_grid.hpp` |
| `optimaru/score/preview_pieces.hpp` | `optimaru/score/constraint/preview_pieces.hpp` |
| `optimaru/score/run_rows.hpp` | `optimaru/score/constraint/run_rows.hpp` |
| `optimaru/score/shared_constraint_context.hpp` | `optimaru/score/constraint/shared_constraint_context.hpp` |
| `optimaru/score/unit_constraint.hpp` | `optimaru/score/constraint/unit_constraint.hpp` |
| `optimaru/search/move_extension.hpp` | `optimaru/move/custom/move_extension.hpp` |
| `optimaru/search/move_mix/move_draw.hpp` | `optimaru/move/small/move_draw.hpp` |
| `optimaru/search/move_mix/move_mix.hpp` | `optimaru/move/small/move_mix.hpp` |
| `optimaru/search/move_table.hpp` | `optimaru/move/move_table.hpp` |
| `optimaru/search/moves/change.hpp` | `optimaru/move/small/change.hpp` |
| `optimaru/search/moves/cross_exchange.hpp` | `optimaru/move/small/cross_exchange.hpp` |
| `optimaru/search/moves/element_swap.hpp` | `optimaru/move/small/element_swap.hpp` |
| `optimaru/search/moves/kempe_chain.hpp` | `optimaru/move/small/kempe_chain.hpp` |
| `optimaru/search/moves/list_move.hpp` | `optimaru/move/small/list_move.hpp` |
| `optimaru/search/moves/movable_entity.hpp` | `optimaru/move/small/movable_entity.hpp` |
| `optimaru/search/moves/or_opt.hpp` | `optimaru/move/small/or_opt.hpp` |
| `optimaru/search/moves/relocate.hpp` | `optimaru/move/small/relocate.hpp` |
| `optimaru/search/moves/swap.hpp` | `optimaru/move/small/swap.hpp` |
| `optimaru/search/moves/two_opt.hpp` | `optimaru/move/small/two_opt.hpp` |
| `optimaru/search/moves/two_opt_star.hpp` | `optimaru/move/small/two_opt_star.hpp` |
| `optimaru/search/operators.hpp` | `optimaru/move/custom/operators.hpp` |
| `optimaru/search/perturbation/stagnation_kick.hpp` | `optimaru/perturbation/stagnation_kick.hpp` |
| `optimaru/search/ruin/count.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/count.hpp` |
| `optimaru/search/ruin/pool.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/pool.hpp` |
| `optimaru/search/ruin/random.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/random.hpp` |
| `optimaru/search/ruin/related.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/related.hpp` |
| `optimaru/search/ruin/removal_gain.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp` |
| `optimaru/search/ruin/route.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/route.hpp` |
| `optimaru/search/ruin/sisr.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/sisr.hpp` |
| `optimaru/search/ruin/worst.hpp` | `optimaru/move/strategies/ruin_recreate/ruin/worst.hpp` |
| `optimaru/search/strategies/descent.hpp` | `optimaru/move/strategies/descent.hpp` |
| `optimaru/search/strategies/ejection_chain.hpp` | `optimaru/move/strategies/ejection_chain.hpp` |
| `optimaru/search/strategies/granular_local_search.hpp` | `optimaru/move/strategies/granular_local_search.hpp` |
| `optimaru/search/strategies/iterated_local_search.hpp` | `optimaru/move/strategies/iterated_local_search.hpp` |
| `optimaru/search/strategies/paired_ruin_recreate_move.hpp` | `optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp` |
| `optimaru/search/strategies/route_elimination.hpp` | `optimaru/move/strategies/route_elimination.hpp` |
| `optimaru/search/strategies/ruin_recreate_move.hpp` | `optimaru/move/strategies/ruin_recreate/ruin_recreate_move.hpp` |
| `optimaru/search/strategies/ruin_recreate_step.hpp` | `optimaru/move/strategies/ruin_recreate/ruin_recreate_step.hpp` |
| `optimaru/search/strategies/strategies.hpp` | `optimaru/move/strategies/strategies.hpp` |

## The edit, build, test loop

Run everything from the repository root. Build only the use case you are
changing:

```sh
cmake -B build -DOPTIMARU_USE_CASES=<uc> && cmake --build build -j
ctest --test-dir build --output-on-failure      # the engine tests and <uc>'s C++ tests

export OPTIMARU_USE_CASES=<uc>                  # keep it exported for the test run too
uv sync                                         # builds optimaru.<uc>._core in place
uv run pytest -q tests/<uc>
```

`uv sync` rebuilds the extension when a `.cpp` or `.hpp` under `optimaru/`
changes. If you ever get a stale `_core`, run `uv sync --reinstall-package optimaru`.

The extensions are built in place (`optimaru/<uc>/_core*.so`) and shared by every
environment that installs this checkout, the benchmark projects included. A
narrowed build (`OPTIMARU_USE_CASES=<uc>`) refreshes only that use case and
leaves the others' `_core` from earlier builds. After a change to the engine
headers, rebuild everything (`uv sync` without the variable) before you run
other use cases' tests, or they run against an old binary.

## Adding a move

### First, check the built-in moves

The engine already draws the generic moves for the solution's shape:

- assignment shape: change, swap;
- sequence shape: relocate, swap, 2-opt, Or-opt, 2-opt\* tail swap, CROSS-exchange;
- every shape: ruin and recreate applied as a move, and descent where the use case
  enables it.

Their relative weights are fields of `MoveMix` (`settings.moves`), usually
exposed through the use case's `Solver::Config` and, in Python, in the `moves`
group (`config.moves.swap_weight`, for one); the strategies' shares are in the
`strategies` group. If a reweighting gets you what you need, stop
there. Where entities conflict pairwise on equal values (a timeslot, a round, a bed, a
colour), the engine also has a ready-made move that is drawn only where a use case
registers it: [A Kempe chain move](#a-kempe-chain-move). A use case has moves of its own too, switched in the
`custom_moves` group: employee scheduling already exchanges what two employees work over up to three days
(`employee_window`). Write a domain move when the step
you want can't be expressed as one of these moves, for example "empty the lightest bin" (bin packing) or "close a
station" (assembly-line balancing).

### 1. Write the operator

A move is an `optimaru::MoveOperator<Solution>`
([`move/custom/operators.hpp`](../core/optimaru/move/custom/operators.hpp)). Put it in
the use case's `move/custom/` folder, one move per header named after it, for example
`optimaru/<uc>/cpp/<ns>/move/custom/my_move.hpp` (bin packing's three are
[`bp/move/custom/empty_bin_move.hpp`](../optimaru/bin_packing/cpp/bp/move/custom/empty_bin_move.hpp)
and its two neighbours, which `bp/move/custom/moves.hpp` includes):

```cpp
#include <random>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "<ns>/model/domain.hpp"

namespace <ns> {

class MyMove final : public optimaru::MoveOperator<MyProblem> {
public:
    const char* name() const override { return "myMove"; }

    // Do ONE random move. Return false, having changed nothing, when no move
    // is possible right now (the step then goes to the move mix).
    bool apply(optimaru::OperatorContext<MyProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        MyProblem& problem = ctx.editor.solution();  // read freely, never write
        // ... pick entity e and its new value v, using rng only ...
        previous_ = problem.entities[e].value;      // remember how to undo
        entity_ = e;
        ctx.editor.assign(e, v);                     // every write goes through the editor
        entities.push_back(e);                       // what the move touched (for tabu)
        return true;
    }

    // Exactly revert the last successful apply().
    void undo_last(optimaru::OperatorContext<MyProblem>& ctx) override {
        ctx.editor.assign(entity_, previous_);
    }

private:
    int entity_ = -1;
    int previous_ = -1;
};

}  // namespace <ns>
```

**A move that only gives entities new values** (close a facility, empty a bin; assignment shape)
is shorter as an `optimaru::BatchMove<Solution>`
([`move/custom/batch_move.hpp`](../core/optimaru/move/custom/batch_move.hpp)). It has one method
to write, and the engine scores, writes and undoes:

```cpp
class MyMove final : public optimaru::BatchMove<MyProblem> {
public:
    const char* name() const override { return "myMove"; }

    // Append the entities and the values they get, each entity at most once.
    // Return false when no move is possible right now.
    bool propose(const MyProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        // ... pick entities and values, using rng only ...
        changes.push_back({entity, value});
        return true;
    }
};
```

While every constraint can price a batch before it is made (*Change previews*, under
[The component](#2-the-component)), a rejected `BatchMove` never touches the solution; otherwise it
is written and undone like any other. Facility location's three moves are the examples
([`fl/move/custom/close_facility_move.hpp`](../optimaru/facility_location/cpp/fl/move/custom/close_facility_move.hpp)).
A move that compares several proposals and makes the best also writes `candidates()`: called once at
the start of a step, it draws what the proposals share and returns how many to compare
([`st/move/custom/smart_class_swap.hpp`](../optimaru/school_timetabling/cpp/st/move/custom/smart_class_swap.hpp)).
A move that has to see the score between its own writes stays a `MoveOperator`.

**A move that only gives lists new contents** (reverse a route, exchange the ends of two; sequence
shape) is an `optimaru::ListBatchMove<Solution>`
([`move/custom/list_batch_move.hpp`](../core/optimaru/move/custom/list_batch_move.hpp)) in the same
way: `propose()` appends each list that changes, once, with everything it holds afterwards.

```cpp
class MyListMove final : public optimaru::ListBatchMove<MyPlan> {
public:
    const char* name() const override { return "myListMove"; }

    bool propose(const MyPlan& plan, std::mt19937_64& rng,
                 std::vector<optimaru::ListChange>& changes) override {
        // ... pick lists and what they hold afterwards, using rng only ...
        changes.push_back({list, elements});
        return true;
    }
};
```

A move that asks where an element is or what is near it (`ctx.element_list`, `ctx.nearby`, below)
stays a `MoveOperator`.

The contract of a `MoveOperator` (a `BatchMove` and a `ListBatchMove` have only the points on `rng`
and on the plan's completeness to keep, and must not propose a pinned entity):

- **Write only through `ctx.editor`.** Use `assign(entity, value)` for the
  assignment shape, and `remove(list, position)`, `insert(list, position,
  element)` and `reverse(list, first, last)` for the sequence shape, or write to a list
  directly between `begin_list_edit(list)` and `end_list_edit(list)`. The editor
  keeps the incremental score right. Any other direct write leaves the score stale;
  `ScoreChecks::Full` reports one with the move's name.
- **Group a multi-write move.** Wrap it in `ctx.editor.begin_batch()` …
  `end_batch()`, as `EmptyBinMove` does, so the objective scores it as one change.
- **Undo exactly.** `undo_last()` is called at most once per `apply()`, before
  anything else, and must restore the previous state exactly.
- **Use only `rng` for randomness.** Seeded solves then stay reproducible.
- **Leave the plan as complete as it was.** An entity that has a value keeps one, every element
  is in one list, a pinned entity keeps its value. In several use cases an entity without a value
  costs nothing, so the score does not show the mistake. Only a move that is about leaving entities out,
  where the use case scores that, says so with `may_unassign()` (employee scheduling's and school
  timetabling's `UnassignMove`). Elements that are left out are in a list too, the one the traits'
  `unassigned_list` names.
- **Check `ctx.stop_requested` in long moves.** A move that runs many
  evaluations (a descent, a repair chain) should check it every few hundred
  evaluations and return early when it answers true. It is a pointer to a
  function and may be null: `if (ctx.stop_requested && (*ctx.stop_requested)())`.
- **Optional: `outcome(MoveOutcome)`.** It tells the move how it fared, if the
  move adapts something of its own.

For the sequence shape, `ctx.element_list[e]` and `ctx.element_position[e]` tell
you where element `e` currently is (`-1` = in no list; what nobody serves is in the
`unassigned_list`), and `ctx.nearby` holds
the k-nearest-neighbour lists when the use case configures
`settings.selection.nearby.distance` (or `.position`, one number per entity, when the
distance is the difference of two numbers such as start times: the same lists, built without
comparing every pair; it wins when both are set).

### 2. Register it

In `optimaru/<uc>/cpp/<ns>/solver.cpp`, in the use case's `registerMoves()` (a use case
without moves of its own yet gets one, called right after it builds its
`optimaru::Solver<MyProblem> engine(...)`):

```cpp
if (config.my_moves)
    engine.add_move_operator(std::make_unique<MyMove>());
```

Every registered operator is an entry of the step's move table. Of the use
case's share of the steps (`config.custom_moves.share`), `n` operators take
`1 / (n + 1)` each and the last part stays with the small moves, so there is no
weight to tune for a start. A move that should run more or less often than the
others takes a weight as the second argument (1 by default: tournament scheduling
gives its team-count move 0.02, because one draw of it costs many times a swap):

```cpp
engine.add_move_operator(std::make_unique<MyMove>(), 0.25);
```

When `apply()` returns `false` (it must then have changed nothing), a small move
takes the step instead: a move that is possible only now and then costs no steps,
only the time `apply()` spends looking. The shares stay as set for the whole
solve unless the use case turns learning on
(`engineConfig.move_selection.adaptation`, see
[Move choice](how-it-solves.md#6-move-choice)); measure before you do, because it
lost on most assignment problems.

**Multi-start caveat.** Registered operators belong to one `optimaru::Solver`.
`engine.solve_multistart(...)` runs its parallel starts with the built-in moves
only, so a custom move would silently vanish from them. A use case with custom
moves runs its parallel starts through `optimaru::solve_parallel_starts`
(`optimaru/solver_config.hpp`) instead: every start gets an `optimaru::Solver` of
its own and registers its own operators.
`assembly_line_balancing/cpp/alb/solver.cpp` shows the pattern. If the use case
you extend calls `solve_multistart` (task assigning does, for example), switch it
to that pattern before adding a move. A solve on a caller's constraint picks runs
its starts through `solve_parallel_starts` in every use case but food packaging, so
the overload that takes a calculator hands the engine the run's stop flag
(`engine.share_stop_flag(config_.stop_flag)`) whichever way the default solve goes.

In both, a start that reaches the target stops the others, and the best of all
starts wins, a stopped one included. So the function a start runs (`solve_one`)
must leave `candidate.score` set also when the stop flag ended its search
early: score after the engine returns, whatever made it return.

### 3. Expose a switch (recommended)

Add a field to the use case's `Solver::Config` (`my_moves = true`), bind it in
`optimaru/<uc>/cpp/bindings.cpp` (`.def_readwrite("my_moves", &Solver::Config::my_moves)`)
give it its place in `optimaru/_config.py` (`"my_moves": ("custom_moves", "my")` in
`FIELDS`: the package does not import until every field has one), and declare it in
`optimaru/<uc>/_core.pyi` under `class CustomMoves`. Python users then write
`config.custom_moves.my = False`. A Config holds only the use case's own
knobs: the limits, the seed, the parallel starts, the callback, the ruin &
recreate knobs and, where the caller chooses it, the acceptance rule with its
parameters (`AcceptanceConfig`) come from the bases in
`optimaru/solver_config.hpp`, and `bind_solver_config` binds those. This lets you turn the move off for an
A/B comparison and keeps Python users in control. Bin packing's `custom_moves.empty_bin` /
`custom_moves.empty_bin_candidates` are a complete example, including value checks in the
binding.

### 4. Test it

- **Score consistency.** Solve once with `ScoreChecks::Full`
  (`config.score_checks` in C++; `config.run.full_assert = True` or
  `solve(..., full_assert=True)` in Python).
  Every incremental score is then compared with a full recompute, and the solve
  throws `ScoreMismatchError` if the move leaves the score stale. It also checks the
  rest of the contract at every step
  ([`contract_check.hpp`](../core/optimaru/move/custom/contract_check.hpp)): an entity left
  out, a pinned one moved, a change before `return false`, an undo that is not exact or a
  proposal out of range ends the solve with the move's name and what it did. A build with
  `-DOPTIMARU_CHECK_WRITES` also refuses every write out of range, as a move library does. Add
  such a solve to `tests/<uc>/cpp/<ns>_test.cpp`.
- **Undo.** Apply and undo the move on a small instance and check that the
  solution and the score are back where they started.
- **Value.** Show that the move helps: the same seeds and budget with the move
  on and off, or an instance the built-in moves cannot escape. The use case's
  benchmark (`benchmarks/<slug>/`) is the place for a wider comparison.

### A Kempe chain move

A use case whose entities conflict pairwise when they hold the same value (lessons in one
timeslot, matches in one round, patients in one bed, nodes of one colour) can register the
engine's Kempe chain move instead of writing one:
[`optimaru::KempeChainMove<Solution, Relation>`](../core/optimaru/move/small/kempe_chain.hpp).
It draws a movable entity `e` holding value `a` and a second value `b`, collects the
connected component of `e` among the entities holding `a` or `b`, two of them joined when
they conflict, and swaps `a` and `b` on the whole component in one editor batch. No member
conflicts with an entity outside the component on its new value, so a solution without
conflicts keeps none: a step a plain change cannot take without breaking a hard constraint.

The use case writes only the conflict relation, a small type (no virtual calls, so the
search inlines it):

```cpp
#include "optimaru/move/small/kempe_chain.hpp"

struct SameClassOrTeacher : optimaru::KempeRelation<Timetable> {
    const std::vector<std::vector<int>>* clashes;  // [lesson] -> lessons it clashes with

    // Append the entities that hold `value` and conflict with `entity`. Others
    // may be appended too: the move skips any that does not hold `value`.
    void neighbours(const Timetable& t, int entity, int value, std::vector<int>& out) const {
        for (int other : (*clashes)[entity])
            if (t.lessons[other].slot == value) out.push_back(other);
    }

    // Optional: propose the second value. Here a slot of the same day, which a
    // uniform draw filtered by exchangeable() would rarely hit. -1 refuses the step.
    int draw_partner(const Timetable& t, int a, std::mt19937_64& rng) const {
        return other_slot_of_day(t, a, rng);  // the use case's own helper
    }
};

optimaru::KempeChainSettings kempe;
kempe.max_component = 32;
engine.add_move_operator(
    std::make_unique<optimaru::KempeChainMove<Timetable, SameClassOrTeacher>>(
        SameClassOrTeacher{{}, &clashes}, kempe));
```

- **The relation must be symmetric**: `x` conflicts with `y` exactly when `y` conflicts with
  `x`. It is only read, on the solver's thread.
- **The relation must be complete for the guarantee**: `neighbours` returns *every* entity on
  `value` that conflicts with `entity`. An incomplete one (hard clashes only, a nearby list)
  still gives a valid move, scored and undone like any other, but a swap may then create
  conflicts with the entities it left out.
- **The second value**: `exchangeable(t, a, b)` (optional; `KempeRelation` answers true)
  filters a uniform draw among the other values, at most `value_attempts` draws per step. When
  it accepts only a few values (a day's slots out of a week's), most steps would be refused:
  propose `b` directly with the optional `draw_partner(t, a, rng)` instead (draw only from
  `rng`; -1 refuses the step; `exchangeable` is then not asked). `draw_partner(t, entity, a,
  rng)` also gets the drawn entity, for a value that depends on it (a slot the lesson may go
  to); when a relation has both forms, the move calls this one.
- **Entities that may not join**: the optional `admit(t, entity, value, other)` says whether
  `entity`, holding `value`, may be in a component that moves it to `other` (a lesson that
  may not go to that slot, a member of a block that only moves as a whole). The move asks it
  of the drawn entity and of every member the search reaches, before it joins; one refusal
  refuses the step, before anything is applied. Without it every entity that is not pinned
  may join.
- **`KempeChainSettings`**: `max_component` (64 by default, at least 1) is the largest
  component the move swaps; the search stops as soon as a component outgrows it, and the
  step goes to a small move. `value_attempts` (8) is how many values `b` it draws before it
  gives up when `exchangeable` refuses them. The optional third constructor argument, the
  move's name, is not copied: pass a string literal.
- **Pinned entities** (`SolutionTraits::is_pinned`) are never drawn, and a component that
  reaches one, or an entity `admit` refuses, is not swapped.
- **Cost**: one `neighbours` call per member of the component (and one `admit` call per entity
  that would join, when the relation defines it); the solver's stop condition
  is read every 1024 entries those calls return, so a dense relation under a large cap
  stops on time. The buffers are kept between
  steps, so a step allocates nothing once they have grown. A component the size of a whole
  value class is a relabelling of two values: worth it when values differ in cost, wasted
  steps when they do not, which `exchangeable` or a smaller cap can rule out.
- **Undo** restores every member's value in one batch; `last_component()` and
  `last_previous_values()` show what the last `apply()` found, for tests.

Nothing registers it by default, so every search that does not opt in is unchanged. A build
registers it the same way from its `MoveExtension` ([A build's own moves](#a-builds-own-moves)),
for any assignment solution it extends. The engine's own test,
[`tests/engine/kempe_chain_test.cpp`](../tests/engine/kempe_chain_test.cpp), checks the
component against a brute-force search, the undo, the cap, pinning and the incremental score
on graph colouring.

### A ruin instead of a move

For large-neighbourhood search, implement `optimaru::RuinOperator<Solution>`.
It only chooses which entities or elements to remove
(`select_ruin_set(ctx, ruin_count, rng)`, without changing the solution). The
engine removes them, recreates them greedily and adapts the operator's weight.
Register it with `engine.add_ruin_operator(...)`; a switch for it goes in the `ruin_recreate` group
of `FIELDS`. Employee scheduling's `EmployeeHotRuinOperator` (`ruin_recreate.employee_ruin`) is an
example.

### A repair of your own

The engine puts a ruined set back with its greedy repair (cheapest insertion, or regret-k). A
use case or a build whose problem has a better way to rebuild implements
`optimaru::RepairOperator<Solution>`
([`move/strategies/ruin_recreate/recreate/repair_pool.hpp`](../core/optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp)): `recreate(ctx, ruined,
rng)` gets the elements or entities a ruin has just unassigned and puts every one back, an entity
that had no value before the ruin too. On a sequence solution it writes through `ctx.index` (`insert_at`, ...), which keeps the engine's
element index in step; `ctx.greedy` is the engine's repair, for the list an element must not go
to (`excluded_list_for(e)`) and for whatever the custom repair leaves (`insert_cheapest`,
`recreate`). Register it with `engine.add_repair_operator(...)`. It joins the greedy repair under
an adaptive selection of its own (the `ruin_recreate` selection settings), so every ruin and
recreate of the search (the destroy-repair move, the iterated local search, the stagnation
kick) draws a ruin and a repair and credits both with the outcome: any ruin, the built-in SISR
or route ruin included, can be paired with it. The caller undoes a rejected ruin and recreate,
so a repair keeps no undo log; when `ctx.stop_requested` answers true it finishes with
`ctx.greedy.recreate(...)` on what it has not placed, never leaving a ruined element out. A solve
with `ScoreChecks::Full` checks that, and that the index was kept, after every custom repair it draws.
Without a custom repair nothing is drawn for the repair and the search is unchanged. Like
custom moves and ruins, a repair registered on a solver is that solver's: `solve_multistart`
does not copy it to its starts. Register it on each start's solver (a use case on
`solve_parallel_starts` makes one per start), or from a
[move extension](#a-builds-own-moves)'s `add_moves`, which every start's solver calls.

### Construction instead of search

To change how the initial solution is built:

1. **Order.** Set `settings.construction.difficulty = [&](int entity) { ... }`.
   Entities are then placed hardest first (first fit decreasing) instead of in
   index order.
2. **A domain constructor.** Build a full or partial solution in the use case's
   `Solver` before calling the engine. The engine keeps what is assigned and
   fills in only the rest. Pickup-delivery's pair construction places each pickup
   together with its drop-off this way. Set `settings.construction.prebuilt = true`
   on such a start (not on a caller's seed) so that a
   [construction portfolio](#constructions-of-your-own) can replace it.
3. **In place of the engine's.** Register it on the engine's solver:
   `solver.set_construction([](optimaru::Editor<Solution>& editor, const optimaru::ConstructionSettings& settings, std::uint64_t seed) { ... })`.
   It runs once per solve, before the search, and in every start of a multi-start
   run, through the editor (so the score stays current). It should place only what
   the caller left unplaced, as the built-in one does, so a warm start keeps its
   placements; `first_fit` and `cheapest_insertion`
   (`core/optimaru/construct/`) can finish what it leaves. `settings.stop_requested`
   answers true once the time limit is reached (or a stop is requested): a construction
   that loops long asks it every so often and returns, and the built-in construction then
   places what it left, without a scan. It is not set with a time limit of 0 (construction
   only). `seed` is the solve's seed,
   another for each start of a multi-start run: a construction that draws seeds a
   `std::mt19937_64` with it and draws through `core/optimaru/utils/random.hpp`. A
   multi-start run calls it on every start's thread at once, each start with its own
   copy of the lambda, so what it refers to by reference or pointer must be safe to use
   concurrently. It runs before the stop condition is first asked: keep it bounded. A use case that solves through `solve_parallel_starts`
   (`core/optimaru/solver_config.hpp`) makes one engine solver per start in its
   `solve_one`: register the construction there, on each.

### A stop rule of your own

The stop settings (`config.stop`: time, steps, time or steps without a new best, a
target score) cover most solves. A rule they cannot express, such as "stop within 1%
of a known lower bound on the cost", is a `StopCriterion`
(`core/optimaru/stop/stop_criterion.hpp`):

```cpp
struct NearBound final : optimaru::StopCriterion {
    explicit NearBound(double bound) : bound_(bound) {}  // a lower bound on the cost
    bool reached(const optimaru::StopState& state) override {
        return state.best_score.hard == 0 && -state.best_score.soft <= 1.01 * bound_;
    }
    double bound_;
};
solver.add_stop_criterion([] { return std::make_unique<NearBound>(12000.0); });
```

It is asked once a step, after the built-in limits, with the `StopState` of
`stop/stop_state.hpp` (step, best score, start, last new best). Its clock, `state.now`,
is sampled every 64 steps, so a time-based rule fires up to 63 steps late. The factory
makes one criterion per solve, and in a multi-start run one per start, on that start's
thread: what it refers to must be safe to use concurrently, and a criterion that fires
ends only its own start (the other starts go on to their own limits). A criterion that
overrides `progress()` also sets how far simulated annealing has cooled and when the
history stages move on, so it should rise steadily from 0 to 1. A use case that solves
through `solve_parallel_starts`
registers it on each start's solver, as with its moves.

## Adding a cost

A constraint is one named component. Its level (hard / medium / soft), weight
and the shaping knobs (`exponent`, `offset`, `clip`) are defaults a caller may
override per solve, and a caller may pick it several times. See
[Constraints: names and knobs](use-cases/README.md#constraints-names-and-knobs).
The engine computes the raw cost of a repeated pick once and shapes it per
pick, so `cost()`, `delta_cost()` and `piecewise_cost()` must not read the
component's own knobs, must return the same double for the same input every
time, and a default factory must build the same components every time it is
called. Every reset checks a repeated pick's `cost()` against the first
pick's; run a new component's tests with a repeated pick under
`ScoreChecks::Full` to cover its deltas and previews as well. A constraint with domain parameters of its own per
pick is built by the domain's factory instead (employee scheduling).
The raw cost is positive for a penalty and `0` for no violation. A reward (a
quantity to maximize) has a raw cost `<= 0`.

The steps below add a vehicle-routing cost, following
[`vrp/score/constraint/latency_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/latency_cost.hpp).

### 1. Facts (only if the cost needs new input)

Add the field to `domain.hpp`, read it in `bindings.cpp`, and carry it through
`models.py` (`to_core()` / `from_core()`, with a field description). Domain
parameters belong in the problem model. Weights, seeds and time limits never do:
they come from the constraint picks and the solver config.

### 2. The component

Add `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`. Most costs
are a **unit constraint**: a pure function of one unit and its members.

| Shape | Unit | Members |
| --- | --- | --- |
| sequence (routes) | one list, e.g. a vehicle's route | its elements, in order |
| assignment | one value, e.g. an employee or a bin | the entities assigned to it (order not meaningful) |

```cpp
#ifndef VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP
#define VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Soft, weight 1: myRuleCost -- what one unit of raw cost means; when it is 0.
struct MyRuleCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MyRuleCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("myRuleCost", weight, kDefaultLevel) {}

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;   // the pool of unassigned visits is not a vehicle
        return /* raw cost of route u, visits m */ 0;
    }
};

}  // namespace vrp

#endif
```

- **Naming.** The struct is `<Subject>Cost`. The registry name is the same with a
  lower-case first letter (`"myRuleCost"`), and Python derives
  `my_rule_cost` from it. Nobody maintains an alias table.
- **Defaults.** Declare them only as `kDefaultWeight` / `kDefaultLevel`. Python
  reads them through `constraint_info()`.
- **The base class.** Each use case's `score/constraint/common.hpp` has its own base
  for unit constraints (`detail::PerVehicleConstraint` here). In general it is an
  `optimaru::UnitConstraint<Solution>`
  ([`score/constraint/unit_constraint.hpp`](../core/optimaru/score/constraint/unit_constraint.hpp)).
- **What `cost()` may read.** Only `(solution, unit, members)`: no derived
  values, because move previews evaluate candidate members before the move. To
  precompute lookup tables, override `on_reset(solution)`. For assignment-shape
  speed, implement `supports_delta()` / `delta_cost()`, and when `cost()` itself takes constant
  time `cost_is_constant_time()`: a move of many entities then asks `cost()` once per unit it
  touches instead of the delta for every entity.
- **Global constraints.** A cost that belongs to no single unit (an
  unassigned count, a balance across units) is an
  `optimaru::GlobalConstraint<Solution>`. It keeps its own aggregates in
  `reset()` / `on_unit_changed()`, and `cost()` returns the total. On the
  assignment shape, one that can keep them from joins and leaves alone derives
  from `optimaru::MemberChangeGlobalConstraint<Solution>` and writes the O(1)
  `on_member_changed()` instead. An entity that moves from one unit to another
  reaches it as one `on_member_moved()` call, once both units' members are
  updated; the default makes the leave and the join calls (both after the join
  is applied, so the entity is already a member of the unit it joins), and a global whose
  update for the two is one pass overrides it (max-cut's
  [`mc/score/constraint/cut_weight_cost.hpp`](../optimaru/max_cut/cpp/mc/score/constraint/cut_weight_cost.hpp)
  walks the vertex's edges once for a flip; quadratic assignment's
  [`qap/score/constraint/flow_distance_cost.hpp`](../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp)
  makes one dense pass over the other facilities for a move). A global at weight 0 is
  still sent every change, since what it keeps may serve more than its own cost. One whose
  aggregates nothing but its own `cost()` reads, and whose `reset()` rebuilds
  all of them, can override `idle_at_weight_zero()` to return `true`: at weight
  0 it is then sent no change, and it is reset before `constraint_costs()`
  reports its raw cost (assembly-line balancing's
  [`alb/score/constraint/workload_imbalance_cost.hpp`](../optimaru/assembly_line_balancing/cpp/alb/score/constraint/workload_imbalance_cost.hpp)
  does). Several globals that each select their total out of one projection
  keep that projection in a `SharedConstraintContext` (`shared_context_key()`,
  `bind_shared_context()`); a context that returns `true` from
  `hears_member_changes()` is told each join and leave once, before the
  constraints, and a global whose `cost()` reads only that context returns
  `true` from `notified_through_context()`, so it is sent no change itself (on
  the sequence shape every context hears `on_list_changed()`). Such a global
  derives from `optimaru::ContextGlobalConstraint<Solution, Context>`
  ([`score/constraint/context_global.hpp`](../core/optimaru/score/constraint/context_global.hpp)),
  which creates, binds and resets the context and writes the rest of that
  wiring; the subclass writes `cost()` from `context()`. The context derives
  from `optimaru::ResetOnceContext`, names its key in `kKey`, and rebuilds in
  `resetOnce(solution)` (or `resetOnce(solution, members_per_unit)`) behind
  `claimReset()`, so the first of its components to reset rebuilds it and the
  others do not. A unit constraint that reads such a context binds it with
  `optimaru::shared_context_as<Context>()`. On the sequence shape, a context that prices the
  candidate lists of a move preview keeps each answer in an `optimaru::PreviewSlots<T>`
  ([`preview_slots.hpp`](../core/optimaru/score/constraint/preview_slots.hpp)), so that every
  component that asks about the list gets the same walk; order picking's
  [`trolley_loads.hpp`](../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp) is an
  example. School timetabling's
  constraints about classes, teachers and rooms read one such context, `Occupancy`
  ([`occupancy.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/occupancy.hpp)).
  A global whose raw cost is an `int64` total that the context keeps current
  with no call (a member of a struct of totals, its sign 1 or -1) returns its
  address from `raw_source()`: the objective then reads the totals at each
  score without calling the globals and recomputes a contribution only when its
  total moved. When every source is hard or soft, unshaped, with a whole weight
  below 2^20, the score is summed in integers, as a hand-written calculator
  would; the result is the same as the per-global sum, bit for bit. Globals
  without a source are asked for their `cost()` next to the sources, as
  before. A total that is a lazy view, refreshed in `cost()`, must not be a
  source. The same works for a preview on the assignment shape: a context that overrides
  `preview_moves(moves, count)` works out every total as it will be after the moves, and each
  global names the address of its own as `RawSource::previewed`. A candidate move is then one
  call to the context and the same integer sum, where otherwise every global is asked for its
  `change_preview_cost()`. A source without a previewed value is still asked. School
  timetabling's quickstart model does this
  ([`lesson_pairs.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/quickstart/lesson_pairs.hpp)).
  Conference
  scheduling's 37 components are sources
  ([`cs/score/constraint/common.hpp`](../optimaru/conference_scheduling/cpp/cs/score/constraint/common.hpp)).
  The solver reaches a context it needs outside the score (conference
  scheduling's hot-talk hint) through `DecomposedObjective::shared_context<Context>()`,
  which finds it by `Context::kKey` and returns `nullptr` when no global uses it.
  A constraint whose cost is a function of a unit's load (demand beyond a
  facility's capacity) derives from `optimaru::LoadConstraint<Itself, Solution, Loads>`
  ([`score/constraint/unit_loads.hpp`](../core/optimaru/score/constraint/unit_loads.hpp)): it
  writes `load_cost(solution, unit, load)`, an `optimaru::UnitLoads` keeps every
  unit's load, and the delta and the preview are two calls of that function. See
  facility location's
  [`fl/score/constraint/facility_capacity_cost.hpp`](../optimaru/facility_location/cpp/fl/score/constraint/facility_capacity_cost.hpp).
  A constraint that sums the overlap of every pair of members sharing a resource
  over time (a bed over nights, a room over time grains, a crew over days)
  counts the members per (resource, time cell) in an `optimaru::OccupancyGrid`
  ([`score/constraint/occupancy_grid.hpp`](../core/optimaru/score/constraint/occupancy_grid.hpp)):
  `join()` and `leave()` return the pairs a member makes or breaks in one pass
  over its own cells. Bed allocation's `NightOccupancy`, meeting scheduling's
  `GrainOccupancy` and maintenance scheduling's `CrewDays`
  keep their counts there. A rule that charges how unevenly a load is spread
  (shifts per employee, games per team) keeps the sum and the sum of squares
  of the loads as members join and leave and prices them with
  `optimaru::unfairnessFromAggregates`
  ([`score/constraint/fairness.hpp`](../core/optimaru/score/constraint/fairness.hpp)), the root of
  the summed squared deviations rounded to six significant figures, so a
  running total and a recompute report the same score; see
  [`es/score/constraint/shift_count_imbalance_cost.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/shift_count_imbalance_cost.hpp).
  A rule that charges runs of consecutive occupied positions (home games on
  four rounds in a row, working days in a row) keeps the members per (row,
  position) in an `optimaru::RunRows`
  ([`score/constraint/run_rows.hpp`](../core/optimaru/score/constraint/run_rows.hpp)): `change()`
  reprices only the run through a position that turned occupied or empty, with
  the rule's own cost of one run, and `preview_move()` prices a member's move before it is made; see sports league scheduling's
  `TeamSideRunConstraint` in
  [`sls/score/constraint/common.hpp`](../optimaru/sports_league_scheduling/cpp/sls/score/constraint/common.hpp).
  All of
  knapsack's constraints are globals, for example
  [`ks/score/constraint/mandatory_items_cost.hpp`](../optimaru/knapsack/cpp/ks/score/constraint/mandatory_items_cost.hpp).
  On the sequence shape, a rule that keeps the elements of a group in one list
  (the visits or requests of one job on one vehicle) forwards to
  `optimaru::GroupPlacement`
  ([`score/constraint/group_placement.hpp`](../core/optimaru/score/constraint/group_placement.hpp)),
  which also answers the move previews; see
  [`vrp/score/constraint/visit_group_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_group_cost.hpp).
  A rule that needs nothing of the domain but the solution's shape can be
  written once for every use case, as
  [`score/constraint/disruption_cost.hpp`](../core/optimaru/score/constraint/disruption_cost.hpp)
  (`DisruptionCost`, distance from a reference plan) is; such a constraint is
  built from its pick by the shared binding, not added to a use case's
  assembly. A use case that keeps "left without a value" as a value of its own
  (bed allocation's "no bed") names it in its `SolutionTraits`
  (`static int unassigned_value(const Solution&)`), so that a reference which
  leaves an entity there has nothing to keep.
- **One term per member (assignment shape).** A unit constraint whose cost is a sum of one term per
  member, each a fact of the problem (the distance of a consumer from its facility, a skill a worker
  lacks for a job), writes `delta_cost()`, that term, and `sums_member_facts()`, which returns true.
  At the first trial of a solve the engine looks up every term once and adds the weighted terms of
  all such constraints into one table per entity and unit, so ten of them cost a move what one
  costs; units whose terms are all equal (the beds of a room) share a column. The delta must follow
  from the problem's facts, the unit and the entity alone: a term that reads the plan would be
  frozen at the value it had. The declaration also stands for the delta and both kinds of previews
  below. A constraint that is shaped (an exponent, an offset), and one on the hard level (or a medium
  level that folds into it) with a term that is not whole, is asked for its delta instead. So are all
  of them on a problem with more than 2 million entity-unit pairs, where the table would pass 50 MB
  for each parallel start. Bed allocation's `PerStayConstraint`
  ([`ba/score/constraint/common.hpp`](../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp)),
  the base of ten of its twelve constraints, is the example.
- **A rule a move can build with (employee scheduling, optional).** `cost()` prices a finished row; a
  custom move that builds a worker's row day by day needs to know what the rule reads of the days so
  far. A unit constraint that also derives from `DescribesRow`
  ([`es/score/constraint/row_rules.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/row_rules.hpp))
  adds its rule for one worker to `RowRules`: bounds on runs of work, on gaps, on totals over a range
  of days, on weekends, a rest after a run, a day pattern. The constraints about consecutive days,
  weekly hours and rest days, rest after a run, day and location counts, target days off and day
  patterns do. The score stays `cost()`'s; no move of the engine
  reads the descriptions yet.
- **Change previews (assignment shape, optional).** Most changes a search tries are rejected.
  When every constraint at a non-zero weight can price a change before it is made, the
  objective answers `preview_change()`, and the changes the small moves, the descent, the
  construction and the ruin's removal gains try are written only when they are kept. A unit
  constraint with a `delta_cost()`, a delta group (`UnitConstraintDeltaGroup`) and a global
  constraint opt in with `supports_change_preview()`. The delta is then asked while the entity
  is still in the unit it would leave and not yet in the one it would join: it must not read the
  entity's own assignment, which the solution and every shared context still hold as it was. A
  global also writes `change_preview_cost(solution, entity, from_unit, to_unit)`, what
  `cost()` would return after the change. One constraint that cannot say makes the engine apply
  and undo as before. `ScoreChecks::Full` compares each preview with the applied score.
  Maintenance scheduling's `DayOverlapConstraint`
  ([`mnt/score/constraint/common.hpp`](../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp))
  previews from the day counts in its context.

  Several changes made together, a swap or a `BatchMove`, are priced the same way by
  `preview_batch()`, with an opt-in of its own, `supports_batch_preview()`. A unit constraint
  answers `batch_delta_cost(solution, unit, members, batch)`, what the members leaving and joining
  the unit change together; the default adds up `delta_cost()`, which is right only when the
  members' deltas do not depend on each other (a sum of one term per member, not a count of pairs).
  A global writes `batch_preview_cost(solution, moves, count)`. `LoadConstraint` answers both. An
  assembly with a compiled delta group, or with one constraint that has not opted in, writes and
  undoes such moves, and still previews single changes.
- **Naming who breaks a hard constraint (assignment shape, optional).** A guided move or an
  `entity_hint` asks `DecomposedObjective::violating_entity(rng)` for an entity behind a hard
  violation, and `names_violations()` whether there is one. The objective draws one place at random
  from those the hard constraints name: a constraint returns a `ViolationSource` from
  `violation_source()`, which counts its violated places and names an entity of each
  ([`score/constraint/violation_source.hpp`](../core/optimaru/score/constraint/violation_source.hpp)).
  Keep the places in a `ViolatedKeys`, updated next to the cost; it lists them in ascending order, so
  the draw does not depend on how the search came to the solution. While no constraint names a
  place, the objective draws a member of a unit whose hard cost is above 0: a unit constraint
  without a source then still guides, a global without one does not. School timetabling's `Occupancy`
  ([`st/score/constraint/occupancy.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/occupancy.hpp))
  names the clashes, the full rooms and the overlong days.
- **Rewards and structural constraints.** A reward sets `reward = true;` in its
  constructor (its raw cost must be `<= 0`, and it can never be hard). A
  structural constraint that must keep its level sets `level_flippable = false;`.
- **Hard costs** should be whole numbers: a hard contribution is rounded per unit.
- **Scope.** `scoped_units()` lists the units the constraint evaluates (`nullptr`: all of
  them); `constraint_costs()` reports `reported_units()` as its `units`, by default the same
  list. A constraint that leaves out units where it costs 0 whatever their members (a limit
  those units do not set) reports the wider list there, so that a re-scoring with a literal
  offset (`clip = false`) charges the same units (the routing `PerVehicleConstraint` does).
- **Alike lists.** A sequence domain's traits may declare `lists_alike(solution, a, b)`: true
  when lists a and b differ in nothing but their elements (two vehicles of one fleet). The
  moves into an empty list then try one empty list of each kind, but only while the objective
  answers `alike_lists_score_alike()`: the default objective answers false, and an assembly
  answers true only when every constraint at a non-zero weight returns false from
  `tells_alike_lists_apart()`. That default is true, which is always safe. Return false only
  when the cost reads nothing of a list that `lists_alike` does not compare, such as its id or
  a table keyed by it.
- **Shared previews (sequence shape, optional).** Unit constraints that read one
  `SharedConstraintContext` (the per-list prefix sums behind their `piecewise_cost()`) can
  be priced together. Each names its raw cost as a whole-number term
  (`UnitConstraint::preview_term()`). The objective then binds every unit's terms with their
  weights at each reset (`bind_preview_terms()`), and a move preview asks the context once per
  candidate unit (`preview_unit()`) in place of once per component. A global whose cost is a
  sum of per-unit parts names the part's term (`preview_part_term()`), and a global that is 0
  on the whole solution until the next reset says so (`costs_nothing()`): neither is then
  asked in a preview. The context may decline any call, and the components are asked as
  before. The header comments in `score/constraint/shared_constraint_context.hpp` give the contract;
  [`vrp/score/constraint/route_sums.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp)
  implements it.

### 3. Add it to the assembly

Include the header in `constraints.hpp` and `emplace` it in
`defaultConstraints()`, in catalog order (unit constraints before globals in
vehicle routing):

```cpp
assembly.emplace<MyRuleCost>();
```

Python can only pick a constraint that `defaultConstraints()` holds:
`constraint_info()`, `list_constraints()` and the pick resolution are all read
off this assembly. You then choose between two kinds of constraint:

- **Opt-in** (`kDefaultWeight = 0.0`). The constraint scores nothing until a
  caller gives it a weight, and `constraint_info()` reports it with
  `default_enabled=False`. Vehicle routing's `LatencyCost` and
  `RouteDurationCost` work this way. A unit constraint at weight 0 costs a move
  nothing: the engine leaves it out of every move, costs it at a reset, and
  costs it again when `constraint_costs()` reports it (employee
  scheduling still evaluates one that is compiled into a shared delta
  group with the rest of its group; for a global, see
  `idle_at_weight_zero()` in step 2). This is the right choice for most new
  constraints, and step 4 doesn't apply.
- **On by default** (`kDefaultWeight > 0`). This changes every default solve and
  the published scores. Do step 4.

(Employee scheduling instead has a separate catalog of opt-in constraints with
parameters, built by the constraint factory in its `bindings.cpp`. Its guide describes
that variant.)

### 4. The full recompute (on-by-default costs only)

`solve()` without picks scores on the default assembly, so a cost is on by default once it is in
`defaultConstraints()` with `kDefaultWeight > 0`. Every use case but vehicle routing also keeps a
full recompute, `score_calculator.cpp`, which gives the score of a finished solution and is the
reference `<ns>_plugin_test` checks the default assembly against, bit for bit. Add the same raw
cost there, multiplied by the component's `kDefaultWeight` (read the constant; don't copy the
number): the test fails until both sides match.

Step 5 of a use case's extending guide
([bed allocation's](use-cases/bed-allocation/extending.md), for one) says what else changes.

### 5. The Python spec

A new file, `optimaru/<uc>/_constraints/my_rule_cost.py` (one spec class per file,
the module named after the class in snake_case):

```python
from ..._constraint import Constraint


class MyRuleCost(Constraint):
    """What it measures. Default: soft, weight 1."""

    name = "my_rule_cost"
    label_en = "My constraint"
    label_ko = "..."
    description_en = "What one unit of cost is; what 0 means."
    description_ko = "..."
```

Then, in `optimaru/<uc>/constraints.py`, import it
(`from ._constraints.my_rule_cost import MyRuleCost`), add a module-level default
instance (`my_rule_cost = MyRuleCost()`), put
that instance into `_DEFAULTS` at the same position as in `defaultConstraints()`,
and add both names to `__all__`, which every module keeps sorted. The spec
declares no defaults: they come from `constraint_info()`. Callers can now write
`solve_with_constraints(plan, get_constraints([..., MyRuleCost(weight=5, level="hard")]))`.

### 6. Tests

- **C++ (`tests/<uc>/cpp/<ns>_plugin_test.cpp`).** A hand-calculated positive case
  and a zero case. Incremental equals full recompute on random moves with the
  constraint picked. For an on-by-default cost, the full recompute still agrees with
  the plugin assembly.
- **Python (`tests/<uc>/test_constraint_specs.py`).** Update the expected
  `list_constraints()` list and the `constraint_info()` rows. Add a case
  that picks, reweights and flips the level of the new constraint, and check
  that `constraints.score(constraint_costs(...), picks)` equals the solver's
  score. What the specs and picks of every use case share (the knob checks,
  unknown names, an empty pick list, the catalog rows) is checked for all of
  them in `tests/test_constraints_contract.py`, so a use case's file holds only
  what is its own.
- **Python reference scorer.** Six use cases carry an independent Python oracle
  (`tests/<uc>/reference_<uc>.py`). Add the cost there too, so the parity test
  covers it.

### 7. Docs and the CP-SAT comparison

- Add the constraint to the tables in `docs/use-cases/<slug>/README.md` and
  `python.md`. The tables must equal `constraint_info()`: name, C++ component,
  default level and weight, flippability, reward.
- Update the `_core.pyi` docstrings if they list constraints, and the use case's
  notebook in `examples/` if it shows the constraint list.
- The CP-SAT models the benchmarks compare against live in
  [external-solver](https://github.com/optimaru/external-solver). A new
  on-by-default cost needs its CP-SAT counterpart there, or the comparison in
  `benchmarks/<slug>/` no longer scores the same objective.

### Constraints beyond the default assembly

A build may score constraints that its default assembly does not hold: the Enterprise
edition scores the `EnterpriseConstraint` specs this way. The Python pick reader
(`apply_constraints` in `core/optimaru/python/constraint_binding.hpp`) asks
`ConstraintExtension<Assembly>::add(into, pick)` for every pick whose name the default
assembly does not hold; the primary template adds nothing. A use case's `bindings.cpp`
includes `<ns>/ext/constraints.hpp` when that header exists, and a specialization there
builds the component from the pick's `params()`; the pick's knobs are then re-stated on it
as on a default component, and it joins the selection after the default ones (employee
scheduling's factory asks `es::ext::build` in the same place). With several parallel starts
`add` runs once per start for the same pick, before any of them searches, and the components
it added then score at the same time on their own threads: whatever a component remembers
belongs in the component itself. This repository has no such
header, so the code compiles to what it was without the extension point. The spec class
says the build scores it by setting `scored_here = True`, which turns off the Python
refusals (`refuse_enterprise_picks`).

### A ruin and a repair as one move

A ruin and a repair registered with `add_ruin_operator` and `add_repair_operator` join pools:
every ruin and recreate draws one of each, at the sizes the pools draw. When a particular pair
is the point (a ruin that cuts strings, put back by a repair written for exactly that), register
the two as one move instead, with no move class of your own:

```cpp
engine.add_ruin_recreate_move("myStrings",
                              std::make_unique<optimaru::SisrRuin<Problem>>(10, 8),
                              std::make_unique<MyRepair>(problem),
                              optimaru::RuinSize::mean(12.0), weight);
```

Each time the move table draws it, the ruin picks a set, the repair puts it back, the engine
scores the result and the acceptor rules on it like on any move; a rejected one is undone from a
snapshot, so neither operator keeps an undo log. `weight` is its part of the table as for
`add_move_operator`: a pair is drawn within `config.custom_moves.share`, or `library_share` in a
[move library](move-libraries.md), with the other moves of the caller (a share of 0 turns it off
with them; `strategies.ruin_recreate_weight` is the built-in move's and does not govern it), and
the paired moves come after the `add_move_operator` ones, in the order they were registered.
The size is `RuinSize::up_to(n)`, a count drawn from 1 to `n` as
the built-in destroy-repair move draws its own, or `RuinSize::mean(m)`, `m` removed on average
with the spread left to the ruin: `RuinOperator::select_ruin_set_of_mean` draws a count from 1 to
`2m - 1` by default (`2m` rounded to a whole number, so the average is `m` to the nearest half),
and `SisrRuin` overrides it with its paper's rule (strings of at most its `max_string_size`, kept
to the average length of the routes in use, and a number of strings drawn below `4m / (1 + L)`,
still at most its `max_string_removals`). Either way `m` is first kept to the number of candidates
(unassigned ones counted) and a ruin takes at most one less, so near that number the average falls
below `m`. The pools' own limits (`ruin_recreate.max_ruin_count` and the like) do not apply to a
pair: its size is its own. Neither operator joins the pools, so the built-in ruin and recreate
draw exactly as they would without the pair, and the pair learns nothing from its outcomes. The
two moves share their ruin, recreate and undo (`RuinRecreateStep` in
[`move/strategies/ruin_recreate/ruin_recreate_step.hpp`](../core/optimaru/move/strategies/ruin_recreate/ruin_recreate_step.hpp));
the paired one is `PairedRuinRecreateMove` in
[`paired_ruin_recreate_move.hpp`](../core/optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp). Register it from a [move
extension](#a-builds-own-moves), which every start's solver calls: like `add_move_operator`, a
pair registered on one solver is that solver's own, and the starts of a multi-start run do not use
it.

## A build's own moves

A build of the engine may add moves of its own to any use case's search without changing an
engine file. The engine holds what is common: the interface
[`optimaru::MoveExtension<Solution>`](../core/optimaru/move/custom/move_extension.hpp), a list of
them per solution type, and the call in `Solver::solve` that hands every engine to every
extension of its type once, just before its first solve. A build implements only the moves.
It puts `<ns>/ext/moves.hpp` on the include path; every use case's solver file (in
`optimaru/<uc>/cpp/<ns>/solver.cpp`; school timetabling: `canonical_solver.cpp`) includes it
when it exists. In it the build implements the interface and registers it with one line:

```cpp
namespace <ns>::ext {
class Moves final : public optimaru::MoveExtension<Problem> {
public:
    void add_moves(optimaru::Solver<Problem>& engine, const Problem& problem) override {
        engine.add_move_operator(std::make_unique<MyMove>(problem), weight);
    }
};
inline const bool registered = optimaru::register_move_extension<Moves>();
}
```

What it registers with `engine.add_move_operator(...)` or
`engine.add_ruin_recreate_move(...)` ([a ruin and a repair as one
move](#a-ruin-and-a-repair-as-one-move)) are entries of the step's move table like the use case's
own ([Adding a move](#adding-a-move)), after the use case's own moves, and what it registers with
`engine.add_ruin_operator(...)` or `engine.add_repair_operator(...)` joins the pools; the build's
settings reach it in `engine.settings().run.extension` ([below](#a-builds-own-run-settings-and-search-hooks)), and
only those: the fields of the use case's own `Solver::Config` do not reach an extension. The
moves can be written once over `SolutionTraits` (the assignment or sequence shape) and
registered for several use cases. What a build can count on:

- **Every engine of the type gets the moves**, whichever path of the use case built it:
  vehicle routing with and without a constraint list, order picking with one, a warm start,
  a solve with the caller's objective. So the objective may be the use case's own calculator or
  a `DecomposedObjective` assembled from a constraint list; a move that reads one
  calculator's state must check which it got.
- **Every start of a multi-start run calls `add_moves`**, each with its own engine and its own
  copy of the problem, and the starts run on parallel threads: the extension must not write to
  state the starts share.
- **An extension belongs to a solution type, not to a file.** School timetabling includes the
  header in its canonical solver, which solves `st::canon::Timetable`; a
  `MoveExtension<st::canon::Timetable>` reaches those engines, and a
  `MoveExtension<st::Timetable>` (inside `st::ext` the plain name `Timetable`) the quickstart
  solver's.

A build includes headers only, so what the use cases' own moves stand on is in headers under
`<ns>/move/custom/` where a build's moves may want it: facility location's shortlists and the
add and pull steps of its swap move (`fl/move/custom/facility_plan.hpp`; the pull step
as a move of its own is `fl/move/custom/open_facility_move.hpp`), tournament scheduling's team-count targets
(`ts/move/custom/team_count_targets.hpp`), employee scheduling's eligible employees per shift
(`es/move/custom/eligible_employees.hpp`) and its window swap move
(`es/move/custom/window_swap.hpp`), and project job scheduling's serial schedule decoder, by
key or in the order of a precedence-feasible list (`serialScheduleInOrder`;
`pjs/move/custom/serial_schedule.hpp`).

A build registers the window swap with options of its own beside the one `Solver::Config`
registers, and the ruin window that shares `employee_window_max_days` there does not change. It
has no access to the calculator's employees with a hard violation, so it passes
`noPenalizedEmployees()` and `noShiftsOf()`, which return an empty list, and every seed shift is a
uniform draw; a getter of its own must return a reference to a list that outlives the call, not a
vector by value. A list given to `serialScheduleInOrder` is checked only in debug builds, so a
list built from outside input is validated first.

This repository registers no extension, so every search is what it is without the extension
point; `tests/test_layout.py` keeps the include in every use case's solver file.

A wheel carries the headers of the engine and of the use cases' models, which
[move libraries](move-libraries.md) are compiled against (`optimaru/_headers.py` lists them), but no
`ext/` directory: what a build adds there does not go out with it. A library that includes another header
of a checkout, a use case's constraints for one, builds in that checkout only.

Builds of 0.18.1 and earlier defined `<ns>::ext::register_moves(engine, config, problem)`, which
the use case's solver called. Nothing calls it any more and a header that still defines it
compiles without its moves: move its body into `add_moves` and register the class.

## Constructions of your own

A use case or a plugin may add construction heuristics to a solution type without changing an
engine file, and let the solve try them across its starts. The engine holds the interface,
[`optimaru::ConstructionExtension<Solution>`](../core/optimaru/construct/construction_extension.hpp),
a list of them per solution type, and the **construction portfolio** that runs them. An
extension adds named constructions to the portfolio it is handed; registration is one line, as
for [move extensions](#a-builds-own-moves), and may sit in the same `<ns>/ext/moves.hpp`:

```cpp
namespace <ns>::ext {
class Constructions final : public optimaru::ConstructionExtension<Problem> {
public:
    void add_constructions(optimaru::ConstructionPortfolio<Problem>& portfolio,
                           const Problem& problem) override {
        portfolio.add("sweep", [](optimaru::Editor<Problem>& editor,
                                  const optimaru::ConstructionSettings& settings,
                                  std::uint64_t seed) { /* place what is unplaced */ });
        portfolio.add_repair<RegretInsertion>("regret");  // a RepairOperator as a construction
    }
};
inline const bool registered = optimaru::register_construction_extension<Constructions>();
}
```

Entry 0 of the portfolio is always the use case's own construction (`set_construction`, or
the start the use case laid out itself, below) or the built-in one; the registered entries
follow in registration order. What the solve does with them is the caller's choice, in
`config.construction`:

| Setting | Default | What it does |
| --- | --- | --- |
| `portfolio` | `"off"` | `"off"`: entry 0 only, and the extensions are not even asked: a solve is the same, draw for draw, whether or not any is registered. `"rotate"`: start `i` of a multi-start run (`run.parallel_solver_count`) uses entry `i mod n`, so one start is entry 0 and the same solve as `"off"` as long as the construction finishes within the time limit (under a portfolio it stops there; with `"off"` it runs to the end). `"best"`: every start runs every entry from the same start, while the budget lasts, and keeps the one with the best score (the earlier entry on ties). |
| `portfolio_seconds` | `0` | `"best"`: the wall time all entries of one start may take together; `0` is a tenth of `stop.time_limit_seconds`. Entry 0 always runs in full (only a stop request or the time limit tell it to stop); when the budget is spent, the entry running is told to stop (below) and the rest are skipped. The built-in completion of what that entry left is not cut by the budget (only by a stop request or the time limit), so it can run past the budget. How many entries fit depends on the clock, so `"best"` is not reproducible for a seed, even with a step limit; `"rotate"` is, as long as the construction finishes within the time limit (it stops there). A `portfolio_seconds` long enough for every entry to finish makes `"best"` repeat too, as long as the entries themselves use only their seed. |

A construction places what the solution has unplaced, through the editor, like
`set_construction`'s (above). What a portfolio entry can count on:

- **It runs only on a start nobody seeded.** A warm start (the caller placed something) runs no
  portfolio. A use case that lays out its start itself before the engine (knapsack, max cut,
  quadratic assignment, bin packing, box sizing, container loading, assembly line balancing,
  semiconductor scheduling, employee scheduling's day-aware seed, pickup and delivery's pair
  construction) sets `settings.construction.prebuilt` when that start is its own (on nested
  starts through `SolverConfigBase::construction_prebuilt`):
  the entries other than the first then begin from it with every non-pinned value (assignment
  shape) or every element (sequence shape) unplaced.
- **What it leaves is finished for it.** The built-in construction places whatever an entry
  left unplaced, so every candidate is complete. That completion stops scanning on a stop
  request or the time limit (not on the `"best"` budget) and then places the rest without a
  scan: into the unassigned list where the use case has one, else at the ends of the lists in
  turn (sequence shape), or the first value (assignment shape); such a result can break hard
  constraints, so give the solve the time its construction needs. An entry that leaves most of a
  large plan unplaced therefore costs at most the time the solve has. The built-in entry 0 stops the
  same way; with the portfolio `"off"` the built-in construction is not told to stop and runs to
  the end, as before. A sequence use case whose elements are linked (pickup and delivery
  pairs, precedence, an element bound to one list) names its pool in its traits
  (`static int unassigned_list(const Solution&)` in `SolutionTraits`), or a stopped construction
  may split them across lists.
- **It can stop.** `settings.stop_requested` (set for every construction when the time limit is not 0) answers true once the
  solve was asked to stop, reached its time limit or, with `"best"`, spent the budget; a
  construction that loops long asks it every so often and returns. `settings.solve` and
  `settings.nearby` are the solve's settings and nearby lists. `seed` is the start's seed.
- **Every start runs its own copy at the same time**, as with `set_construction`: what an entry
  refers to by reference or pointer must be safe to use concurrently, and `add_constructions`
  must not write to state the starts share.
- **A repair is a construction too.** `portfolio.add_repair(name, make)` (or
  `add_repair<Repair>(name)`) offers a [`RepairOperator`](#a-repair-of-your-own) as a
  construction: `make` makes a fresh one for every run, and its `recreate` gets every unplaced
  element or entity at once, as after a ruin of everything, with a `GreedyRepair` and an element
  index built for the run. One heuristic so serves both roles; register the same class with
  `engine.add_repair_operator(...)` in a move extension's `add_moves` to use it as a repair.

`run_construction_portfolio(editor, settings, nearby, own, built)` runs a portfolio by hand;
`Solver::solve` calls it, and so may a use case that solves without the engine's `Solver`.
This repository registers no construction extension. Where a use case lays out its start
before the engine without marking it, a portfolio sees a warm start and runs entry 0 only:
vehicle routing's group construction on a constraint list, and pickup and delivery's pair
construction on its constraint-assembly and plugin paths.

## A build's own run settings and search hooks

A build of the engine may carry settings of its own through every solve and look in on
the search, without changing an engine file. It puts two headers on the include path;
this repository has neither, so the engine compiles to exactly what it is without them.

`optimaru/ext/run.hpp`, included by `core/optimaru/settings.hpp`, defines in
`optimaru::ext`:

| Name | Called | What it does |
| --- | --- | --- |
| `RunExtension` | a member, `extension`, of `RunSettings`, of `SolverConfigBase` and of food packaging's `Config` | the build's settings; `settings_from` copies it, so every start of every use case carries it |
| `StartGroup(const RunExtension&, int starts)` | once per multi-start run, before the starts (`Solver::solve_multistart`, `solve_parallel_starts`) | the run's state, shared by its starts |
| `StartGroup::enter(RunExtension&, int start)` | on each start's copy of the settings, before it runs | tells the start where it is |
| `StartGroup::leave(int start)` | when the start returned or threw, also when it never reached the search | a start whose thread could not be created neither enters nor leaves: the run's stop flag is raised instead, so a hook that waits for the other starts must also poll `interrupted` |
| `StepHook<Snapshot>(const RunExtension&)` | at the beginning of every search (`Solver::run`), before any early return | its destructor sees every end of the search |
| `StepHook::due(step)` | at the head of every step, after the stop condition | must be cheap: one branch when idle |
| `StepHook::exchange(best, best_score, interrupted)` | when `due` was true | may replace the best snapshot and its score (returns true): the search then restores it, takes a fresh acceptor and goes on from it as from a new best of its own; may wait until `interrupted()` (a stop request or the time limit), and the wait does not count as time without improvement (`StopCondition::pause`) |
| `StepHook::on_new_best()` | after each new best the search found itself | |
| `StepHook::finish(best, best_score)` | when the search ends normally, after the best was put back | |

`optimaru/ext/python_config.hpp`, included by `core/optimaru/python/solver_config.hpp`,
defines `ext::bind_config(cls)`, called at the end of `bind_solver_config` for a `Config` that
carries a `RunExtension` to bind the build's settings on the Python `SolverConfig`. Each one needs a group: the class names them in
a `_optimaru_fields` dict, `{flat name: (group, name)}`, which `grouped`
(`optimaru/_config.py`) reads after `FIELDS`.

With one start there is no `StartGroup`, so a hook has nothing to meet.

## Checklist

Adding a move:

- [ ] `MoveOperator` that writes only through `ctx.editor` and undoes exactly, or a `BatchMove` or
      `ListBatchMove`
- [ ] registered in `solver.cpp` (not lost to `solve_multistart`)
- [ ] `Solver::Config` switch, bound in `bindings.cpp`, declared in `_core.pyi`
- [ ] a `ScoreChecks::Full` solve in the C++ tests
- [ ] evidence that it helps, documented in the use case's guide

Adding a cost:

- [ ] `score/constraint/<subject>_cost.hpp` with `kDefaultWeight` / `kDefaultLevel`
- [ ] included and emplaced in `constraints.hpp`
- [ ] if on by default: the same cost in the full recompute, `score_calculator.cpp` (vehicle routing has none)
- [ ] Python spec, default instance, `_DEFAULTS`, `__all__`
- [ ] C++ plugin test, Python spec tests, the reference scorer where there is one
- [ ] guide tables, stubs, notebook; the CP-SAT counterpart in external-solver
