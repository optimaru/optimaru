# Vehicle routing: adding a constraint, step by step

Six steps, from a change that needs no build to a constraint that is on by default.
Each step is complete by itself, so stop at the first one that does what you need.
The engine contracts behind the steps are in [Extending a use case](../../extending.md);
the model and its twenty-two constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | one C++ test case, two lists and a count in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, one count in the tests |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the default weight, the counts and the expected scores in the tests |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The steps build one example: `waitingTimeCost`, the seconds a vehicle stands at a visit before the
visit's time window opens. `vehicle_metrics` on a solution already reports that time; no constraint
prices it. Every snippet below was compiled and run, and every figure measured, on optimaru 0.5.1,
except the route measure in step 4, which is quoted from `max_stops_cost.hpp` of the release after
0.19.1; a later change to the solver moves the figures, not the steps.

## How a plan is scored

A visit is given a place on a vehicle's route. The score is kept per **unit**: one
vehicle, with the visits of its route, in order, as its **members**. Visits on no
route sit in one more list, the unassigned pool, which the per-vehicle constraints do not
evaluate. A move changes one or two routes, so only those are scored again.

There is one scoring path: every solve scores on a constraint assembly, one component per
constraint in `cpp/vrp/score/constraint/`.

| | `vrp.solve(plan)` | `vrp.solve(plan, constraints=[...])` |
| --- | --- | --- |
| Scored by | the default assembly, `addDefaultConstraints` in `cpp/vrp/constraints.hpp` | an assembly of your picks |
| Constraints | the twenty-two of `get_constraints()` at their default weights | the ones you list, with your knobs |
| Parallel starts | `parallel_solver_count`, each start on an assembly of its own | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(plan, calculator)`: one start) |

`solve_request`, `calculate_score` and the C++ `Solver::solve(plan)` and `calculateScore` score
the same way. A constraint costs the same per move whether it is on by default or picked: on the
generated plan of step 1 (100 visits, 10 vehicles), 100,000 steps, one thread of an Apple M4
Max, `vrp.solve(plan)` runs at 116 thousand steps per second; [step 6](#6-measure) has
the script.

`cpp/vrp/score/calculation/score_calculator.cpp` stays as a reference: a full recompute of the four core
constraints (`vehicle_capacity_cost`, `max_end_time_cost`, `unassigned_visits_cost`,
`travel_time_cost`) and the vehicle's own deadline, `vehicle_max_end_time_cost`. The tests
compare it with the default assembly on plans that set no other limit (`vrp_plugin_test` on 300
random route layouts, and with vehicle deadlines on 800 more); the search never calls it.

Steps 1 to 4 work on any assembly. Step 5 turns a constraint on by default. One thing
differs from an assignment use case: a step is not one move. A step of the iterated local
search, of the descent or of a ruin and its repair tries hundreds of candidate routes
([step 4](#4-make-it-cheaper-per-move) counts them).

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override.
The examples use one generated plan: 100 visits and 10 vehicles that leave at 07:30,
half of the windows 08:00 to 12:00 and half 13:00 to 18:00.

```python
import random

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import MaxEndTimeCost, RouteDurationCost, get_constraints


def make_plan(visit_count=100, vehicle_count=10, seed=1):
    rng = random.Random(seed)
    locations, vehicles, visits = [], [], []
    for v in range(vehicle_count):
        locations.append(vrp.Location(rng.uniform(43.7515, 43.8093), rng.uniform(11.1772, 11.2902)))
        vehicles.append(vrp.Vehicle(f"V{v + 1}", rng.randint(20, 40), v, departure_time=7 * 3600 + 1800))
    for i in range(visit_count):
        locations.append(vrp.Location(rng.uniform(43.7515, 43.8093), rng.uniform(11.1772, 11.2902)))
        opens, closes = rng.choice(((8, 12), (13, 18)))
        service, demand = rng.choice((10, 20, 30, 40)) * 60, rng.randint(1, 2)
        visits.append(
            vrp.Visit(f"C{i + 1}", f"Visit {i + 1}", vehicle_count + i, demand, opens * 3600, closes * 3600, service)
        )
    return vrp.VehicleRoutePlan("measure", locations, vehicles, visits)


