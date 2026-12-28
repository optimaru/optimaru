# Extending a use case

This is the reference for adding a move, a cost, a ruin, a repair or a construction in C++ to one of
the 24 use cases under `optimaru/`. You need it when you change the source of optimaru and build it.

New to this? Start with the tutorial, [Extending, step by step](extending-step-by-step.md), or follow
one constraint into one use case in `use-cases/<slug>/extending.md`, such as
[bed allocation's](use-cases/bed-allocation/extending.md). A move for an installed optimaru needs no
source: [Moves of your own in C++](move-libraries.md). A problem that is none of the use cases starts in
Python: [Modeling your own problem in Python](modeling.md).

| You need | Section |
| --- | --- |
| The whole job in a few lines | [In short](#in-short) |
| A file, a build, a test run | [Where things are](#where-things-are), [The edit, build, test loop](#the-edit-build-test-loop) |
| A move | [Built-in moves](#first-check-the-built-in-moves), [write it](#1-write-the-operator), [register it](#2-register-it), [switch](#3-expose-a-switch-recommended), [test](#4-test-it) |
| A swap over a chain of conflicts | [A Kempe chain move](#a-kempe-chain-move) |
| A large step: what it removes, how it is put back | [Ruin](#a-ruin-instead-of-a-move), [repair](#a-repair-of-your-own), [both as one move](#a-ruin-and-a-repair-as-one-move) |
| Another initial solution | [Construction instead of search](#construction-instead-of-search); several of them: [Constructions of your own](#constructions-of-your-own) |
| Another end of a solve | [A stop rule of your own](#a-stop-rule-of-your-own) |
| A constraint, and its rules, base classes and speed-ups | [2. The component](#2-the-component) |
| A constraint that is on by default | [4. The full recompute](#4-the-full-recompute-on-by-default-costs-only) |
| Additions in a build, with no file of this repository changed | [Moves](#a-builds-own-moves), [constraints](#constraints-beyond-the-default-assembly), [settings and hooks](#a-builds-own-run-settings-and-search-hooks) |
| New include paths for code from 0.19.1 or earlier | [Moved headers](#moved-headers) |

`<uc>` is a use case's package name (`vehicle_routing`), `<ns>` its C++ namespace (`vrp`), `<slug>`
its folder in the docs (`vehicle-routing`).

## In short

A cost and a move are independent of each other, and neither changes the engine in `core/`. Two draft
pull requests show all the files of one each: [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) and
[Example of adding a move](https://github.com/optimaru/optimaru/pull/377).

**A cost** that callers opt in to:

1. Write the component in `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`
   ([details](#2-the-component)).
2. In `optimaru/<uc>/cpp/<ns>/constraints.hpp`, include it and add `assembly.emplace<MyRuleCost>();`
   to `defaultConstraints()` ([details](#3-add-it-to-the-assembly)).
3. Write the Python spec in `optimaru/<uc>/_constraints/my_rule_cost.py` and list it in
   `optimaru/<uc>/constraints.py` ([details](#5-the-python-spec)).
4. Add [tests](#6-tests) and the [docs row](#7-docs-and-the-cp-sat-comparison).

Python then picks it with `solve(problem, constraints=get_constraints([..., MyRuleCost(weight=5)]))`.
`constraint_costs`, `recommend_placements` and `explain_placements` show it with no further step.

**A move:**

1. Write the operator in `optimaru/<uc>/cpp/<ns>/move/custom/<name>.hpp`
   ([details](#1-write-the-operator)).
2. Add one line to `registerMoves()` in `optimaru/<uc>/cpp/<ns>/solver.cpp`:
   `if (config.my_moves) engine.add_move_operator(std::make_unique<MyMove>());`
   ([details](#2-register-it)).
3. Give it a [switch](#3-expose-a-switch-recommended), so that Python can write
   `config.custom_moves.my = False`.
4. [Test it](#4-test-it).

## Where things are

| What | Where |
| --- | --- |
| Problem facts, decision, `SolutionTraits`, score type | `optimaru/<uc>/cpp/<ns>/model/domain.hpp` |
| Settings, construction, the use case's moves (`registerMoves()`) | `optimaru/<uc>/cpp/<ns>/solver.hpp`, `solver.cpp` |
| One file per constraint | `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp` |
| The default constraint set (`defaultConstraints()`) | `optimaru/<uc>/cpp/<ns>/constraints.hpp` |
| The full recompute | `optimaru/<uc>/cpp/<ns>/score/calculation/score_calculator.cpp` |
| The Python module `optimaru.<uc>._core`, and its stub | `optimaru/<uc>/cpp/bindings.cpp`, `optimaru/<uc>/_core.pyi` |
| Constraint specs | `optimaru/<uc>/constraints.py`, `optimaru/<uc>/_constraints/` |
| Python models (`to_core()`, `from_core()`) | `optimaru/<uc>/models.py` |
| Python shared by the use cases | `optimaru/_constraint.py`, `_solve.py`, `_models.py`, `_config.py`, `_api.py` |
| Tests | `tests/<uc>/cpp/<ns>_test.cpp`, `tests/<uc>/cpp/<ns>_plugin_test.cpp`, `tests/<uc>/test_*.py` |
| Guide | `docs/use-cases/<slug>/README.md`, `python.md` |

The score type is `optimaru::Score`, or `optimaru::HardMediumSoftScore` where there is a medium level.
The bindings use the engine's helpers: `opy::bind_score`, `opy::bind_solver_config`,
`opy::bind_constraints` and `opy::solve_with_constraints`. The last one makes one `Solver` per start,
so the `Solver` needs a constructor from its `Config` and a `config()` that returns it.

Exceptions:

- **School timetabling** has its default set in `buildDefaultSet()` of
  `st/canonical_constraints.hpp`, its solver in `canonical_solver.cpp`, its constraints in
  subfolders of `st/score/constraint/`, and its plugin tests in `st_canonical_plugin_test.cpp`.
- **Employee scheduling** has only `es_plugin_test.cpp`, and a second set of opt-in constraints with
  parameters, `catalogConstraints()`, built by the factory in its `bindings.cpp`.
- **Assembly-line balancing** lists its default set in `forEachDefaultConstraint()` of
  `alb/constraints.hpp`.

[How a solve runs, in the code](how-it-solves.md) names the engine file of each step of a solve.

## The edit, build, test loop

From the repository root:

```sh
cmake -B build -DOPTIMARU_USE_CASES=<uc> && cmake --build build -j
ctest --test-dir build --output-on-failure      # the engine tests and <uc>'s C++ tests

export OPTIMARU_USE_CASES=<uc>                  # keep it exported for the test run too
uv sync                                         # builds optimaru.<uc>._core in place
uv run pytest -q tests/<uc>
```

- `uv sync` rebuilds when a `.cpp` or `.hpp` under `optimaru/` changes. If `_core` is stale, run
  `uv sync --reinstall-package optimaru`.
- The extensions are built in place, so every environment that installs this checkout shares them.
  With `OPTIMARU_USE_CASES` set, the other use cases keep their old binaries. After a change in
  `core/`, run `uv sync` without the variable before you test other use cases.

## Adding a move

### First, check the built-in moves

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

### 1. Write the operator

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
[`smart_class_swap.hpp`](../optimaru/school_timetabling/cpp/st/move/custom/smart_class_swap.hpp)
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

### 2. Register it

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
[`alb/solver.cpp`](../optimaru/assembly_line_balancing/cpp/alb/solver.cpp). Task assigning still calls
`solve_multistart`, so switch it before you add a move there.

With `solve_parallel_starts`:

- the function each start runs must set `candidate.score` also when the search was stopped early;
- a solver overload that takes a calculator must call `engine.share_stop_flag(config_.stop_flag)`;
- the first start to reach the target score stops the others, and the best of all starts wins.

### 3. Expose a switch (recommended)

1. A field in the use case's `Solver::Config`: `bool my_moves = true;`.
2. Its binding in `bindings.cpp`: `.def_readwrite("my_moves", &Solver::Config::my_moves)`.
3. Its row in `FIELDS` of `optimaru/_config.py`: `"my_moves": ("custom_moves", "my")`. The package does
   not import while a bound field has no row.
4. Its line in `optimaru/<uc>/_core.pyi`, under `class CustomMoves`.

Python then has `config.custom_moves.my`. Limits, seed, parallel starts, ruin and recreate, and
acceptance come from the shared bases in `solver_config.hpp`, so do not add them. Bin packing's
`custom_moves.empty_bin` and `custom_moves.empty_bin_candidates` are a full example with value checks.

### 4. Test it

- **Contract.** Solve once with `config.score_checks = optimaru::ScoreChecks::Full` in C++, or
  `solve(..., full_assert=True)` in Python. A stale score throws `ScoreMismatchError` (Python:
  `RuntimeError`). An entity left out, a pinned one moved, a change before `return false` or an
  inexact undo throws `std::logic_error` with the move's name. Building every file with
  `-DOPTIMARU_CHECK_WRITES` also refuses writes out of range.
- **Undo.** Apply and undo on a small instance, then compare the solution and the score.
- **Value.** Compare the same seeds and budget with the move on and off. `benchmarks/<slug>/` is the
  place for a wider comparison.

### A Kempe chain move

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

### A ruin instead of a move

A ruin chooses what a large step removes. The engine removes it, puts it back and adapts how often
the ruin is drawn. Implement `optimaru::RuinOperator<Solution>`:

- `name()`;
- `select_ruin_set(ctx, ruin_count, rng)` returns up to `ruin_count` distinct ids that are assigned
  now, and does not change the solution.

Register it with `engine.add_ruin_operator(...)`, and put its switch in the `ruin_recreate` group of
`FIELDS`. Example: employee scheduling's
[`EmployeeHotRuinOperator`](../optimaru/employee_scheduling/cpp/es/move/strategies/ruin_recreate/ruin/employee_hot_ruin_operator.hpp)
(`ruin_recreate.employee_ruin`). Like a move, it belongs to one solver
([Multi-start](#2-register-it)).

### A repair of your own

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

### A ruin and a repair as one move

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

A pair belongs to one solver. Register it from a [move extension](#a-builds-own-moves) or on each
start's solver.

### Construction instead of search

To change the initial solution, take the first that is enough:

1. **Order.** Set `settings.construction.difficulty = [&](int entity) { ... }`. Entities are placed in
   decreasing order of it.
2. **Your own start.** Place some or all entities before you call the engine. It keeps them and places
   the rest. Set `settings.construction.prebuilt = true` when the start is yours and not the
   caller's, so that a [portfolio](#constructions-of-your-own) can replace it.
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

### A stop rule of your own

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

## Adding a cost

A constraint is a named component that returns a **raw cost**: positive for a violation, `0` for
none. A reward returns `0` or less. The engine applies the level, the weight and the shaping
(`exponent`, `offset`, `clip`), which a caller can change per solve
([Constraints: names and knobs](use-cases/README.md#constraints-names-and-knobs)).

The steps follow a vehicle routing cost,
[`latency_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/latency_cost.hpp).

### 1. Facts (only if the cost needs new input)

Add the field to `domain.hpp`, read it in `bindings.cpp`, and carry it through `to_core()` and
`from_core()` in `models.py`. Weights, seeds and time limits are not facts of the problem: they belong
to the constraint picks and the solver config.

### 2. The component

Most costs are a **unit constraint**: a function of one unit and its members.

| Shape | Unit | Members |
| --- | --- | --- |
| sequence | one list, such as a vehicle's route | its elements, in order |
| assignment | one value, such as an employee or a bin | the entities that have it, in no set order |

```cpp
#ifndef VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP
#define VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Soft, weight 1: what one unit of raw cost means; when it is 0.
struct MyRuleCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MyRuleCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("myRuleCost", weight, kDefaultLevel) {}

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;  // the list of unassigned visits is not a vehicle
        return 0;                            // the raw cost of route u with visits m
    }
};

}  // namespace vrp

#endif
```

**Names and defaults.** The struct is `<Subject>Cost`, its registry name the same with a lower-case
first letter, and Python derives `my_rule_cost` from that. Defaults are declared only as
`kDefaultWeight` and `kDefaultLevel`.

**Rules for every constraint:**

- `cost()` reads only its arguments and the problem's facts. Fields computed from the plan (arrival
  times, the score) are out of date while a move is tried. Build lookup tables in
  `on_reset(solution)`.
- It returns the same double for the same input, and does not read its own weight, level or shaping. A
  caller may pick one constraint twice, and the engine computes the raw cost once for both.
- A hard cost is a whole number: the engine rounds it per unit.
- A reward sets `reward = true;` in the constructor. It cannot be hard.
- If the raw cost of a non-reward can be negative on some data, override
  `raw_cost_can_be_negative(solution)`. The solve then refuses it on a hard level
  (`SignedCostLevelError`).
- `level_flippable = false;` keeps callers from changing the level.

**Choose a base class.** Each use case's `score/constraint/common.hpp` has its own unit base. The
engine's bases and helpers are in [`score/constraint/`](../core/optimaru/score/constraint/):

| The cost | Use | Example |
| --- | --- | --- |
| depends on one unit | `UnitConstraint` (`unit_constraint.hpp`) | vehicle routing's above |
| depends on a unit's load (demand over capacity) | `LoadConstraint` with `UnitLoads` (`unit_loads.hpp`): write `load_cost(solution, unit, load)`. A unit without members costs 0 and is not asked | [`facility_capacity_cost.hpp`](../optimaru/facility_location/cpp/fl/score/constraint/facility_capacity_cost.hpp) |
| belongs to no single unit (a count, a balance) | `GlobalConstraint` (`global_constraint.hpp`): keep totals in `reset()` and `on_unit_changed()`, return them in `cost()` | [`mandatory_items_cost.hpp`](../optimaru/knapsack/cpp/ks/score/constraint/mandatory_items_cost.hpp) |
| the same, kept from joins and leaves (assignment) | `MemberChangeGlobalConstraint`: write `on_member_changed()`, exactly reversible | [`cut_weight_cost.hpp`](../optimaru/max_cut/cpp/mc/score/constraint/cut_weight_cost.hpp) |
| shares its totals with other constraints | `ContextGlobalConstraint` with a `ResetOnceContext` (`context_global.hpp`) | [`occupancy.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/occupancy.hpp) |
| counts members that overlap on a resource over time | `OccupancyGrid` (`occupancy_grid.hpp`): `join()` and `leave()` return the pairs made or broken | bed allocation's `NightOccupancy` |
| charges an uneven spread | `unfairnessFromAggregates` (`fairness.hpp`), on the sum and the sum of squares; six significant figures | [`shift_count_imbalance_cost.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/shift_count_imbalance_cost.hpp) |
| charges runs of consecutive positions | `RunRows` (`run_rows.hpp`): `change()`, `preview_move()` | `TeamSideRunConstraint` in [`sls/.../common.hpp`](../optimaru/sports_league_scheduling/cpp/sls/score/constraint/common.hpp) |
| keeps a group in one list (sequence) | `GroupPlacement` (`group_placement.hpp`) | [`visit_group_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_group_cost.hpp) |

**A shared context.** The context derives from `optimaru::ResetOnceContext`, names its key in `kKey`,
and rebuilds in `resetOnce(solution)` or `resetOnce(solution, members_per_unit)` behind
`claimReset()`. A `ContextGlobalConstraint<Solution, Context>` only writes `cost()` from `context()`. A
unit constraint binds the context with `optimaru::shared_context_as<Context>()`. The solver reaches it
with `DecomposedObjective::shared_context<Context>()`, which returns `nullptr` when no global uses it.

**Make it faster.** All of these are optional. Each one is a promise the engine relies on, and
`ScoreChecks::Full` compares the deltas and previews with the applied score.

Assignment shape:

| Override | What you promise | What you gain |
| --- | --- | --- |
| `supports_delta()`, `delta_cost()` | exactly `cost(with the entity) - cost(without it)`; skip the entity itself if it is in the members | a change does not evaluate the whole unit |
| `cost_is_constant_time()` | `cost()` does not loop over the members | a move of many entities asks `cost()` once per unit |
| `sums_member_facts()` | the cost is a sum of one term per member, `delta_cost()` is that term, and it never reads the plan | one table for all such constraints, so ten cost a move what one does. Not used with shaping, for a hard term that is not whole, or above 2^21 entity-unit pairs (50 MB per start). Example: `PerStayConstraint` in [`ba/.../common.hpp`](../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp) |
| `supports_change_preview()`; a global also writes `change_preview_cost(solution, entity, from_unit, to_unit)` | the delta does not read the entity's own assignment, which still holds the old value | rejected changes are never written. Example: `DayOverlapConstraint` in [`mnt/.../common.hpp`](../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp) |
| `supports_batch_preview()`; `batch_delta_cost(solution, unit, members, batch)`, or for a global `batch_preview_cost(solution, moves, count)` | the default adds up `delta_cost()`: right only when the members' deltas do not depend on each other | the same for swaps and `BatchMove`s |
| `on_member_moved()` (global) | the same result as the leave and the join | one pass per move. Example: [`flow_distance_cost.hpp`](../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp) |
| `raw_source()` (global) | the address of an `int64` total that is always current, with sign 1 or -1; not a total refreshed in `cost()` | the score is summed without calling the globals. With the context's `preview_moves(moves, count)`, previews are too. Example: [`lesson_pairs.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/quickstart/lesson_pairs.hpp) |
| `violation_source()` | the violated places, kept in a `ViolatedKeys` ([`violation_source.hpp`](../core/optimaru/score/constraint/violation_source.hpp)) | guided moves find an entity behind a hard violation (`violating_entity(rng)`) |

Previews are all or nothing: one constraint with a non-zero weight that does not support them makes the
engine apply and undo each trial. So does a compiled delta group (employee scheduling), for batches
only.

Sequence shape:

| Override | What you promise | What you gain |
| --- | --- | --- |
| `supports_piecewise_preview()`, `piecewise_cost()` | the cost of a list given as pieces of the current lists | a trial does not build the list |
| `supports_preview()` and its preview methods (global) | the cost after the previewed lists | one global without it makes the engine apply and undo every trial |
| `tells_alike_lists_apart()` returns false | the cost reads nothing of a list that the traits' `lists_alike(solution, a, b)` does not compare, such as its id | only one empty list of each kind is tried. All constraints must agree |
| `preview_term()`; for a global `preview_part_term()` or `costs_nothing()` | the cost is a whole-number term of a shared context | one call per list for all of them. Contract: [`shared_constraint_context.hpp`](../core/optimaru/score/constraint/shared_constraint_context.hpp); example: [`route_sums.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp) |

A context that prices candidate lists keeps each answer in a `PreviewSlots<T>`
([`trolley_loads.hpp`](../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp)).

Either shape:

| Override | What you promise |
| --- | --- |
| `scoped_units()` | the listed units are the only ones that can cost anything |
| `reported_units()` | the units `constraint_costs()` reports. List the wider set here when `scoped_units()` leaves out units whose cost is always 0: with `clip=False` an offset is charged on every unit |
| `idle_at_weight_zero()` (global) | only this `cost()` reads its totals, and `reset()` rebuilds all of them. At weight 0 it is then sent no changes |
| `hears_member_changes()` (context), `notified_through_context()` (global) | the context is told each change once, and the global reads only the context |

Employee scheduling can also describe a rule to a move that builds a worker's row day by day:
`DescribesRow` in
[`row_rules.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/row_rules.hpp). No move in
this repository reads it.

### 3. Add it to the assembly

Include the header in `constraints.hpp` and add one line to `defaultConstraints()`, in catalog order:

```cpp
assembly.emplace<MyRuleCost>();
```

Python can pick what this assembly holds. The [exceptions](#where-things-are) are employee
scheduling's second catalog, `disruption_cost`, which every use case builds from its pick, and
[a build's own constraints](#constraints-beyond-the-default-assembly).

| Kind | `kDefaultWeight` | Effect |
| --- | --- | --- |
| Opt-in (right for most new constraints) | `0.0` | scores nothing until a caller gives it a weight. A unit constraint at weight 0 costs a move nothing. Skip step 4 |
| On by default | above 0 | changes every default solve and the published scores. Do step 4 |

A C++ caller edits the assembly by name: `weight()`, `soft()`, `drop()`, all in
[`constraint_assembly.hpp`](../core/optimaru/score/constraint/constraint_assembly.hpp). A constraint may be
added several times with `add_instance()`; `add_repeats()` adds instances of one component that differ only
in their settings, and computes the raw cost once. A name held several times is edited per instance
(`weight(name, instance, w)`, `drop_all(name)`), and its name alone throws. A reward (raw cost <= 0) never
goes to the hard level.

### 4. The full recompute (on-by-default costs only)

`score_calculator.cpp` computes the score of a finished plan from nothing, and `<ns>_plugin_test`
compares the default assembly with it, bit for bit. Add the raw cost there, multiplied by the
component's `kDefaultWeight` (read the constant, do not copy the number). The test fails until both
sides match.

Vehicle routing's covers only its core constraints, but its tests still compare the default assembly
with it, so a new default cost that charges those plans goes there too
([its guide](use-cases/vehicle-routing/extending.md)). For the rest of the change, see
[Turn it on by default](use-cases/bed-allocation/extending.md#5-turn-it-on-by-default) in bed
allocation's guide.

### 5. The Python spec

One class per file, in `optimaru/<uc>/_constraints/my_rule_cost.py`:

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

In `optimaru/<uc>/constraints.py`:

1. import the class;
2. add an instance, `my_rule_cost = MyRuleCost()`;
3. put it in `_DEFAULTS`, at the same position as in `defaultConstraints()`;
4. add both names to `__all__`, which is sorted.

The spec holds no level or weight: they come from `constraint_info()`.

### 6. Tests

- **C++** (`<ns>_plugin_test.cpp`): one case calculated by hand, one that costs 0, and random moves
  under `ScoreChecks::Full` with the constraint picked. Pick it twice in one of them.
- **Python** (`tests/<uc>/test_constraint_specs.py`): update the expected `list_constraints()` and
  `constraint_info()`. Pick the constraint, change its weight and level, and check that
  `constraints.score(constraint_costs(...), picks)` equals the solver's score.
  `tests/test_constraints_contract.py` already checks what all use cases share.
- **Reference scorer**: seven use cases have an independent one in Python,
  `tests/<uc>/reference_<uc>.py`. Add the cost there too.

### 7. Docs and the CP-SAT comparison

- Add the constraint to the table in `docs/use-cases/<slug>/README.md`. It must equal
  `constraint_info()`.
- Update `_core.pyi` and the use case's notebook in `examples/` if they list constraints.
- A cost that is on by default also needs its CP-SAT counterpart in
  [external-solver](https://github.com/optimaru/external-solver). Without it, `benchmarks/<slug>/`
  compares two different objectives.

### Constraints beyond the default assembly

A build can score constraints that the default assembly does not hold. The Enterprise edition scores
the `EnterpriseConstraint` specs this way.

1. Put `<ns>/ext/constraints.hpp` on the include path. Each `bindings.cpp` includes it when it exists.
2. In it, specialize `optimaru::python::ConstraintExtension<Assembly>::add(into, pick)`
   ([`constraint_binding.hpp`](../core/optimaru/python/constraint_binding.hpp)). It is called for each
   pick whose name the default assembly does not hold, and builds the component from the pick's
   `params()`. The engine then applies the pick's level, weight and shaping. Employee scheduling calls
   `es::ext::build` instead.
3. Set `scored_here = True` on the Python spec class. Without it, Python refuses the pick.

With parallel starts, `add` runs once per start and the components score on their own threads, so a
component keeps its state in itself.

## A build's own moves

A build can add moves to any use case without changing a file of this repository. Put
`<ns>/ext/moves.hpp` on the include path; every use case's solver includes it when it exists:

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

`add_moves` can also call `add_ruin_recreate_move`, `add_ruin_operator` and `add_repair_operator`. The
class needs a default constructor ([`move_extension.hpp`](../core/optimaru/move/custom/move_extension.hpp)).

- **Every solver of the solution type gets the moves**, once, before its first solve. The objective may
  be the use case's calculator or a `DecomposedObjective`, so a move that reads one of them checks
  which it has.
- **Every start calls `add_moves`** on its own thread, with its own engine and copy of the problem. Do
  not write to state the starts share.
- **The type decides, not the file.** School timetabling solves `st::canon::Timetable`; its quickstart
  solver solves `st::Timetable`.
- **Settings** come from `engine.settings().run.extension`
  ([below](#a-builds-own-run-settings-and-search-hooks)). The use case's own `Solver::Config` fields do
  not reach an extension.
- **Wheels carry no `ext/` directory**, so these moves stay in the build. To ship a move for an
  installed optimaru, write a [move library](move-libraries.md).

Headers of the use cases' own moves that a build can reuse:

| Header | What it has |
| --- | --- |
| `fl/move/custom/facility_plan.hpp`, `open_facility_move.hpp`, `resite_facilities_move.hpp` | shortlists, the add, pull and settle steps |
| `ts/move/custom/team_count_targets.hpp` | team-count targets |
| `es/move/custom/eligible_employees.hpp`, `window_swap.hpp` | eligible employees per shift, the window swap. Pass `noPenalizedEmployees()` and `noShiftsOf()`; a getter of your own returns a reference to a list that outlives the call |
| `pjs/move/custom/serial_schedule.hpp` | the schedule decoder. `serialScheduleInOrder` checks its list only in debug builds, so validate outside input |

Builds for 0.18.1 and earlier defined `<ns>::ext::register_moves(...)`. It still compiles, but nothing
calls it: move its body into `add_moves`.

## Constructions of your own

A build or a use case can register several constructions, and let a solve try them across its starts.
Register them like [moves](#a-builds-own-moves), in the same header if you like:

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
inline const bool constructions_registered =
    optimaru::register_construction_extension<Constructions>();
}
```

Entry 0 is always the use case's own construction, or the built-in one. Yours follow in the order you
add them. The caller chooses in `config.construction`:

| Setting | Default | What it does |
| --- | --- | --- |
| `portfolio` | `"off"` | `"off"`: entry 0 only. `"rotate"`: start `i` of `run.parallel_solver_count` uses entry `i mod n`. `"best"`: every start runs every entry and keeps the best score, the earlier entry on ties |
| `portfolio_seconds` | `0` | `"best"` only: the time all entries of one start may take. `0` is a tenth of `stop.time_limit_seconds`. Entry 0 is never cut by it; the entry running when it ends is stopped, and the rest are skipped |

- **With a time limit of 0** the construction runs to its end, as with `"off"`. `"best"` then runs the
  other entries only within `portfolio_seconds`, so set it.
- **`"best"` repeats for a seed only when every entry finishes** within `portfolio_seconds`.
  `"rotate"` repeats when the construction finishes within the time limit.
- **The rules of [a construction](#construction-instead-of-search) apply** to each entry: place only
  what is unplaced, ask `settings.stop_requested`, share nothing unsafe between threads. The engine
  places what an entry leaves. `add_constructions` must not write to shared state either.
- **A portfolio runs only on a start nobody seeded.** A start the use case built itself counts as
  unseeded when it sets `settings.construction.prebuilt`; the other entries then begin with everything
  that is not pinned unplaced. Two starts are not marked, so only entry 0 runs: vehicle routing's
  group construction, and pickup and delivery's pair construction when the solve has constraint picks
  or a calculator.
- **Linked elements** (a pickup and its delivery): name the list of unassigned elements in
  `SolutionTraits` (`static int unassigned_list(const Solution&)`). Without it a stopped construction
  can split them across lists.
- **A repair as a construction** gets every unplaced element at once.
  `portfolio.add_repair(name, make)` takes a factory when the repair needs arguments.

`run_construction_portfolio(editor, settings, nearby, own, built)` in
[`construction_extension.hpp`](../core/optimaru/construct/construction_extension.hpp) runs a portfolio
without the engine's `Solver`.

## A build's own run settings and search hooks

A build can carry settings of its own through every solve and look in on the search, for example to
exchange solutions between starts. Put two headers on the include path.

**`optimaru/ext/run.hpp`** defines, in `optimaru::ext`:

| Name | When it is called | Notes |
| --- | --- | --- |
| `RunExtension` | (your settings) | the member `extension` of `RunSettings`, `SolverConfigBase` and food packaging's `Config`; copied to every start |
| `StartGroup(const RunExtension&, int starts)` | once per multi-start run, before the starts | the state the starts share. There is none with one start |
| `StartGroup::enter(RunExtension&, int start)` | before a start runs, on its copy of the settings | |
| `StartGroup::leave(int start)` | when a start returned or threw | a start whose thread could not be created neither enters nor leaves; the stop flag is raised instead |
| `StepHook<Snapshot>(const RunExtension&)` | at the beginning of every search | its destructor sees every end |
| `StepHook::due(step)` | at every step, after the stop condition | keep it to one branch when idle |
| `StepHook::exchange(best, best_score, interrupted)` | when `due` was true | returns true when it replaced the best; the search goes on from it. It may wait, but must poll `interrupted()`. The wait does not count as time without improvement |
| `StepHook::on_new_best()` | after each new best the search found | |
| `StepHook::finish(best, best_score)` | when the search ends normally | |

**`optimaru/ext/python_config.hpp`** defines `ext::bind_config(cls)`, which binds the settings on the
Python `SolverConfig`. Give each one a group in the class's `_optimaru_fields`:
`{flat name: (group, name)}`.

## Moved headers

0.20.0 renamed folders. The old paths have no forwarding headers, so an extension written for 0.19.1 or
earlier changes its includes. File names are the same, and include guards follow the new paths.

In a use case:

| Before | Now |
| --- | --- |
| `<ns>/constraints/` (and its subfolders) | `<ns>/score/constraint/` |
| `<ns>/score/` | `<ns>/score/calculation/` |
| `<ns>/search/moves/` | `<ns>/move/custom/` |
| `<ns>/search/ruin/` | `<ns>/move/strategies/ruin_recreate/ruin/` |

In the engine, under `optimaru/`:

| Before | Now | Files |
| --- | --- | --- |
| `insert/` | `construct/` | `placement.hpp` |
| `insert/` | `analysis/` | `placement_analysis.hpp` |
| `insert/` | `move/strategies/ruin_recreate/recreate/` | `repair.hpp`, `repair_pool.hpp` |
| `score/` | `score/constraint/` | `constraint_assembly.hpp`, `constraint_metadata.hpp`, `context_global.hpp`, `cost_shaping.hpp`, `disruption_cost.hpp`, `fairness.hpp`, `global_constraint.hpp`, `group_placement.hpp`, `member_change_global_constraint.hpp`, `occupancy_grid.hpp`, `preview_pieces.hpp`, `run_rows.hpp`, `shared_constraint_context.hpp`, `unit_constraint.hpp` |
| `score/` | `score/calculation/` | `decomposed_objective.hpp`, `objective.hpp` |
| `search/` | `move/custom/` | `move_extension.hpp`, `operators.hpp` |
| `search/move_mix/` | `move/small/` | `move_draw.hpp`, `move_mix.hpp` |
| `search/` | `move/` | `move_table.hpp` |
| `search/moves/` | `move/small/` | `change.hpp`, `cross_exchange.hpp`, `element_swap.hpp`, `kempe_chain.hpp`, `list_move.hpp`, `movable_entity.hpp`, `or_opt.hpp`, `relocate.hpp`, `swap.hpp`, `two_opt.hpp`, `two_opt_star.hpp` |
| `search/perturbation/` | `perturbation/` | `stagnation_kick.hpp` |
| `search/ruin/` | `move/strategies/ruin_recreate/ruin/` | `count.hpp`, `pool.hpp`, `random.hpp`, `related.hpp`, `removal_gain.hpp`, `route.hpp`, `sisr.hpp`, `worst.hpp` |
| `search/strategies/` | `move/strategies/` | `descent.hpp`, `ejection_chain.hpp`, `granular_local_search.hpp`, `iterated_local_search.hpp`, `route_elimination.hpp`, `strategies.hpp` |
| `search/strategies/` | `move/strategies/ruin_recreate/` | `paired_ruin_recreate_move.hpp`, `ruin_recreate_move.hpp`, `ruin_recreate_step.hpp` |
