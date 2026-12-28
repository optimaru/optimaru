# Extending a build

Moves, constructions, constraints and settings that a build of optimaru adds without changing a file of this
repository. The Enterprise edition is made this way.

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
- **The rules of [a construction](adding-a-move.md#construction-instead-of-search) apply** to each entry: place only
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

## Constraints beyond the default assembly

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
