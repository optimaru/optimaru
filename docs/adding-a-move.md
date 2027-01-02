# Adding a move

## First, check the built-in moves

A solution has one of two shapes: **assignment** (each entity has one value) or **sequence** (each
list holds elements in order). The engine already draws these moves:

| Shape | Moves |
| --- | --- |
| assignment | change, swap |
| sequence | relocate, swap, 2-opt, Or-opt, 2-opt\* tail swap, CROSS-exchange |
| both | ruin and recreate; descent where the use case enables it |

Python sets their weights in `config.moves` (`config.moves.swap_weight`) and the strategies' shares in
`config.strategies`; C++ sets them in `settings.moves` (`MoveMix`) and `settings.strategies`.
A use case's own moves are switched in `config.custom_moves`. Try a reweighting first. Write a move
when the step you want is none of these, such as "empty the lightest bin".

## 1. Write the operator

Put one move per header in `optimaru/<uc>/cpp/<ns>/move/custom/`. Choose the base class:

| The move | Base class | You write |
| --- | --- | --- |
| only gives entities new values | [`BatchMove`](../core/optimaru/move/custom/batch_move.hpp) (assignment) | `propose()` |
| only gives lists new contents | [`ListBatchMove`](../core/optimaru/move/custom/list_batch_move.hpp) (sequence) | `propose()` |
| needs the score between its writes, or `ctx.nearby` and `ctx.element_list` | [`MoveOperator`](../core/optimaru/move/custom/operators.hpp) | `apply()` and `undo_last()` |

**`BatchMove`.** The engine scores, writes and undoes what you propose:

```cpp
class MyMove final : public optimaru::BatchMove<MyProblem> {
public:
    const char* name() const override { return "myMove"; }

    // Append entities and their new values. False: no move is possible right now.
    bool propose(const MyProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        // ... pick entity and value, using rng only ...
        changes.push_back({entity, value});
        return true;
    }
};
```

Name each entity at most once. To compare several proposals and make the best one, override
`candidates(problem, rng)`: it returns how many to compare (1 by default; 0 means no move).
Examples: [`close_facility_move.hpp`](../optimaru/facility_location/cpp/fl/move/custom/close_facility_move.hpp),
[`smart_class_swap_move.hpp`](../optimaru/school_timetabling/cpp/st/move/custom/smart_class_swap_move.hpp)
(with `candidates()`).

**`ListBatchMove`.** `propose()` appends each list that changes, once, with everything it holds
afterwards. Together the lists must hold the elements they held before:

```cpp
bool propose(const MyPlan& plan, std::mt19937_64& rng,
             std::vector<optimaru::ListChange>& changes) override {
    // ... pick a list and what it holds afterwards, using rng only ...
    changes.push_back({list, elements});
    return true;
}
```

A step costs the length of the lists it names, so a small change in long lists is faster as a
`MoveOperator`.

**`MoveOperator`.** You write and undo:

```cpp
#include <random>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "<ns>/model/domain.hpp"

namespace <ns> {

class MyMove final : public optimaru::MoveOperator<MyProblem> {
public:
    const char* name() const override { return "myMove"; }

    bool apply(optimaru::OperatorContext<MyProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const MyProblem& problem = ctx.editor.solution();  // read freely, never write
        // ... pick entity e and its new value v, using rng only ...
        entity_ = e;
        previous_ = problem.entities[e].value;
        ctx.editor.assign(e, v);
        entities.push_back(e);  // what the move touched (tabu search reads it)
        return true;
    }

    void undo_last(optimaru::OperatorContext<MyProblem>& ctx) override {
        ctx.editor.assign(entity_, previous_);
    }

private:
    int entity_ = -1;
    int previous_ = -1;
};

}  // namespace <ns>
```

Examples: [`order_consolidate_move.hpp`](../optimaru/order_picking/cpp/op/move/custom/order_consolidate_move.hpp)
(lists), [`team_count_move.hpp`](../optimaru/tournament_scheduling/cpp/ts/move/custom/team_count_move.hpp)
(assignment).

The contract. The first three rules hold for all three base classes, the rest for `MoveOperator`:

- **Use only `rng`**, through the helpers of `optimaru/utils/random.hpp`. The standard library's
  distributions differ between platforms.