plan = make_plan()
changed = {"max_end_time_cost", "route_duration_cost", "vehicle_fixed_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    MaxEndTimeCost(level="soft", weight=600),                          # hard by default
    RouteDurationCost(weight=0.5),                                     # off by default (weight 0)
]                                                                      # vehicle_fixed_cost: dropped
vrp.solve(plan, time_limit_seconds=10, constraints=picks)              # solves in place
```

To try weights without solving again, score a finished plan with other picks:

```python
from optimaru.vehicle_routing.constraints import score

raw = vrp.constraint_costs(plan, picks)  # raw cost of every constraint, per vehicle
print(score(raw, picks))                 # the (hard, soft) those picks give this plan, medium folded in
```

The knobs (`weight`, `level`, `exponent`, `offset`, `clip`) and picking a constraint twice
are described in [`constraints.py`](../../../optimaru/vehicle_routing/constraints.py).
Stop here if the constraint you need is one of the twenty-two: four are objectives that
wait for a weight (`travel_distance_cost`, `enclosing_circle_radius_cost`,
`route_duration_cost`, `latency_cost`), and seven cost nothing until a vehicle sets their field
(`max_travel_time`, `max_route_duration`, `max_end_time`, `max_stops`,
`max_route_radius_meters`, `min_load_ratio`, `fixed_cost`), two until a travel profile lists
visits (`forbidden_visits`, `preferred_visits`), two until a vehicle lists `capacities` or
`breaks`, and one until a vehicle sets `backhauls_last` and some visit is a `backhaul`.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

Twenty of the twenty-two constraints are a sum of one term per vehicle, and
[`score/constraint/common.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/common.hpp)
has the base for that, `detail::PerVehicleConstraint`. You write one function,
`cost(plan, unit, members)`: the raw cost of vehicle `unit` driving the visits
`members` in that order. It reads the plan's facts and its arguments, and never
`Visit::vehicleIndex` or `Visit::arrivalTime`: the engine prices routes that do not
exist yet, and those two fields describe the routes that do. `common.hpp` derives a
route's times from its members instead (windows and breaks included, by `walkSchedule` in
`model/schedule.hpp`): `detail::walkRoute(plan, unit, members,
onVisit)` calls `onVisit(visitIndex, arrival)` in route order and returns the
driving seconds, and `detail::routeMetrics(plan, unit, members)` returns the
driving seconds, the route's end time and the summed arrival delays.

