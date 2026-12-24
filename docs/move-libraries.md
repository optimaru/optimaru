# Moves of your own in C++

A move library is one C++ file with moves of your own for an installed optimaru. Python compiles it
with your compiler and loads it, and the search draws its moves next to the built-in ones. Nothing
of optimaru is built again, and no Python runs inside the search:

```python
from optimaru import knapsack, moves

config = knapsack.SolverConfig()
config.custom_moves.libraries = [moves.build("knapsack_moves.cpp")]
solution = knapsack.solve(problem, config=config)
```

It works in every use case, with `solve` and `solve_request`, and for a model of
[`optimaru.modeling`](modeling.md), on Linux and macOS ([Limits](#limits)). The machine that builds
the file needs a C++17 compiler: `xcode-select --install` on macOS, the distribution's `g++` or
`clang` package on Linux.

Look at [the built-in moves and their weights](extending.md#first-check-the-built-in-moves) first:
a step they make already only needs a larger weight. A move of your own is for a step that makes
sense in your problem alone.

| You want | You write | |
| --- | --- | --- |
| entities to take other values | a `BatchMove`: `propose()` | [below](#a-move-that-gives-entities-new-values) |
| lists to change their order or their elements | a `ListBatchMove`: `propose()` | [below](#a-move-on-lists) |
| either, looking at the score on the way | a `MoveOperator`: `apply()` and `undo_last()` | [below](#a-move-that-writes-for-itself) |
| part of the plan taken out and put back your way | a ruin and a repair | [below](#ruins-and-repairs) |

## A move that gives entities new values

In most use cases a solution gives every entity one value: each item is in the knapsack or out,
each shift has an employee, each lesson a timeslot
([all of them](#what-a-move-works-on)). A move there is an `optimaru::BatchMove`. It names the
entities and the values they get; the engine scores the result and keeps it or takes it back.

This is the whole of [`examples/moves/knapsack_moves.cpp`](../examples/moves/knapsack_moves.cpp).
The built-in moves change one item or exchange two, and this one exchanges one for several:

<!-- tutorial:knapsack -->
```cpp
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "ks/model/domain.hpp"

// Takes one item out of the knapsack and puts in as many others as then fit.
class Trade final : public optimaru::BatchMove<ks::KnapsackProblem> {
public:
    const char* name() const override { return "trade"; }

    bool propose(const ks::KnapsackProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int count = problem.itemCount();
        const int out = optimaru::random_index(rng, count);
        if (!problem.items[out].isSelected()) return false;  // nothing to do this time
        changes.push_back({out, ks::kNotSelected});

        std::int64_t room = problem.capacity - problem.totalWeight() + problem.items[out].weight;
        const int first = optimaru::random_index(rng, count);
        for (int i = 0; i < count; ++i) {
            const int in = (first + i) % count;
            const ks::Item& item = problem.items[in];
            if (in == out || item.isSelected() || item.weight > room) continue;
            changes.push_back({in, ks::kSelected});
            room -= item.weight;
        }
        return changes.size() > 1;
    }
};

OPTIMARU_MOVE_LIBRARY(ks::KnapsackProblem, moves, problem) {
    moves.add_move_operator(std::make_unique<Trade>());
}
```

- **Two headers**: the library's own and the model of the use case, which declares the solution
  type. [The table below](#what-a-move-works-on) has every use case's.
- **`propose()`** adds the entities and their new values to `changes`, each entity once. When it
  returns `false`, a built-in move takes the step instead.
- **`rng`** is the only chance a move uses, through the functions of
  [`optimaru/utils/random.hpp`](../core/optimaru/utils/random.hpp): `random_index(rng, n)` is a
  number from 0 to n − 1. A solve with a seed then stays reproducible.
- **`OPTIMARU_MOVE_LIBRARY`** makes the file a library, and its body adds the moves. `problem` is
  the problem about to be solved, for what a move wants to compute once from its data. Its
  entities may still be without a value there.

To compare several proposals in one step and make the best of them, also write `candidates()`
([`batch_move.hpp`](../core/optimaru/move/custom/batch_move.hpp)).

## A move on lists

In routing, order picking, task assigning, container loading and food packaging a solution is
lists: the visits of each vehicle, in order. A move there is an `optimaru::ListBatchMove`. It names
the lists that change and what each holds afterwards.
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

**`propose()`** adds each list that changes to `changes`, once, with everything it holds afterwards. A
move that takes a visit from one vehicle to another names both. Together the lists hold what they held
before.

## A move that writes for itself

The two moves above only say what changes. An `optimaru::MoveOperator` makes the change and takes it
back itself, on entities or on lists. That is for a move that has to see the score between its own
writes, or that asks the engine where an element is and what is near it:

```cpp
bool apply(optimaru::OperatorContext<Solution>& ctx, std::mt19937_64& rng,
           std::vector<int>& moved) override;  // makes the move; `moved` gets what it touched
void undo_last(optimaru::OperatorContext<Solution>& ctx) override;  // puts back what apply() found
```

- **Every write goes through `ctx.editor`**, which keeps the score right: `assign(entity, value)` for
  values, `remove(list, position)`, `insert(list, position, element)` and `reverse(list, first, last)`
  for lists. A move that writes to a list directly calls `begin_list_edit(list)` before the first write
  to it and `end_list_edit(list)` after the last, one list after the other.
- **`ctx.editor.score()`** is the score of what is written so far.
- **`undo_last()`** puts back exactly what `apply()` found. The engine calls it right after an
  `apply()` it does not keep.
- **`ctx.element_list[e]` and `ctx.element_position[e]`** say where element `e` was before the move,
  and `ctx.nearby` has the elements near each one, where the use case has a distance.

[Adding a move](extending.md#1-write-the-operator) has one written out.

## What a move promises

- **It writes the decision only**: an entity's value or a list's elements, never another field of
  the solution.
- **It leaves the plan as complete as it was.** An entity with a value keeps one, and every element
  is in one list. In several use cases an entity without a value costs nothing, so a move that leaves
  one out looks like an improvement and the search keeps it. A move that is about leaving entities
  out, where the use case scores that, says so: `bool may_unassign() const override { return true; }`.
  Elements that nobody serves have [a list of their own](#what-a-move-works-on).
- **It leaves pinned entities alone**, those for which
  `optimaru::entity_is_pinned<optimaru::SolutionTraits<Solution>>(solution, entity)` is true.
- **`false` means nothing changed.**

**Only the decision is up to date during a search.** The fields computed from it (the score, arrival
times, start dates, the vehicle of a visit) hold what they held before the solve. A move that needs
one computes it from the values or the lists.

## Check it

A library's moves are checked in every solve. In every step, whatever a move proposes or writes through the
editor has to exist. In the first steps of every start, about a thousand of them on a problem with a thousand
entities, the whole plan is also compared before and after the move. A move that breaks a promise ends the
solve with an error that says which move and what it did:

```
RuntimeError: the move trade broke its contract: it proposed value 2 of 2 (numbered from 0) for entity 7
```

`full_assert=True` compares the whole plan in every step, and recomputes the score. Solve a small problem
with it before you rely on a move:

```python
config.custom_moves.library_share = 1.0  # every step a move of the library
knapsack.solve(problem, config=config, full_assert=True)
```

It is slow. An ordinary solve therefore does not notice, after the first steps, that a `MoveOperator` takes
itself back wrongly or loses an element on the way, and returns a wrong result.

What a move reads is not checked: an index past the end of a vector gives any number, or ends the process.
The standard library can check it, and ends the process with the place then:
`flags=["-D_GLIBCXX_ASSERTIONS"]` on Linux,
`flags=["-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"]` on macOS. To step through a move, build it
without optimization, `flags=["-O0", "-g", "-UNDEBUG"]`, and start Python under your debugger.

## How often it runs

`config.custom_moves.library_share` is the part of all steps that the libraries' moves get, 0.1 by
default: one step in ten tries one of them, and the other nine are drawn as if there were no library.
At 0 they never run; at 1 nothing else does. Several moves divide the share by their weights, the
second argument of `add_move_operator` (1 by default):

```cpp
moves.add_move_operator(std::make_unique<Often>());
moves.add_move_operator(std::make_unique<Seldom>(), 0.2);  // once for every five of the other
```

In vehicle routing the share is only where a library's moves start. The search there shifts steps to the
moves that gain most for their work, the built-in ones and yours: one that pays gets up to about twice
its share, one that does not about half.

The share counts steps and not time. A move that costs as much as a hundred built-in ones takes over
nine tenths of the time at the default share: give such a move a smaller one.

Then see whether it helps: the same problems, seeds and time limit, with and without it. A time
limit, not a step limit, makes the move pay for its own time:

```python
library = moves.build("knapsack_moves.cpp")
for seed in range(1, 11):
    for libraries in ([], [library]):
        config = knapsack.SolverConfig()
        config.stop.time_limit_seconds = 10
        config.custom_moves.libraries = libraries
        solution = knapsack.solve(problem, random_seed=seed, config=config)
        print(seed, len(libraries), knapsack.calculate_score(solution))
```

## Parameters and counters

A value fixed when the library is built is a flag, `flags=["-DLONGEST=30"]`, and what belongs to the
problem comes from `problem`. For anything else the file exports a function of its own:

```cpp
#include <atomic>

static std::atomic<int> longest{20};
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT void set_longest(int visits) { longest = visits; }
```

```python
library = moves.build("my_moves.cpp")
library.handle.set_longest(30)
```

`library.handle` is a `ctypes.CDLL`, so a function with other types than `int` needs its `argtypes` and
`restype`. A global like this one is shared by every solve of the process, on all their threads: keep it
atomic. What belongs to one search goes into the move object: every parallel start has its own, and a use
case that searches in several rounds makes a new one for each.

A move is told how it fared in `outcome(optimaru::MoveOutcome outcome)` (`Rejected`, `Accepted`,
`Better`, `NewBest`): counting these in exported counters shows whether its steps are ever kept.

## Ruins and repairs

A large step takes part of the plan out and puts it back another way. The ruin chooses what to take
out, the repair puts it back, and the engine does the rest:

```cpp
moves.add_ruin_recreate_move("my_pair", std::make_unique<MyRuin>(), std::make_unique<MyRepair>(),
                             optimaru::RuinSize::up_to(20));
```

`add_ruin_operator` and `add_repair_operator` add one of the two to the engine's own ruin and recreate
instead, which several use cases run seldom or never at their default settings
(`strategies.ruin_recreate_weight` raises it where there is one). It runs on the engine's steps then,
whatever `library_share` is. How each is written is in
[A ruin instead of a move](extending.md#a-ruin-instead-of-a-move),
[A repair of your own](extending.md#a-repair-of-your-own) and
[A ruin and a repair as one move](extending.md#a-ruin-and-a-repair-as-one-move).

## Build and ship

`moves.build(source)` compiles only when the source, a header, a flag or the compiler changed. It keeps
the libraries in the user's cache directory (`~/.cache/optimaru/native`, on macOS
`~/Library/Caches/optimaru/native`, or `$OPTIMARU_NATIVE_CACHE`), which can be deleted at any time.
`compiler=` or `$CXX` names another compiler than `c++`, and `flags=` adds to the package's own
(`-std=c++17 -O3 -DNDEBUG`).

A machine without a compiler gets the finished file:

```python
moves.build("routing_moves.cpp", output="routing_moves.so")  # where there is a compiler
library = moves.load("routing_moves.so")                     # where it runs
```

A library belongs to the optimaru it was built with: the same version, installed for the same kind of
machine. Any other refuses it with a message that says what differs, so ship it with a pinned version,
for example by building it into the container image that installs optimaru. After an upgrade `build`
compiles it again by itself.

A build system of your own needs two things: `moves.compile_flags("vehicle_routing")`, which are the include
directories, the id of the headers in them and the switch for the checks of every write, and a shared
library in C++17 or later with `-fvisibility=hidden -fvisibility-inlines-hidden`. The include directories
are also what an editor wants for completion:

```sh
python -c "from optimaru import moves; print(*moves.compile_flags('vehicle_routing'))"
```

## What a move works on

Entities that take values, for a `BatchMove`. Values and entities are numbers from 0, and −1 is an entity
without a value. The model header is `<namespace>/model/domain.hpp` where the table names no other.

| Use case | Solution type | Entity → value |
| --- | --- | --- |
| `assembly_line_balancing` | `alb::AssemblyLineBalancingProblem` | task → station, by its place on the line |
| `bed_allocation` | `ba::BedPlan` | stay → bed; the last value is no bed |
| `bin_packing` | `bp::BinPackingProblem` | item → bin |
| `box_sizing` | `bs::BoxSizingProblem` | parcel → box size |
| `conference_scheduling` | `cs::ConferenceSchedule` | talk → timeslot and room in one number |
| `employee_scheduling` | `es::EmployeeSchedule` | shift → employee |
| `facility_location` | `fl::FacilityLocationProblem` | consumer → facility |
| `flight_crew_scheduling` | `fcs::FlightCrewSchedule` | flight assignment → employee |
| `knapsack` | `ks::KnapsackProblem` | item → 0 (out) or 1 (in) |
| `maintenance_scheduling` | `mnt::MaintenanceSchedule` | job → start date and crew in one number |
| `max_cut` | `mc::MaxCutProblem` | vertex → side 0 or 1 |
| `meeting_scheduling` | `ms::MeetingSchedule` | meeting → starting time and room in one number |
| `project_job_scheduling` | `pjs::ProjectJobSchedule` | job → delay and execution mode in one number |
| `quadratic_assignment` | `qap::QuadraticAssignmentProblem` | facility → location. One facility per location: a move exchanges values, or the solve ends with an error |
| `school_timetabling` | `st::canon::Timetable` (`st/model/canonical_domain.hpp`) | lesson → timeslot |
| `school_timetabling.quickstart` | `st::Timetable` | lesson → timeslot and room in one number |
| `semiconductor_scheduling` | `fab::SemiconductorSchedule` | operation → priority and machine in one number |
| `sports_league_scheduling` | `sls::LeagueSchedule` | match → round |
| `tournament_scheduling` | `ts::TournamentSchedule` | place in a match → team |
| `modeling` | `modeling::AssignmentSolution` (`modeling/model.hpp`) | entity → value |

Lists of elements, for a `ListBatchMove`:

| Use case | Solution type | Lists |
| --- | --- | --- |
| `container_loading` | `cl::ContainerLoadingProblem` | each container's items in loading order |
| `food_packaging` | `fp::PackagingSchedule` | each line's jobs, then the jobs on no line. Read and write them through `SolutionTraits`: its elements are numbers of their own, without the pinned jobs |
| `order_picking` | `op::OrderPickingSolution` | each trolley's picks |
| `pickup_delivery` | `pdp::PdpRoutePlan` | each vehicle's stops, then the stops nobody serves. A request is two elements, which belong on one vehicle |
| `task_assigning` | `ta::TaskAssigningSolution` | each employee's tasks |
| `vehicle_routing` | `vrp::VehicleRoutePlan` | each vehicle's visits, then the visits nobody serves |
| `modeling` | `modeling::ListSolution` (`modeling/model.hpp`) | each list's elements, then the elements in no list |

`optimaru::SolutionTraits<Solution>`, at the end of each model header, reads any of them the same way
(`entity_count`, `value_count` and `value_of`; `list_count`, `list_size` and `element_at`), so one template
can serve several use cases: [`tests/moves/any_solution.cpp`](../tests/moves/any_solution.cpp) has plain
moves for all of them.

In a model of `optimaru.modeling` the constraints are Python functions and take most of a step's time.
A C++ move gives such a model a better step, not a faster one.

## Limits

- **Linux and macOS.** Windows is not supported yet, nor is the prebuilt wheel for musl Linux, which
  carries a C++ runtime of its own.
- **This machine only.** Libraries are not sent to the optimaru API (a solve there with one is refused;
  `optimaru.use_local()` solves here), and neither a JSON request nor the MCP server can name one.
- **The engine and the model.** The package carries the headers of the engine and of each use case's model,
  and a move can call what they define. A use case's constraints, calculators and own moves are not in it, nor
  is what its model defines in a `.cpp` file: the build then ends with an undefined symbol.
- **It is native code in your process**, with all its rights, and a crash in it ends the process: load what
  you trust.
- **A library stays loaded until the process ends.** Building a changed source again gives a new library
  beside the old one, so a notebook can go on. `load` cannot do that for another library under the same
  file name: it refuses it, and a new process takes it.

## In a C++ program

A program that uses the engine directly takes the same libraries. It loads the file the platform's way,
calls the one function every library exports, and gives the engine what that returns:

```cpp
const auto library = reinterpret_cast<const optimaru::MoveLibrary* (*)()>(
        dlsym(dlopen("./routing_moves.so", RTLD_NOW | RTLD_LOCAL), "optimaru_move_library"));
settings.custom_moves.libraries.push_back(library());
```

Program and library have to come from the same headers
([`move_library.hpp`](../core/optimaru/move/custom/move_library.hpp)), and the library is compiled with
`-DOPTIMARU_CHECK_WRITES` for the checks of every write. A `Solver` asks a library for its moves once, for
the first problem it solves, and they may keep references to that one: another problem gets another `Solver`.

Moves that live in the build itself are registered without a library:
[Adding a move](extending.md#adding-a-move) for a use case's own,
[A build's own moves](extending.md#a-builds-own-moves) for a build that adds to it.