- **Leave pinned entities alone.**
- **Leave the plan as complete as it was.** An entity that has a value keeps one, and every element
  stays in one list. The score often does not show this mistake. A move that is about leaving
  entities out overrides `may_unassign()` to return true.
- **Write only through `ctx.editor`**: `assign(entity, value)`; `insert(list, position, element)`,
  `remove(list, position)`, `reverse(list, first, last)` (`last` included); or edit a list directly
  between `begin_list_edit(list)` and `end_list_edit(list)`. Any other write leaves the score stale.
- **Put several writes in one batch**: `ctx.editor.begin_batch()`, then `end_batch()`.
- **Return `false` only when nothing changed.** A small move then takes the step.
- **Undo exactly.** `undo_last()` runs at most once per `apply()`, before any other call. It must not
  read the score.
- **Stop when asked.** A long move asks every few hundred evaluations. The pointer may be null:
  `if (ctx.stop_requested && (*ctx.stop_requested)())`.

For the sequence shape, `ctx.element_list[e]` and `ctx.element_position[e]` say where element `e` is
(`-1`: in no list). `ctx.nearby` holds each entity's nearest neighbours when the use case sets
`settings.selection.nearby.distance`, or `.position` when the distance is a difference of two numbers.
`.position` wins when both are set. A move that learns from its results overrides
`outcome(MoveOutcome)`.

## 2. Register it

In **bin packing** the build registers every move in `move/custom/` and gives it a switch, so there is no
line to add in steps 2 and 3. The header names the move after its file (`my_move.hpp` holds `MyMove`) and
says what the switch is:

```cpp
static constexpr const char* kSetting = "my";        // config.custom_moves.my
static constexpr bool kDefaultOn = false;
static constexpr const char* kDescription = "...";   // the text in _core.pyi
```

A move that reads other settings has a static `from(config)` that makes it, as
[`trade_move.hpp`](../optimaru/bin_packing/cpp/bp/move/custom/trade_move.hpp). `uv sync` also writes the
switch into `_core.pyi`: commit that file with yours. In the other use cases, do the following.

Add it to `registerMoves()` in `optimaru/<uc>/cpp/<ns>/solver.cpp`. A use case without that function
gets one, called right after it builds its `optimaru::Solver`:

```cpp
if (config.my_moves) engine.add_move_operator(std::make_unique<MyMove>());
```

The use case's moves share `config.custom_moves.share` of the steps that the strategies leave. With
`n` moves of weight 1, each takes `1 / (n + 1)` of that share and small moves take the rest. The second
argument is the weight (finite and not negative, or `std::invalid_argument`):

```cpp
engine.add_move_operator(std::make_unique<MyMove>(), 0.25);
```