A constraint that belongs to no single route (the unassigned visits, a group spread over
vehicles) is a `VrpGlobalConstraint`; [step 4](#4-make-it-cheaper-per-move) says what
that takes. The example reads arrival times, so it is one function. Four edits:

**1. The component**, `optimaru/vehicle_routing/cpp/vrp/score/constraint/waiting_time_cost.hpp`:

```cpp
#ifndef VRP_SCORE_CONSTRAINT_WAITING_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_WAITING_TIME_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Soft, weight 0 (opt-in, default_enabled = false): waitingTimeCost -- the
// time a vehicle stands at a visit before the visit's window opens. Raw cost
// per vehicle = the sum over its visits of serviceStart(arrival) - arrival
// (the wait for the window it is served in), in seconds; 0 = no vehicle
// arrives early (and the pool list). Give it a weight
// to keep vehicles from standing idle at closed doors.
struct WaitingTimeCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit WaitingTimeCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("waitingTimeCost", weight, kDefaultLevel) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        Seconds waiting = 0;
        detail::walkRoute(p, u, m, [&](int visitIndex, Seconds arrival) {
            waiting += p.visits[visitIndex].serviceStart(arrival) - arrival;
        });
        return static_cast<double>(waiting);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_WAITING_TIME_COST_HPP
```

The name passed to the base, `"waitingTimeCost"`, is the struct name with a
lower-case first letter. Python derives `waiting_time_cost` from it.

The defaults live in these two constants and nowhere else; Python reads them through
`vrp.constraint_info()`. `kDefaultLevel` is `Hard`, `Medium` or `Soft`, and the weight is
in units of that level. A medium constraint states its weight in medium units
(`unassignedVisitsCost`: 1): the domain folds the medium level into the engine's score
itself, as `medium * 10^9 + soft` (`kMediumFold` in `domain.hpp`), so no weight carries
the 10^9. A hard constraint returns whole numbers, because a hard contribution is rounded per
vehicle.

**2. The assembly**, `cpp/vrp/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<WaitingTimeCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no solve changes.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/vehicle_routing/_constraints/waiting_time_cost.py`:

```python
from ..._constraint import Constraint


class WaitingTimeCost(Constraint):
    """Seconds vehicles stand at visits before the time window opens. Default: soft, weight 0 (opt-in)."""

    name = "waiting_time_cost"
    label_en = "Waiting time"
    label_ko = "대기 시간"
    description_en = (
        "The time each vehicle waits at its visits: for every visit it reaches before the window opens "
        "(`min_start_time`), the seconds until it opens. One unit of cost is one second of waiting; 0 means "
        "no vehicle arrives early. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량이 시간창이 열리기(`min_start_time`) 전에 도착한 방문지마다, 열릴 때까지 기다린 시간(초)을 "
        "더합니다. 대기 1초가 비용 1이며, 0이면 일찍 도착해 기다리는 차량이 없습니다. 기본 가중치가 "
        "0이므로 쓰려면 가중치를 직접 지정해야 합니다."
    )
```

**4. Its default instance**, in `optimaru/vehicle_routing/constraints.py`: the import `from ._constraints.waiting_time_cost import WaitingTimeCost`, `waiting_time_cost = WaitingTimeCost()`
with the other instances, that instance in `_DEFAULTS` after `profile_preferred_visit_cost`
(`_DEFAULTS` is in `list_constraints()` order: the per-vehicle constraints as they are
emplaced, then the two globals), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=vehicle_routing
uv sync                                    # rebuilds optimaru.vehicle_routing._core
```

```python
from optimaru.vehicle_routing.constraints import WaitingTimeCost

others = [spec for spec in get_constraints() if spec.name != "waiting_time_cost"]
picks = [*others, WaitingTimeCost(weight=0.1)]
plan = make_plan()
config = vrp.SolverConfig()
config.stop.step_limit = 100_000
config.run.random_seed = 1
vrp.solve(plan, config=config, constraints=picks)
raw = vrp.constraint_costs(plan, picks)
print(sum(raw["waiting_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

On the generated plan that prints 29,291 seconds of waiting and 5,969 of driving. A
default solve of the same length (`constraints=None`) leaves 128,786 seconds of
waiting and drives 4,823.

What the base gave you: the engine calls `cost()` for the routes a move changes and
for no others, never asks about the pool list, and reports the constraint per vehicle in
`constraint_costs()`.

## 3. Check it

**A case worked out by hand**, in `tests/vehicle_routing/cpp/vrp_plugin_test.cpp`,
next to the other cases of `verifyRawCostsByHand()`. Their plan has four visits
100 s apart on a line, 60 s of service each; vehicle 0 serves them in order and
arrives at 100, 260, 420 and 580. `byHand()` takes a positive and a zero case, each
with the raw cost of vehicle 0, vehicle 1 and the pool:

```cpp
    // Visit 1 opens at 400 and is reached at 260: 140 s. The route then runs
    // 140 s later, so visit 3 is reached at 720 and opens at 800: 80 s.
    byHand(
            "waitingTimeCost",
            [](VehicleRoutePlan& p) {
                p.visits[1].minStartTime = 400;
                p.visits[3].minStartTime = 800;
            },
            {220.0, 0.0, 0.0}, [](VehicleRoutePlan& p) { p.visits[1].minStartTime = 260; }, none);
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
ctest --test-dir build --output-on-failure     # this use case's: vrp_test, vrp_plugin_test, vrp_group_moves_test
uv run pytest -q tests/vehicle_routing tests/test_constraints_contract.py
```

**The counts.** A twenty-third constraint fails one check of `vrp_plugin_test` and three
Python tests. Update them:

- `vrp_plugin_test.cpp`: `rows.size() == 22` in `verifyCatalog()`. Add the row after
  `profilePreferredVisitCost`, `rowIs<WaitingTimeCost>(rows[20], "waitingTimeCost", Level::Soft,
  0.0, false)`; the two globals become rows 21 and 22;
- `tests/vehicle_routing/test_constraint_specs.py`: the list in
  `test_list_constraints_matches_the_spec_names`, and `EXPECTED_INFO`, which
  `test_constraint_info_reports_the_cpp_defaults` and
  `test_weight_none_means_the_component_default` read. A constraint at weight 0 also joins
  the classes of `test_the_weight_zero_objectives_are_opt_in`.

**Incremental against full.** Solve with every score checked against a full recompute, and every
preview of a move against the score after the move. It raises `RuntimeError` ("Score corruption:
...", the engine's `ScoreMismatchError`) if they differ:

```python
vrp.solve(make_plan(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

`vrp_plugin_test` does the same for the default assembly, which now holds the constraint,
but at weight 0, and a constraint at weight 0 is not asked on a move, previewed or applied.
The solve above, with the constraint picked, is what checks it.

**The tables.** The constraint table in [README.md](README.md) must equal
`vrp.constraint_info()`; add the row. The constraints are also counted or listed in the
text under that table, in [cpp.md](cpp.md), in the docstrings of `constraints.py`
and `_core.pyi`, and in the comment of `common.hpp`. The notebook
`examples/vehicle-routing.ipynb` prints the constraint list.

## 4. Make it cheaper per move

On the assembly a constraint is asked in two ways. When a move is **applied**, the engine
reloads each route it changed and calls `cost()` of every constraint on it that has a weight.
A constraint at weight 0 is left out: only a rebuild of the objective (below) costs it, and
`constraint_costs()` when it reports. But most candidates are only **previewed**: the search
describes a candidate route as pieces of the routes as they are (`optimaru::ListPiece`: a run
of a route, forward or reversed, or one visit) and asks every constraint that has a weight
what the route would cost. A constraint answers from the pieces (`piecewise_cost()`), or
the engine writes the candidate route out and calls `cost()` on it.

Counted with a throwaway component on the C++ demo instance
(`buildRandomInstance(100, 10, 1)`, 30,000 steps): 0.9 calls of `cost()` per step at
weight 0, all of them from the rebuilds, and 1,146 per step at weight 1. So a constraint
left at weight 0 costs a move nothing, and what a picked constraint costs is what its
preview costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a function of the arrival times along the route | `detail::PerVehicleConstraint` with `cost()` on `walkRoute` or `routeMetrics` | one walk of the candidate route | step 2, [`latency_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/latency_cost.hpp) |
| a whole number from the vehicle and the route's visit count, load, service, driving or end time | `detail::MeasuredUnitConstraint` with `measure()` and `cost()`: a route measure | priced with the built-in terms, in the one call per candidate route | [`max_stops_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/max_stops_cost.hpp), the example below |
| a function of the route's load, service or driving totals | `detail::SummedUnitConstraint` with `cost()` and `piecewise_cost()` on the shared sums of [`route_sums.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp) | a few array reads per piece, no route written out | [`travel_time_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/travel_time_cost.hpp), [`vehicle_capacity_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/vehicle_capacity_cost.hpp) |
| a function of each visit's late minutes (their squares, an exponential, a charge per late visit) | `LateCurveCost` with the function: no code of your own ([`late_curve_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/late_curve_cost.hpp)) | as `maxEndTimeCost`: added up in the candidate's timing pass, a few array reads per piece that keeps its times | the lateness curves in `verifyPreviews()` of `vrp_plugin_test.cpp` |
| 0 on every route of some plans | the same two functions: answer 0 from a fact of the plan, decline otherwise | one test | [`visit_order_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_order_cost.hpp), the example below |
| anything that spans routes | `VrpGlobalConstraint`: your own totals in `reset()` and `on_unit_changed()`, the total in `cost()`, and `supports_preview()` with `preview_cost()` | what your preview costs | [`unassigned_visits_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/unassigned_visits_cost.hpp), [`visit_group_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_group_cost.hpp) |

A cost per late visit needs no class of its own. `LateCurveCost` takes a name, a function of
the late minutes, a weight and a level (soft by default), and sums the function over the late
visits of each route, counting late minutes as `maxEndTimeCost` does. The function may capture
parameters; it must return the same value for the same minutes and keep a route's sum within
`int64`, so cap one that grows fast (a cube, an exponential) at a delay that cannot occur:

```cpp
assembly.emplace<LateCurveCost>(
        "squaredLateCost", [](std::int64_t m) { return m * m; }, 1.0, optimaru::Level::Soft);
```

Up to four such curves in an assembly are added up in the timing pass of each candidate route,
next to the late minutes, and read from the routes' own schedules where a piece keeps its times,
so their previews cost what `maxEndTimeCost`'s does. A fifth curve, or a plan with breaks or
several windows on a visit, walks the written-out route instead. A plan without curves runs the
same code as before.

**Route measures.** A per-vehicle constraint whose raw cost is a whole number that follows from
the vehicle and a few totals of the route can be a route measure. Derive from
`detail::MeasuredUnitConstraint<Derived>` (in
[`route_sums.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp)) and
write two functions: `measure()`, the raw cost of a candidate route, and `cost()`, the raw cost
of a written-out route, as before. `maxStopsCost` is one:

```cpp
struct MaxStopsCost final : detail::MeasuredUnitConstraint<MaxStopsCost> {
    // ... kDefaultWeight, kDefaultLevel, the constructor, costsNothingOn(), on_reset()

    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        const int limit = route.vehicle().maxStops;
        if (limit <= 0) {
            out = 0;
            return true;
        }
        if (reloads_) return false;  // reload stops do not count: write the route out
        out = std::max<std::int64_t>(0, route.visits() - limit);
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override;
};
```

`RouteSumsContext::Route` is the candidate route as the shared sums see it: `vehicle()`,
`plan()`, `pieces()`, `visits()` (reload stops included), `empty()`, `load()` (the summed
demand), `serviceSeconds()`, `travelSeconds()` (the closing leg included) and `end(Seconds&)`,
when the route ends, which returns false where the sums cannot time the route. `measure()` is
never asked for the pool. Return false to decline: the engine then writes the route out and calls
`cost()`. The base registers the measure in `on_reset()` (`RouteSumsContext::addMeasure`), but
only when the component has a weight and some vehicle is in its scope (`costsNothingOn()`), so
a limit no vehicle sets takes no place. A measure that would decline on every route of a plan
says so in `measurable(plan)` and takes no place either: a declined measure sends the whole
preview of that vehicle to the general path (`maxStopsCost` on a plan with reload stops,
`vehicleFixedCost` when a fixed cost has a fraction). Up to `RouteSumsContext::kMaxMeasures` (5) measures in a
plan are priced in the same call as the built-in terms (`preview_unit()`); past that a component
answers its own previews (`piecewise_cost()`) from the same totals. `max_travel_time_cost`,
`max_route_duration_cost`, `route_duration_cost` and `vehicle_fixed_cost` are measures too; a
fixed cost with a fraction is no whole number, so `vehicle_fixed_cost` declines the measure there
and answers from the pieces.

A global without `supports_preview()` is correct and expensive: it switches the
previews off for the whole assembly. Every candidate is then applied, scored and
undone, and the iterated local search, which runs on previews only, stops running.
`piecewise_cost()` returns exactly what `cost()` returns for the written-out route,
or `false` to decline one call. `full_assert` (step 3) checks that it does.

**The example.** Waiting is not a sum along the route: it depends on when the
vehicle reaches each visit. The sums settle one case only, the plan where no window
opens after a vehicle leaves, so that no route can wait. (`maxEndTimeCost` and
`vehicleMaxEndTimeCost` go further: they time the candidate route from the time-window
segments of its pieces, [`time_segments.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/model/time_segments.hpp),
and a route's waiting is its end minus its departure, driving and service; the example keeps
to the simple case.) Derive from `detail::SummedUnitConstraint` instead
(include `vrp/score/constraint/route_sums.hpp`, pass the name to that base) and add:

```cpp
    bool piecewise_cost(const VehicleRoutePlan& plan, int unit,
                        const optimaru::ListPiece* /*pieces*/, int /*count*/,
                        double& out) const override {
        if (!detail::isPool(plan, unit) && !sums_->noWaiting()) return false;
        out = 0.0;
        return true;
    }
```

`cost()` stays as it is. The assembly's steps per second, in thousands:

| Plan | Constraint at weight 0 | At 0.1, before | At 0.1, after |
| --- | --- | --- | --- |
| the generated plan | 13.0 | 7.0 | 6.7 |
| the same plan, every window open all day | 12.8 | 11.3 | 12.1 |

At weight 0 the constraint is asked on no move, so the first column is the speed of the
sixteen constraints without it. Before and after ended on the same score, as they must. On
the plan with windows nothing is gained, and the declined call costs a little: every preview
declines and the route is walked, as before. Its distance to 13.0 is not all the constraint's
walk: with waiting priced the search finds more to try in a step. The second row is like for
like, because a constraint that is 0 everywhere changes no decision: the constraint took 12%
of the steps before and 5% after. One count in the tests follows: `verifyPiecewiseByHand()` in
`vrp_plugin_test.cpp` counts the unit components that answer from pieces, `compared == 15`,
now 16.

**Keep `on_reset()` light.** `on_reset()` runs whenever the objective is rebuilt,
and on routes that is not once per solve: a rejected ruin and repair, route
elimination or iterated local search step puts the routes back from a snapshot and
rebuilds (`SolutionSnapshot::restore` in the engine's `solution/snapshot.hpp`). Every
constraint is costed on every route there, the ones at weight 0 included. The
count above gave 2,836 calls of `on_reset()` in 30,000 steps, so a table over
visits and vehicles built there is paid for every eleven steps. The constraints here do at
most one pass over the visits in `on_reset()` (`visit_order_cost.hpp` looks for an
order), or one per profile entry (the two profile visit constraints fill a row of visit
flags per entry, a memset's worth, and nothing on a plan whose profiles list no visits). What is kept per route goes into a shared context: `RouteSumsContext` marks
a route in `on_list_changed()` and builds its sums on the first preview that reads
them. The built-in components on these sums (capacity, travel time, the routed
part of the unassigned penalty, lateness, the vehicle's deadline, the lateness curves and the
route measures) name their raw cost as a term (`preview_term()`), and the context prices all of a candidate route's
terms in one call, from one summary of the route per preview (`bind_preview_terms()` and
`preview_unit()` of `SharedConstraintContext`, in the engine's `shared_constraint_context.hpp`). A
component of your own answers through `piecewise_cost()` as above; it reads the same summary.

**Scope and whole numbers.** `scoped_units()` returns the units a constraint is ever
non-zero for, and the engine skips it on the others: `PerVehicleConstraint` returns
the vehicles, so the pool list is never asked. A constraint on a limit that some vehicles do
not set leaves them out too: override `costsNothingOn(const Vehicle&)` to say a vehicle costs 0
whatever its route (`max_stops_cost.hpp`). A constraint that reads something the plan may not
have (an order between visits, backhauls, profile visit lists) says it of every vehicle when the
plan has none (`visit_order_cost.hpp`): set that flag in `on_reset()` before calling
`PerVehicleConstraint::on_reset()`, which builds the scope from it. `constraint_costs()` still
lists every vehicle as `units`. Return `static_cast<double>` of an integer count: seconds,
minutes and demand units keep sums exact.

**Alike vehicles.** The moves into an empty vehicle try one empty vehicle of each kind (vehicles
whose fields are all equal, `lists_alike` in `model/domain.hpp`) only while every constraint at a
non-zero weight returns false from `tells_alike_lists_apart()`. The default, true, is always safe
and makes those moves try every empty vehicle. Return false when the constraint reads nothing of
a vehicle that `lists_alike` does not compare, as every built-in constraint does; keep true when
it reads the vehicle's id or a table keyed by vehicle. A constraint that needs a new `Vehicle`
field adds it to `lists_alike` too: `vrp_plugin_test` counts the fields of `Vehicle` and stops
the test build until that count is raised. A field renamed or replaced keeps the count, so check
`lists_alike` by hand then.

## 5. Turn it on by default

Do this when the constraint should be on in every solve. Every solve without `constraints`
scores on the default assembly, so no other scoring code changes: `vrp.solve(plan)`,
`solve_request` and `calculate_score` price the constraint from the moment its default weight is
above 0, through the same component and the same previews as a pick.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1.0;`. The
component must be in `defaultConstraints()`; step 2 put it there. A hard constraint keeps
returning whole numbers.

**2. What else moves.** A constraint that is on by default changes every default score:

- the catalog checks of step 3 again: the row's weight in `verifyCatalog()` and in
  `EXPECTED_INFO`, and the constraint leaves `test_the_weight_zero_objectives_are_opt_in`;
- the checks against the reference. `vrp_test` and `vrp_plugin_test` compare the default
  assembly with `ScoreCalculator::score`, which holds only the four core constraints and
  `vehicleMaxEndTimeCost`, on plans that set no other limit (`verifyAssemblyParity()`,
  `testIncrementalMatchesFullRecompute()`, the `ScoreChecks::Full` solves and others). A
  constraint on by default that costs something on those plans fails them. Waiting does: the
  demo instance (`buildRandomInstance`) has windows that open after the vehicles leave. Either
  give those checks an assembly without the constraint, or add the constraint's cost to the
  reference side of each comparison;
- the usage example of [README.md](README.md) and [python.md](python.md), which
  prints `0hard/0medium/-38soft` (now `-3600soft`);
- the constraint table and the score formula in [README.md](README.md),
  [python.md](python.md), the docstrings of `__init__.py`, `constraints.py` and `_core.pyi`,
  and `CHANGELOG.md`;
- no CP-SAT model: [external-solver](https://github.com/optimaru/external-solver)
  has none for vehicle routing. The benchmark,
  [`benchmarks/vehicle-routing`](../../../benchmarks/vehicle-routing), is the
  capacitated problem against OR-Tools Routing, without time windows: this constraint is
  0 on its instances, and a constraint that is not would change what its gaps compare.

## 6. Measure

**Steps per second.** The same number of steps with and without the constraint, with one
seed, on the plan of step 1:

```python
import time

steps = 100_000
for label, picked in (("defaults", None), ("with waiting", picks)):
    plan = make_plan()  # solve() works in place: a fresh plan for every run
    config = vrp.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    vrp.solve(plan, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:14s} {steps / seconds / 1e3:5.1f} k steps/s  {plan.score}")
```

Each line repeats exactly from run to run. A figure moves by about 2% between runs. On the
release after 0.19.1, with one scoring path, the defaults run at 116 thousand steps per
second on the generated plan and 142 with every window open all day.

The table below was measured on 0.5.1, when `vrp.solve(plan)` without `constraints` still
scored on a separate calculator of the four core constraints (the "default path" rows) and the
script above compared it with `constraints=get_constraints()`:

| Measured on 0.5.1, in thousand steps per second | The generated plan | Every window open all day |
| --- | --- | --- |
| default path, four constraints | 27.6 | 75.3 |
| assembly, sixteen constraints | 13.1 | 12.8 |
| assembly, sixteen + the constraint of step 2 at weight 0 | 13.0 | 12.8 |
| assembly, the constraint of step 2 at weight 0.1 | 7.0 | 11.3 |
| assembly, the constraint with the preview of step 4 at weight 0.1 | 6.7 | 12.1 |
| default path, five constraints (step 5) | 11.6 | 74.9 |

In the first column a picked constraint changes the search as well as the scoring. The
second column is the scoring alone. The second and third rows differ by noise only: a
constraint at weight 0 is asked on no move. That holds for the four opt-in objectives
that `get_constraints()` carries at weight 0 as well.
These figures were measured before `travel_distance_cost` and the two profile visit
constraints joined the catalog: at weight 0 the first is asked on no move, and on a plan
whose profiles list no visits the other two answer every move with 0 without reading the
route, so the assembly of nineteen ran as the sixteen did. `vehicle_capacities_cost` and
`vehicle_break_cost` evaluate only the vehicles that list capacities or breaks
(`scoped_units()`), so on a plan without them they are asked on no move and the twenty-one
run as the nineteen did; `backhaul_order_cost`, added later, answers every move with 0 on a plan
without backhauls on a rear-loaded vehicle.


**Quality at a fixed time.** A constraint changes what the search can reach, so compare
plans at the same budget over several seeds, before and after: the score, and the
raw totals the constraint trades against each other.

```python
for seed in range(1, 6):
    plan = make_plan()
    vrp.solve(plan, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = vrp.constraint_costs(plan, picks)
    print(seed, plan.score, sum(raw["waiting_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

For a constraint on by default (step 5), `./build/vehicle_routing/vrp_demo 100 10 10`
(visits, vehicles, seconds) solves the C++ demo instance on the default assembly and prints
every new best: build the tree before and after the change into two build
directories and run the two binaries in turn. The comments on `Solver::Config` in
[`solver.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/solver.hpp) show what
such comparisons report. Against OR-Tools Routing, the commands are in the
[README](../../../benchmarks/vehicle-routing/README.md) of `benchmarks/vehicle-routing`;
its instances run on the default constraints and have no time windows.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/vrp/score/constraint/<subject>_cost.hpp` | new | | base, `piecewise_cost` (or `measure()`) | weight |
| `cpp/vrp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/waiting_time_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | the default in the text |
| `tests/vehicle_routing/cpp/vrp_plugin_test.cpp` | | case, catalog row | piecewise count | catalog row, the checks against `ScoreCalculator::score` |
| `tests/vehicle_routing/test_constraint_specs.py` | | lists | | `EXPECTED_INFO`, opt-in list |
| `docs/use-cases/vehicle-routing/README.md`, `cpp.md`, `_core.pyi`, the notebook | | table row, counts | | defaults, score formula, usage example |
| `tests/vehicle_routing/cpp/vrp_test.cpp` | | | | the checks against `ScoreCalculator::score` |
| `benchmarks/vehicle-routing` | | | | nothing for a constraint on time windows |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
