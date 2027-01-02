# Moves of your own in C++

When the built-in moves never try a change that your problem needs, write that move in one C++ file and load it into an
installed optimaru. Python compiles the file, and the search draws your move next to its own:

```python
from optimaru import knapsack, moves

config = knapsack.SolverConfig()
config.custom_moves.libraries = [moves.build("knapsack_moves.cpp")]
solution = knapsack.solve(problem, config=config)
```

It works in every use case and for a model of [`optimaru.modeling`](modeling.md), on Linux and macOS
([Limits](#limits)). You need a C++17 compiler: `xcode-select --install` on macOS, the `g++` or `clang` package on
Linux.

Two notebooks go from a problem to a move and measure it: [wedding seating](../examples/custom-seating.ipynb) and
[a rota](../examples/custom-rota.ipynb).

Look first at [the built-in moves](adding-a-move.md#first-check-the-built-in-moves) and at the use case's own, which
`print(config.custom_moves)` lists. If one of them makes your change already, give it more of the steps instead.

| You want | You write | |
| --- | --- | --- |
| entities to take other values | a `BatchMove`: `propose()` | [below](#a-move-that-gives-entities-new-values) |
| lists to change their order or their elements | a `ListBatchMove`: `propose()` | [below](#a-move-on-lists) |
| either, looking at the score on the way | a `MoveOperator`: `apply()` and `undo_last()` | [below](#a-move-that-writes-for-itself) |
| part of the plan taken out and put back your way | a ruin and a repair | [below](#ruins-and-repairs) |

[What a move works on](#what-a-move-works-on) says for each use case whether it has entities or lists.

## A move that gives entities new values

You list the entities to change and their new values; the engine does the rest. This is all of
[`examples/moves/knapsack_moves.cpp`](../examples/moves/knapsack_moves.cpp). An item that requires others breaks a rule
when it goes in alone, so this move puts it in with all it requires:

<!-- tutorial:knapsack -->
```cpp
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "ks/model/domain.hpp"

// Puts an item in together with all it requires, and takes others out until that fits.
class PutInBundle final : public optimaru::BatchMove<ks::KnapsackProblem> {
public:
    const char* name() const override { return "put_in_bundle"; }

    bool propose(const ks::KnapsackProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int count = problem.itemCount();
        std::vector<int> bundle;
        std::vector<bool> in_bundle(count);
        const auto add = [&](int item) {
            if (!in_bundle[item]) bundle.push_back(item);
            in_bundle[item] = true;
        };
        add(optimaru::random_index(rng, count));
        for (std::size_t i = 0; i < bundle.size(); ++i) {  // grows as it goes
            for (int required : problem.items[bundle[i]].requiredItems) add(required);
        }

        std::int64_t weight = problem.totalWeight();
        for (int item : bundle) {
            if (problem.items[item].isSelected()) continue;
            changes.push_back({item, ks::kSelected});
            weight += problem.items[item].weight;
        }
        if (changes.empty()) return false;  // nothing to do this time

        const int first = optimaru::random_index(rng, count);
        for (int i = 0; i < count && weight > problem.capacity; ++i) {
            const int item = (first + i) % count;
            if (in_bundle[item] || !problem.items[item].isSelected()) continue;
            changes.push_back({item, ks::kNotSelected});
            weight -= problem.items[item].weight;
        }
        return true;
    }
};

OPTIMARU_MOVE_LIBRARY(ks::KnapsackProblem, moves, problem) {
    moves.add_move_operator(std::make_unique<PutInBundle>());
}
```

- **Include two headers**: the library's own and the [use case's model](#what-a-move-works-on).
- **`propose()`** adds each entity at most once. Return `false` when there is nothing to do: a built-in move then takes
  the step.
- **`rng`** is the only source of randomness, through
  [`optimaru/utils/random.hpp`](../core/optimaru/utils/random.hpp). `random_index(rng, n)` is a number from 0 to n − 1.
  A solve with a seed then repeats.
- **`OPTIMARU_MOVE_LIBRARY`** makes the file a library; its body adds the moves. `problem` is the problem about to be
  solved, for data you want to prepare once. Its entities may not have values yet.

To try several proposals in one step and keep the best, also write `candidates()`
([`batch_move.hpp`](../core/optimaru/move/custom/batch_move.hpp)).

## A move on lists

You name the lists that change and all that each holds afterwards. This is
[`examples/moves/vehicle_routing_moves.cpp`](../examples/moves/vehicle_routing_moves.cpp):

<!-- tutorial:vehicle-routing -->
```cpp
#include <algorithm>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "vrp/model/domain.hpp"

using Plan = vrp::VehicleRoutePlan;

// A vehicle starts its round at another visit: what came last now comes first.
class StartElsewhere final : public optimaru::ListBatchMove<Plan> {
public:
    const char* name() const override { return "start_elsewhere"; }

    bool propose(const Plan& plan, std::mt19937_64& rng,
                 std::vector<optimaru::ListChange>& changes) override {
        const int vehicle = optimaru::random_index(rng, static_cast<int>(plan.vehicles.size()));
        std::vector<int> visits = plan.vehicles[vehicle].visitIndices;
        const int count = static_cast<int>(visits.size());
        if (count < 2) return false;  // nothing to do this time
        const int first = 1 + optimaru::random_index(rng, count - 1);
        std::rotate(visits.begin(), visits.begin() + first, visits.end());
        changes.push_back({vehicle, visits});
        return true;
    }
};

OPTIMARU_MOVE_LIBRARY(Plan, moves, plan) {
    moves.add_move_operator(std::make_unique<StartElsewhere>());
}
```

Name each list once. Together they must hold what they held before, so a move that takes a visit from one vehicle to
another names both. The engine writes the named lists whole: for a small change to long lists, or to compare several
proposals, write a `MoveOperator`.

## A move that writes for itself

A `MoveOperator` makes the change and takes it back itself. Use it to read the score between writes, or to ask where an
element is and what is near it:

```cpp
const char* name() const override;
bool apply(optimaru::OperatorContext<Solution>& ctx, std::mt19937_64& rng,
           std::vector<int>& moved) override;  // makes the move; `moved` gets what it touched
void undo_last(optimaru::OperatorContext<Solution>& ctx) override;  // puts back what apply() found
```

| In `ctx` | |
| --- | --- |
| `editor.solution()` | the plan as it is now, to read |
| `editor.assign(entity, value)` | writes a value |
| `editor.remove(list, position)`, `insert(list, position, element)`, `reverse(list, first, last)` | write to a list; `last` is included |
| `editor.begin_list_edit(list)`, `end_list_edit(list)` | go around writes you make to a list directly, one list after the other |
| `editor.score()` | the score of what is written so far |
| `element_list[e]`, `element_position[e]` | where element `e` was before the move |
| `nearby.of(e)` | what is near `e`, nearest first. Ask `nearby.enabled()` before: some use cases have no distance |

Every write must go through the editor, which keeps the score right. `undo_last()` runs right after an `apply()` that
is not kept; it restores exactly what `apply()` found and reads no score.

Examples: [on entities](extending-step-by-step.md#8-a-move-of-your-own),
[on lists](../tests/moves/any_solution.cpp). [Adding a move](adding-a-move.md#1-write-the-operator) explains the parts.

## What a move promises

- **It writes only the decision**: an entity's value or a list's elements, no other field of the solution.
- **It leaves the plan as complete as it was.** An entity with a value keeps one, and every element stays in one list.
  A move that is about leaving entities out, where the use case scores that, overrides
  `bool may_unassign() const` to return `true`. Where "none" is a value or a list of its own
  ([see the tables](#what-a-move-works-on)), use that.
- **It leaves pinned entities alone**: those for which
  `optimaru::entity_is_pinned<optimaru::SolutionTraits<Solution>>(solution, entity)` is true.
- **`false` means nothing changed.**

**During a search only the decision is up to date.** Fields computed from it (the score, arrival times, start dates,
the vehicle of a visit) are as they were before the solve: compute what you need from the values or the lists. Fields
computed from the input alone, such as the day of a shift, are ready.

## Check it

Solve a small problem with `full_assert` before you rely on a move:

```python
config.custom_moves.library_share = 1.0  # every step asks the library first
knapsack.solve(problem, config=config, full_assert=True)
```

This is slow. A broken promise ends the solve with the move's name:

```
RuntimeError: the move put_in_bundle broke its contract: it proposed value 2 of 2 (numbered from 0) for entity 7
```

`Score corruption` means the move wrote past `ctx.editor`, or changed more than the decision.

| Checked | When |
| --- | --- |
| what `propose()` lists, and every index written through the editor | every step of every solve |
| the whole plan, before and after the move | the first steps of each move (about a thousand per start with a thousand entities); every step with `full_assert` |
| the score against a full recompute | `full_assert` only |
| what the move reads | never: an index past the end of a vector gives any number, or ends the process |

So without `full_assert`, a `MoveOperator` that goes wrong only later, in `undo_last()` say, gives a wrong result without
an error.

To find a wrong read:

- Write `v.at(i)` for `v[i]`. An exception in a move ends the solve and arrives in Python with its text.
- Or have the standard library check every index: `flags=["-D_GLIBCXX_ASSERTIONS"]` on Linux,
  `flags=["-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"]` on macOS. A wrong one ends the process.
- For a debugger, build with `flags=["-O0", "-g", "-UNDEBUG"]` and start Python under it.

A move that always returns `false` passes every check: [count](#parameters-and-counters) how often it finds something.

## How often it runs

`config.custom_moves.library_share` is the part of all steps that go to the libraries' moves: 0.1 by default, 0 for
none, 1 for all (a built-in move then only takes the steps where yours returns `false`). Several moves divide it by
weight, 1 by default:

```cpp
moves.add_move_operator(std::make_unique<Often>());
moves.add_move_operator(std::make_unique<Seldom>(), 0.2);  // once for every five of the other
```

- The share counts steps, not time. A move that costs as much as a hundred built-in ones takes over nine tenths of the
  time at the default share: give it a smaller one.
- In vehicle routing the share is only the start. The search gives moves that gain more up to about twice their share,
  and others down to about half. Many built-in steps there are expensive, so a small move gets very little of the
  time: try it at 0.5 and 0.9 too.
- Employee scheduling repairs the plan after the last step, whatever the share. To see your move alone, turn
  `custom_moves.employee_day_repair` and `employee_run_repair` off.

Then measure whether it helps, with the same problems, seeds and time limit. A time limit, not a step limit, makes the
move pay for its own time:

```python
library = moves.build("knapsack_moves.cpp")
for seed in range(1, 11):
    for libraries in ([], [library]):
        config = knapsack.SolverConfig()
        config.stop.time_limit_seconds = 10
        config.custom_moves.libraries = libraries
        solution = knapsack.solve(problem, random_seed=seed, config=config)
        print(seed, len(libraries), solution.score_hard, solution.score_soft)
```

- `problem` is a problem model here, which a solve does not change. An engine object, such as an `EmployeeSchedule`, is
  solved in place: build a new one for every run.
- On a busy machine use `config.stop.step_limit`, with which a seeded solve repeats exactly, and compare the CPU time.

The knapsack move above helps most where an item pays off only together with several others. Where no item requires
another, it changes nothing.

## Parameters and counters

A value fixed at build time is a flag, `flags=["-DLONGEST=30"]`. Data of the problem comes from `problem`. For anything
else, export functions:

```cpp
#include <atomic>

static std::atomic<int> longest{20}, kept{0};
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT void set_longest(int visits) { longest = visits; }
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT int kept_count() { return kept; }
```

The move reads `longest`, and counts in `outcome()`, which the engine calls after each of its steps that did not return
`false`:

```cpp
void outcome(optimaru::MoveOutcome outcome) override {
    if (outcome != optimaru::MoveOutcome::Rejected) ++kept;  // Accepted, Better or NewBest
}
```

```python
library = moves.build("my_moves.cpp")
library.handle.set_longest(30)
...  # a solve with it
print(library.handle.kept_count())
```

- `library.handle` is a `ctypes.CDLL`: set `argtypes` and `restype` for types other than `int`.
- Every solve and thread of the process shares such globals: keep them atomic. Put the state of one search into the
  move object: every parallel start has its own, and in some use cases every round of the search.
- Employee scheduling runs the parallel starts of a problem model in separate processes, so count with one start there.

## Ruins and repairs

The ruin chooses what to take out of the plan, the repair puts it back another way:

```cpp
class MyRuin final : public optimaru::RuinOperator<Solution> {
public:
    const char* name() const override { return "my_ruin"; }
    // Up to ruin_count different entities or elements, for the engine to take out.
    std::vector<int> select_ruin_set(optimaru::OperatorContext<Solution>& ctx, int ruin_count,
                                     std::mt19937_64& rng) override;
};

class MyRepair final : public optimaru::RepairOperator<Solution> {
public:
    const char* name() const override { return "my_repair"; }
    // Puts every one back, an entity that had no value before too:
    // ctx.editor.assign(entity, value), or on lists
    // ctx.index.insert_at(ctx.editor, list, position, element).
    void recreate(optimaru::RepairContext<Solution>& ctx, std::vector<int> ruined,
                  std::mt19937_64& rng) override;
};

moves.add_ruin_recreate_move("my_pair", std::make_unique<MyRuin>(), std::make_unique<MyRepair>(),
                             optimaru::RuinSize::up_to(20));  // takes out 1 to 20
```

`ctx.greedy.recreate(ctx.editor, rest, rng)` is the engine's own repair, for what yours does not place.

`add_ruin_operator` and `add_repair_operator` add only one of the two, to the engine's own ruin and recreate. It then
runs when that does, whatever `library_share` is. Several use cases run it seldom or never by default: raise
`strategies.ruin_recreate_weight` where there is one.

More: [a ruin](adding-a-move.md#a-ruin-instead-of-a-move), [a repair](adding-a-move.md#a-repair-of-your-own),
[the two as one move](adding-a-move.md#a-ruin-and-a-repair-as-one-move).

## Build and ship

`moves.build(source)` compiles only when the source, a header, a flag or the compiler changed. Checking that takes a
moment, so call it once and use the library in every solve.

| | |
| --- | --- |
| Compiler | `compiler=`, else `$CXX`, else `c++` |
| Flags | `-std=c++17 -O3 -DNDEBUG` and the package's own, then yours from `flags=` |
| Cache | `~/.cache/optimaru/native`, on macOS `~/Library/Caches/optimaru/native`, or `$OPTIMARU_NATIVE_CACHE`. You can delete it. What is in it is run, so only you may be able to write there and to its parents |

For a machine without a compiler, ship the finished file:

```python
moves.build("routing_moves.cpp", output="routing_moves.so")  # where there is a compiler
library = moves.load("routing_moves.so")                     # where it runs
```

A library works only with the optimaru version it was built with, on the same kind of machine; any other refuses it and
says what differs. Pin the version, or build the library into the container image that installs optimaru.

A build system of your own makes a shared library in C++17 or later with these flags. They hold the include directories
for an editor too:

```sh
python -c "from optimaru import moves; print(*moves.compile_flags('vehicle_routing'))"
```

## What a move works on

The solution type is declared in `<namespace>/model/domain.hpp`, unless the table names another header. It is under
`optimaru/<use case>/cpp/`, in the installed package and in the repository.

**Entities that take values**, for a `BatchMove`. Entities and values are numbers from 0, and −1 is an entity without a
value. Where a value has two parts, the table names the function of the solution that makes one number of them.

| Use case | Solution type | Entity → value |
| --- | --- | --- |
| `assembly_line_balancing` | `alb::AssemblyLineBalancingProblem` | task → station, by its place on the line |
| `bed_allocation` | `ba::BedPlan` | stay → bed; the last value is no bed |
| `bin_packing` | `bp::BinPackingProblem` | item → bin |
| `box_sizing` | `bs::BoxSizingProblem` | parcel → box size |
| `conference_scheduling` | `cs::ConferenceSchedule` | talk → timeslot and room, `slotRoomOf(timeslot, room)` |
| `employee_scheduling` | `es::EmployeeSchedule` | shift → employee |
| `facility_location` | `fl::FacilityLocationProblem` | consumer → facility |
| `flight_crew_scheduling` | `fcs::FlightCrewSchedule` | flight assignment → employee |
| `knapsack` | `ks::KnapsackProblem` | item → 0 (out) or 1 (in) |
| `maintenance_scheduling` | `mnt::MaintenanceSchedule` | job → start date and crew, `crewDateOf(date, crew)` |
| `max_cut` | `mc::MaxCutProblem` | vertex → side 0 or 1 |
| `meeting_scheduling` | `ms::MeetingSchedule` | meeting → starting time and room, `grainRoomOf(time, room)` |
| `project_job_scheduling` | `pjs::ProjectJobSchedule` | job → delay and execution mode, `valueOf(delay, mode)` |
| `quadratic_assignment` | `qap::QuadraticAssignmentProblem` | facility → location. One facility per location: a move exchanges values, or the solve ends with an error |
| `school_timetabling` | `st::canon::Timetable` (`st/model/canonical_domain.hpp`) | lesson → timeslot |
| `school_timetabling.quickstart` | `st::Timetable` | lesson → timeslot and room, `slotRoomOf(timeslot, room)` |
| `semiconductor_scheduling` | `fab::SemiconductorSchedule` | operation → priority and place among its `eligibleMachines`, `valueOf(priority, place)` |
| `sports_league_scheduling` | `sls::LeagueSchedule` | match → round |
| `tournament_scheduling` | `ts::TournamentSchedule` | match slot of a day → team |
| `modeling` | `modeling::AssignmentSolution` (`modeling/model.hpp`) | entity → value; with `allow_unassigned=True` the last value is none |

**Lists of elements**, for a `ListBatchMove`:

| Use case | Solution type | Lists |
| --- | --- | --- |
| `container_loading` | `cl::ContainerLoadingProblem` | each container's items in loading order |
| `food_packaging` | `fp::PackagingSchedule` | each line's jobs, then the jobs on no line. Read them through `SolutionTraits`, and name the elements by the numbers it gives: they leave out the pinned jobs |
| `order_picking` | `op::OrderPickingSolution` | each trolley's picks |
| `pickup_delivery` | `pdp::PdpRoutePlan` | each vehicle's stops, then the stops nobody serves. A request is two elements, which belong on one vehicle |
| `task_assigning` | `ta::TaskAssigningSolution` | each employee's tasks |
| `vehicle_routing` | `vrp::VehicleRoutePlan` | each vehicle's visits, then the visits nobody serves |
| `modeling` | `modeling::ListSolution` (`modeling/model.hpp`) | each list's elements; with `allow_unassigned=True`, then the elements in no list |

`optimaru::SolutionTraits<Solution>`, at the end of each model header, reads all of them the same way: `entity_count`,
`value_count` and `value_of`, or `list_count`, `list_size` and `element_at`.

In a model of `optimaru.modeling` whose constraints [run in Python](modeling.md#functions-that-are-compiled), a C++ move
makes better steps, not faster ones.

## Limits

- **Linux and macOS only.** On musl Linux, install from source, since the prebuilt wheel takes no libraries:
  `pip install --no-binary optimaru optimaru`.
- **This machine only.** The optimaru API refuses a solve with a library; `optimaru.use_local()` solves here. A request
  or the MCP server cannot name one: call `solve` with a `config`.
- **Only the headers of the engine and of each use case's model.** A use case's constraints, calculators and own moves
  are not in the package, nor is what its model defines in a `.cpp` file. Using them ends the build with a missing header
  or an undefined symbol.
- **It is native code in your process**, with all its rights, and a crash ends the process. Load only what you trust.
- **A library stays loaded until the process ends.** After a rebuild, give the config the new library, or it solves with
  the old one. `load` refuses a changed file under a name it has loaded: start a new process.

## In a C++ program

A program that uses the engine directly loads the file itself and hands over what its one exported function returns:

```cpp
const auto library = reinterpret_cast<const optimaru::MoveLibrary* (*)()>(
        dlsym(dlopen("./routing_moves.so", RTLD_NOW | RTLD_LOCAL), "optimaru_move_library"));
settings.custom_moves.libraries.push_back(library());
```

- Compile both from the same headers, and the library with `-DOPTIMARU_CHECK_WRITES` for the check of every write.
- Use a `Solver` for one solution only: its moves may keep references to the first one. `solve()` on another throws
  `std::logic_error`.

Moves that are part of the build need no library: [Adding a move](adding-a-move.md) for a use case's own,
[A build's own moves](build-extensions.md#a-builds-own-moves) for a build that adds to it.