Shares stay fixed unless the use case sets `move_selection.adaptation`
([Move choice](how-it-solves.md#6-move-choice)).

**Multi-start.** An operator belongs to one `optimaru::Solver`, and `engine.solve_multistart(...)`
does not pass it on to its starts. Use `optimaru::solve_parallel_starts`
([`solver_config.hpp`](../core/optimaru/solver_config.hpp)) instead: each start builds its own solver
and registers its own operators, as in
[`alb/solver.cpp`](../optimaru/assembly_line_balancing/cpp/alb/solver.cpp). If the `solver.cpp` you are
in calls `engine.solve_multistart(...)`, switch it before you add a move.

With `solve_parallel_starts`:

- the function each start runs must set `candidate.score` also when the search was stopped early;
- a solver overload that takes a calculator must call `engine.share_stop_flag(config_.stop_flag)`;
- the first start to reach the target score stops the others, and the best of all starts wins.

## 3. Expose a switch (recommended)

1. A field in the use case's `Solver::Config`: `bool my_moves = true;`.
2. Its binding in `bindings.cpp`, under its group and name in Python:
   `.def_readwrite("custom_moves.my", &Solver::Config::my_moves)`.
3. Its line in `optimaru/<uc>/_core.pyi`, under `class CustomMoves`.

Python then has `config.custom_moves.my`. Limits, seed, parallel starts, ruin and recreate, and
acceptance come from the shared bases in `solver_config.hpp`, so do not add them. A number a move reads
is a field of its own, as bin packing's `custom_moves.empty_bin_candidates`.

## 4. Test it

- **Contract.** Solve once with `config.score_checks = optimaru::ScoreChecks::Full` in C++, or
  `solve(..., full_assert=True)` in Python. A stale score throws `ScoreMismatchError` (Python:
  `RuntimeError`). An entity left out, a pinned one moved, a change before `return false` or an
  inexact undo throws `std::logic_error` with the move's name. Building every file with
  `-DOPTIMARU_CHECK_WRITES` also refuses writes out of range.
- **Undo.** Apply and undo on a small instance, then compare the solution and the score.
- **Value.** Compare the same seeds and budget with the move on and off. `benchmarks/<slug>/` is the
  place for a wider comparison.

## A Kempe chain move

For entities that conflict in pairs when they hold the same value: lessons in one timeslot, matches in
one round, patients in one bed. The engine's
[`KempeChainMove`](../core/optimaru/move/small/kempe_chain.hpp) takes an entity on value `a` and a
second value `b`, follows the conflicts between the entities on `a` and `b`, and swaps the two values
on the whole chain. A solution without conflicts stays without conflicts. Three use cases have one, in
`move/custom/kempe_chain.hpp`: [sports league](../optimaru/sports_league_scheduling/cpp/sls/move/custom/kempe_chain.hpp),
[school timetabling](../optimaru/school_timetabling/cpp/st/move/custom/kempe_chain.hpp) and
[bed allocation](../optimaru/bed_allocation/cpp/ba/move/custom/kempe_chain.hpp).

You write the conflict relation:

```cpp
#include "optimaru/move/small/kempe_chain.hpp"

struct SameClassOrTeacher : optimaru::KempeRelation<Timetable> {
    const std::vector<std::vector<int>>* clashes;  // [lesson] -> lessons it clashes with

    // Append the entities on `value` that conflict with `entity`. Extra ones that
    // do not hold `value` are skipped.
    void neighbours(const Timetable& t, int entity, int value, std::vector<int>& out) const {
        for (int other : (*clashes)[entity])
            if (t.lessons[other].slot == value) out.push_back(other);
    }
};

optimaru::KempeChainSettings kempe;
kempe.max_component = 32;
engine.add_move_operator(
    std::make_unique<optimaru::KempeChainMove<Timetable, SameClassOrTeacher>>(
        SameClassOrTeacher{{}, &clashes}, kempe));
```

`neighbours` must be **symmetric**, and **complete** for the guarantee: a conflict it leaves out can
be created by a swap. Instead of a list of all clashes you can keep the calculator:
`calculator->members_of(value)` is who is on a value now, as in the three use cases above. The optional
parts:

| Member or setting | What it does |
| --- | --- |
| `exchangeable(t, a, b)` | refuses a drawn second value; the move draws again, up to `value_attempts` times |
| `draw_partner(t, a, rng)` or `draw_partner(t, entity, a, rng)` | proposes `b` itself, `-1` for no step. Use it when `exchangeable` would refuse most values; `exchangeable` is then not asked. The form with the entity wins |
| `admit(t, entity, value, other)` | says whether `entity` may move from `value` to `other`; one refusal refuses the step |
| `KempeChainSettings::max_component` | largest chain swapped, 64 by default, at least 1 |
| `KempeChainSettings::value_attempts` | 8 by default, at least 1 |

A chain that reaches a pinned entity is not swapped. The third constructor argument, the move's name,
is not copied: pass a string literal.
[`kempe_chain_test.cpp`](../tests/engine/kempe_chain_test.cpp) shows how to test one.

## A ruin instead of a move

A ruin chooses what a large step removes. The engine removes it, puts it back and adapts how often
the ruin is drawn. Implement `optimaru::RuinOperator<Solution>`:

- `name()`;
- `select_ruin_set(ctx, ruin_count, rng)` returns up to `ruin_count` distinct ids that are assigned
  now, and does not change the solution.

Register it with `engine.add_ruin_operator(...)`, and bind its switch in the `ruin_recreate` group.
Example: employee scheduling's
[`EmployeeHotRuinOperator`](../optimaru/employee_scheduling/cpp/es/move/strategies/ruin_recreate/ruin/employee_hot_ruin_operator.hpp)
(`ruin_recreate.employee_ruin`). Like a move, it belongs to one solver
([Multi-start](#2-register-it)).

## A repair of your own

A repair puts back what a ruin removed. The engine's own is a greedy or regret-k insertion. Implement
`optimaru::RepairOperator<Solution>`
([`repair_pool.hpp`](../core/optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp)) with
`name()` and `recreate(ctx, ruined, rng)`, and register it with `engine.add_repair_operator(...)`.
Every ruin and recreate then draws one ruin and one repair, and learns from the result of both.

`recreate` must:

- put back **every** id in `ruined`, also an entity that had no value before;
- write a sequence through `ctx.index` (`ctx.index.insert_at(ctx.editor, list, position, element)`)
  and an assignment through `ctx.editor.assign`;
- when `ctx.stop_requested` answers true, finish with
  `ctx.greedy.recreate(ctx.editor, rest, rng)`.

`ctx.greedy` is the engine's repair: `insert_cheapest` places one element, and `excluded_list_for(e)`
names the list `e` must not go to. A repair keeps no undo log. `ScoreChecks::Full` checks it after
every draw. Like a move, it belongs to one solver ([Multi-start](#2-register-it)).

## A ruin and a repair as one move

When one repair is written for one ruin, register the pair as a move of its own:

```cpp
engine.add_ruin_recreate_move("myStrings",
                              std::make_unique<optimaru::SisrRuin<Problem>>(10, 8),
                              std::make_unique<MyRepair>(problem),
                              optimaru::RuinSize::mean(12.0), weight);
```

- **Share.** `weight` (default 1) counts as for `add_move_operator`, within
  `config.custom_moves.share`, or `library_share` in a [move library](move-libraries.md).
  `strategies.ruin_recreate_weight` does not affect it.
- **Size.** `RuinSize::up_to(n)` draws 1 to `n`. `RuinSize::mean(m)` removes `m` on average: 1 to
  `2m - 1` by default, or the ruin's own rule (`SisrRuin` does this, within the `max_string_removals`
  and `max_string_size` of its constructor). Both need at least 1. A ruin takes at most one less than
  there are candidates. `ruin_recreate.max_ruin_count` does not apply.
- **Pools.** Neither operator joins the pools of `add_ruin_operator` and `add_repair_operator`, and
  the pair does not learn.
- **Undo.** The engine undoes from a snapshot.

A pair belongs to one solver. Register it from a [move extension](build-extensions.md#a-builds-own-moves) or on each
start's solver.

## Construction instead of search

To change the initial solution, take the first that is enough:

1. **Order.** Set `settings.construction.difficulty = [&](int entity) { ... }`. Entities are placed in
   decreasing order of it.
2. **Your own start.** Place some or all entities before you call the engine. It keeps them and places
   the rest. Set `settings.construction.prebuilt = true` when the start is yours and not the
   caller's, so that a [portfolio](build-extensions.md#constructions-of-your-own) can replace it.
3. **Your own construction**, in place of the engine's:

```cpp
solver.set_construction([](optimaru::Editor<Solution>& editor,
                           const optimaru::ConstructionSettings& settings, std::uint64_t seed) {
    // place what is unplaced, through the editor
});
```

A construction:

- places only what is unplaced, so that a warm start keeps its placements. The engine places what it
  leaves; `first_fit` and `cheapest_insertion` in `core/optimaru/construct/` can be called too;
- draws only from a `std::mt19937_64` made from `seed`, through `optimaru/utils/random.hpp`;
- asks `settings.stop_requested` now and then in a long loop, and returns when it answers true. It can
  be empty, so test it first:
  `if (settings.stop_requested && settings.stop_requested())`;
- runs on every start's thread at once, each with its own copy of the lambda. What it refers to must
  be safe to read concurrently.

When the time limit passes during construction, the engine places the rest without looking for the best
place, and the result can break hard constraints. With `solve_parallel_starts`, register the
construction on each start's solver.

## A stop rule of your own

First check `config.stop`: time, steps, time or steps without a new best, target score. For any other
rule, write a [`StopCriterion`](../core/optimaru/stop/stop_criterion.hpp):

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

- It is asked once per step, after the built-in limits.
- `state.now` is refreshed every 64 steps, so a rule on time can fire up to 63 steps late.
- In a multi-start run the factory runs on each start's thread, and a criterion ends only its own
  start.
- Override `progress()` to drive the cooling of simulated annealing. It must rise steadily from 0
  to 1.
- With `solve_parallel_starts`, add it on each start's solver.
