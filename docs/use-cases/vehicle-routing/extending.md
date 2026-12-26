# Vehicle routing: adding a constraint, step by step

Add a constraint to vehicle routing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its twenty-two constraints are in the [guide](README.md), the C++ files in [cpp.md](cpp.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, one count in the tests |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the expected scores in the tests |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `idleTimeCost`: the seconds a vehicle stands at a visit before the visit's time window opens. `vehicle_metrics` reports that time as `waiting_seconds`; this engine has no constraint that prices it. (The Enterprise `waiting_time_cost` does, so do not reuse that name.)

## How a plan is scored

- The score is kept per **unit**: one vehicle. Its **members** are the visits of its route, in order. The unassigned visits form one more list, the pool, which the per-vehicle constraints do not evaluate.
- A move changes one or two routes, so only those are scored again.
- Every solve scores on an assembly of components (`cpp/vrp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. A constraint costs the same per move in both.
- Most candidates are only **previewed**. The search describes a candidate route as pieces of the routes that exist and asks what it would cost. One step of the iterated local search, the descent or a ruin and its repair previews hundreds of them.
- `ScoreCalculator` (`cpp/vrp/score/calculation/score_calculator.cpp`) recomputes five constraints from nothing: `vehicle_capacity_cost`, `max_end_time_cost`, `unassigned_visits_cost`, `travel_time_cost` and `vehicle_max_end_time_cost`. The tests compare it with the default assembly on plans that set no other limit. The search never calls it.

## 1. Change a constraint that exists

The examples use one generated plan: 100 visits and 10 vehicles that leave at 07:30, half of the windows 08:00 to 12:00 and half 13:00 to 18:00.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`. The [table in the guide](README.md#constraints) shows which of the twenty-two wait for a weight or a field: check it before you write a new one.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

A sum of one term per vehicle derives from `detail::PerVehicleConstraint` ([`score/constraint/common.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/common.hpp)) and has one function, `cost(plan, unit, members)`: the raw cost of vehicle `unit` driving the visits `members` in that order. A constraint that belongs to no single route derives from `VrpGlobalConstraint`; [step 4](#4-make-it-cheaper-per-move) says what that takes.

**1. The component**, `optimaru/vehicle_routing/cpp/vrp/score/constraint/idle_time_cost.hpp`:

```cpp
#ifndef VRP_SCORE_CONSTRAINT_IDLE_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_IDLE_TIME_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Soft, weight 0 (opt-in, default_enabled = false): idleTimeCost -- the
// time a vehicle stands at a visit before the visit's window opens. Raw cost
// per vehicle = the sum over its visits of serviceStart(arrival) - arrival
// (the wait for the window it is served in), in seconds; 0 = no vehicle
// arrives early (and the pool list). Give it a weight
// to keep vehicles from standing idle at closed doors.
struct IdleTimeCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit IdleTimeCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("idleTimeCost", weight, kDefaultLevel) {}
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

#endif  // VRP_SCORE_CONSTRAINT_IDLE_TIME_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `idle_time_cost` from it.
- `cost()` reads the plan's facts and its arguments only. It never reads `Visit::vehicleIndex` or `Visit::arrivalTime`: the engine prices routes that do not exist yet.
- For times, windows and breaks included, `detail::walkRoute(plan, unit, members, onVisit)` calls `onVisit(visitIndex, arrival)` in route order and returns the driving seconds. `detail::routeMetrics(plan, unit, members)` returns the driving seconds, the end time and the summed arrival delays.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`.
- A medium weight is in medium units (`unassignedVisitsCost`: 1 per penalty minute). The domain folds medium into the engine's score itself, as `medium * 10^9 + soft` (`kMediumFold` in `domain.hpp`).
- A hard constraint returns whole numbers: a hard contribution is rounded per vehicle.

**2. The assembly**, `cpp/vrp/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<IdleTimeCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/vehicle_routing/_constraints/idle_time_cost.py`:

```python
from ..._constraint import Constraint


class IdleTimeCost(Constraint):
    """Seconds vehicles stand at visits before the time window opens. Default: soft, weight 0 (opt-in)."""

    name = "idle_time_cost"
    label_en = "Idle time at visits"
    label_ko = "방문지 대기 시간"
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

**4. Its default instance**, in `optimaru/vehicle_routing/constraints.py`: the import `from ._constraints.idle_time_cost import IdleTimeCost`, `idle_time_cost = IdleTimeCost()` with the other instances, that instance in `_DEFAULTS` after `profile_preferred_visit_cost` (the per-vehicle constraints come first, then the two globals), and both names in `__all__`.

Build and use it (`vrp`, `make_plan` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=vehicle_routing
uv sync                                    # rebuilds optimaru.vehicle_routing._core
```

```python
from optimaru.vehicle_routing.constraints import IdleTimeCost

others = [spec for spec in get_constraints() if spec.name != "idle_time_cost"]
picks = [*others, IdleTimeCost(weight=0.1)]
plan = make_plan()
config = vrp.SolverConfig()
config.stop.step_limit = 100_000
config.run.random_seed = 1
vrp.solve(plan, config=config, constraints=picks)
raw = vrp.constraint_costs(plan, picks)
print(sum(raw["idle_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

This prints about 29,000 seconds of waiting and 5,900 of driving. At weight 0 the same solve leaves 128,694 seconds of waiting and drives 4,923 (0.22.0).

## 3. Check it

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/vehicle_routing/cpp/vrp_plugin_test.cpp`. Its plan has four visits 100 s apart on a line, with 60 s of service each. Vehicle 0 serves them in order and arrives at 100, 260, 420 and 580. `byHand()` takes a positive and a zero case, each with the raw cost of vehicle 0, vehicle 1 and the pool:

```cpp
    // Visit 1 opens at 400 and is reached at 260: 140 s. The route then runs
    // 140 s later, so visit 3 is reached at 720 and opens at 800: 80 s.
    byHand(
            "idleTimeCost",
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

**The lists of constraints.** The tests list every constraint, so they fail until you add the new one:

| File | What to add |
| --- | --- |
| `tests/vehicle_routing/cpp/vrp_plugin_test.cpp` | in `verifyCatalog()`, the count and the row `rowIs<IdleTimeCost>(rows[20], "idleTimeCost", Level::Soft, 0.0, false)`. The two globals become rows 21 and 22 |
| `tests/vehicle_routing/test_constraint_specs.py` | the list in `test_list_constraints_matches_the_spec_names`, `EXPECTED_INFO`, and at weight 0 the classes of `test_the_weight_zero_objectives_are_opt_in` |
| [README.md](README.md) | the row in the constraint table, equal to `vrp.constraint_info()` |
| `constraints.py`, `_core.pyi`, `common.hpp`, `examples/vehicle-routing.ipynb` | the counts and lists in the text |

**Incremental against full.** Solve with every score checked against a full recompute, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
vrp.solve(make_plan(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

A constraint with a weight answers a preview from the pieces of the candidate route (`piecewise_cost()`), or the engine writes the route out and calls `cost()` on it. Previews are most of the work, so what a constraint costs is what its preview costs. What each kind costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a function of the arrival times along the route | `detail::PerVehicleConstraint` with `cost()` on `walkRoute` or `routeMetrics` | one walk of the candidate route | step 2, [`latency_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/latency_cost.hpp) |
| a whole number from the vehicle and the route's visit count, load, service, driving or end time | a route measure: `detail::MeasuredUnitConstraint` with `measure()` and `cost()` | priced with the built-in terms, in one call per candidate route | [`max_stops_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/max_stops_cost.hpp), below |
| a function of the route's load, service or driving totals | `detail::SummedUnitConstraint` with `cost()` and `piecewise_cost()` on the sums of [`route_sums.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp) | a few array reads per piece | [`travel_time_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/travel_time_cost.hpp), [`vehicle_capacity_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/vehicle_capacity_cost.hpp) |
| a function of each visit's late minutes | [`LateCurveCost`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/late_curve_cost.hpp) with that function; no class of your own | the same as `maxEndTimeCost` | below |
| 0 on every route of some plans | the same two functions: answer 0 from a fact of the plan, decline otherwise | one test | [`visit_order_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_order_cost.hpp), the example below |
| anything that spans routes | `VrpGlobalConstraint`: totals kept in `reset()` and `on_unit_changed()`, the total in `cost()`, `supports_preview()` with `preview_cost()` | what your preview costs | [`unassigned_visits_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/unassigned_visits_cost.hpp), [`visit_group_cost.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_group_cost.hpp) |

**A cost per late visit.** `LateCurveCost` sums a function of the late minutes over the late visits of each route:

```cpp
assembly.emplace<LateCurveCost>(
        "squaredLateCost", [](std::int64_t m) { return m * m; }, 1.0, optimaru::Level::Soft);
```

- The function must return the same value for the same minutes, and keep a route's sum within `int64`. Cap one that grows fast.
- Up to four curves in an assembly are cheap. A fifth, or a plan with breaks or several windows on a visit, walks the written-out route.

**Route measures.** `measure()` gives the raw cost of a candidate route, `cost()` that of a written-out one. `maxStopsCost`:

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

- `RouteSumsContext::Route` has `vehicle()`, `plan()`, `pieces()`, `visits()` (reload stops included), `empty()`, `load()` (the summed demand), `serviceSeconds()`, `travelSeconds()` (the closing leg included) and `end(Seconds&)`, which returns false where the sums cannot time the route.
- Return false to decline: the engine then writes the route out and calls `cost()`. It never asks `measure()` for the pool.
- If a measure would decline on every route of a plan, say so in `measurable(plan)`. A declined measure sends the whole preview of that vehicle to the slower path.
- A plan takes up to `RouteSumsContext::kMaxMeasures` (5) measures. Past that a component answers through `piecewise_cost()`.

**The example.** Waiting depends on when the vehicle reaches each visit, so it is not a sum. The sums settle one case: a plan where no window opens after a vehicle leaves, so no route can wait. Derive from `detail::SummedUnitConstraint` (include `vrp/score/constraint/route_sums.hpp`, pass the name to that base) and add:

```cpp
    bool piecewise_cost(const VehicleRoutePlan& plan, int unit,
                        const optimaru::ListPiece* /*pieces*/, int /*count*/,
                        double& out) const override {
        if (!detail::isPool(plan, unit) && !sums_->noWaiting()) return false;
        out = 0.0;
        return true;
    }
```

`cost()` stays as it is. `piecewise_cost()` returns exactly what `cost()` returns for the written-out route, or `false` to decline. On plans with windows nothing is gained. In the tests, the count of components that answer from pieces goes from 15 to 16 (`compared` in `verifyPiecewiseByHand()`, `vrp_plugin_test.cpp`).

**More rules**

- **Answer the preview in a global.** One global constraint without `supports_preview()` switches the previews off for the whole assembly. Every candidate is then applied, scored and undone, and the iterated local search does not run.
- **Keep `on_reset()` light**: at most one pass over the visits. It runs on every rebuild of the score, and a rejected ruin, route elimination or iterated local search step causes one: about once in eleven steps.
- **Say where it costs nothing.** Override `costsNothingOn(vehicle)` when a vehicle field, or something the plan may not have, switches the constraint on. Set such a plan flag in `on_reset()` before you call the base's `on_reset()` (`visit_order_cost.hpp`).
- **Say when equal vehicles score equally.** Override `tells_alike_lists_apart()` to return false when the constraint reads nothing of a vehicle that `lists_alike` (`model/domain.hpp`) does not compare. The default, true, is safe but makes the search try every empty vehicle instead of one of each kind.
- **A new `Vehicle` field** that a constraint reads goes into `lists_alike` too. `vrp_plugin_test` counts the fields and stops the build until you raise the count. It does not notice a renamed or replaced field.
- **Keep raw costs whole numbers**, so sums stay exact.

## 5. Turn it on by default

Do this when every solve should use the constraint. No other scoring code changes: every solve scores on the default assembly.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`.

**2. What states a default score**, and changes with it

- The row in `verifyCatalog()` and in `EXPECTED_INFO`. The constraint leaves `test_the_weight_zero_objectives_are_opt_in`.
- The checks against `ScoreCalculator::score` in `vrp_test` and `vrp_plugin_test` (`verifyAssemblyParity()`, `testIncrementalMatchesFullRecompute()` and others), if the constraint costs something on their plans. Waiting does. Give those checks an assembly without it, or add its cost to the reference side.
- The usage examples of [README.md](README.md) and [python.md](python.md), which print `0hard/0medium/-38soft`. With waiting at weight 1 the README's is `-3600soft`.
- The constraint table, the score text, the docstrings of `__init__.py`, `constraints.py` and `_core.pyi`, and `CHANGELOG.md`.
- Not a CP-SAT model: [external-solver](https://github.com/optimaru/external-solver) has none for vehicle routing. But a constraint that costs something on the instances of [`benchmarks/vehicle-routing`](../../../benchmarks/vehicle-routing) changes what its gaps compare.

## 6. Measure

**Steps per second**: the same number of steps and one seed, with and without the constraint.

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

On 0.20.0 the defaults run at 116 thousand steps per second on this plan, and at 142 with every window open all day (one thread of an Apple M4 Max). Differences of about 2% are noise.

What the example costs, in thousand steps per second. These are from 0.5.1, which was slower overall, so read the ratios only:

| Assembly | This plan | Every window open all day |
| --- | --- | --- |
| the defaults | 13.1 | 12.8 |
| + the example at weight 0 | 13.0 | 12.8 |
| + the example of step 2 at weight 0.1 | 7.0 | 11.3 |
| + the example of step 4 at weight 0.1 | 6.7 | 12.1 |

Compare two rates only when both solves make the same moves, as in the second column, where the constraint is always 0. In the first column the search also finds more to try.

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    plan = make_plan()
    vrp.solve(plan, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = vrp.constraint_costs(plan, picks)
    print(seed, plan.score, sum(raw["idle_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

For a constraint that is on by default, `./build/vehicle_routing/vrp_demo 100 10 10 --no-alns` (visits, vehicles, seconds) solves the C++ demo instance: compare a build from before the change with one from after it. The commands against OR-Tools Routing are in the [benchmark README](../../../benchmarks/vehicle-routing/README.md).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/vrp/score/constraint/<subject>_cost.hpp` | new | | base, `piecewise_cost` (or `measure()`) | weight |
| `cpp/vrp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/idle_time_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | the default in the text |
| `tests/vehicle_routing/cpp/vrp_plugin_test.cpp` | | case, catalog row | piecewise count | catalog row, the checks against `ScoreCalculator::score` |
| `tests/vehicle_routing/test_constraint_specs.py` | | lists | | `EXPECTED_INFO`, opt-in list |
| `docs/use-cases/vehicle-routing/README.md`, `_core.pyi`, the notebook | | table row, counts | | defaults, score text, usage example |
| `tests/vehicle_routing/cpp/vrp_test.cpp` | | | | the checks against `ScoreCalculator::score` |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
