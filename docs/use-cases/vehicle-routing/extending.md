# Vehicle routing: adding a constraint, step by step

Add a constraint to vehicle routing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md), the C++ files in [cpp.md](cpp.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `idleTimeCost`: the seconds a vehicle stands at a visit before the visit's time window opens. `vehicle_metrics` reports that time as `waiting_seconds`; this engine has no constraint that prices it. (The Enterprise `waiting_time_cost` does, so do not reuse that name.) Steps 2 to 4 were built, and their C++ tests run, on 0.22.0.

## How a plan is scored

- The score is kept per **unit**: one vehicle. Its **members** are the visits of its route, in order. The unassigned visits form one more list, the pool, which the per-vehicle constraints do not evaluate.
- A move changes one or two routes, so only those are scored again.
- Every solve scores on an assembly of components (`cpp/vrp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. A constraint costs the same per move in both.
- Most candidates are only **previewed**. The search describes a candidate route as pieces of the routes that exist and asks what it would cost. One step of the iterated local search, the descent or a ruin and its repair previews hundreds of them.
- The full recompute, `calculateScore()` in `cpp/vrp/solver.cpp`, scores a finished plan with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`. The [table in the guide](README.md#constraints) shows which constraints wait for a weight or a field: check it before you write a new one.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

A sum of one term per vehicle derives from `detail::PerVehicleConstraint` ([`score/constraint/common.hpp`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/common.hpp)) and has one function, `cost(plan, unit, members)`: the raw cost of vehicle `unit` driving the visits `members` in that order. A constraint that belongs to no single route derives from `VrpGlobalConstraint`; [step 4](#4-make-it-cheaper-per-move) says what that takes.

**1. The component**, `optimaru/vehicle_routing/cpp/vrp/score/constraint/idle_time_cost.hpp`:

```cpp
#ifndef VRP_SCORE_CONSTRAINT_IDLE_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_IDLE_TIME_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Off by default (weight 0). Waiting at visits reached before their time window opens. Per vehicle:
// the sum over its visits of serviceStart(arrival) - arrival, in seconds. The pool costs nothing.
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

**2. The Python spec**, `optimaru/vehicle_routing/_constraints/idle_time_cost.py`:

```python
from ..._constraint import Constraint


class IdleTimeCost(Constraint):
    """Seconds vehicles stand at visits before the time window opens. Default: soft, weight 0 (off)."""

    name = "idle_time_cost"
    label_en = "Idle time at visits"
    label_ko = "방문지 대기 시간"
    description_en = (
        "The time each vehicle waits at its visits: for every visit it reaches before the window opens "
        "(`min_start_time`), the seconds until it opens. One unit of cost is one second of waiting; 0 means "
        "no vehicle arrives early. Off by default (weight 0)."
    )
    description_ko = (
        "차량이 방문 시작 가능 시각(`min_start_time`)보다 일찍 도착한 방문지마다 기다린 시간(초)을 더합니다. "
        "1초가 비용 1이며, 0이면 일찍 도착해 기다리는 차량이 없습니다. 기본 가중치가 0이라 가중치를 "
        "지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`vrp`, `make_plan` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=vehicle_routing
uv sync                                    # rebuilds optimaru.vehicle_routing._core
```

The build also rewrites `optimaru/vehicle_routing/_catalog.py`, which imports the class and makes its instance `idle_time_cost`. Commit that file with yours.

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

This prints 29,367 seconds of waiting and 5,717 of driving. At weight 0 the same solve leaves 128,694 seconds of waiting and drives 4,923 (0.22.0).

## 3. Check it

**A test file of its own**, `tests/vehicle_routing/test_idle_time_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""idle_time_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import IdleTimeCost, get_constraints

from .._settings import step_limited


def line_plan(opens):
    """One vehicle, from place 0 at time 0. Stop i is at place i + 1, 100 s from the next, with 60 s of service."""
    places = len(opens) + 1
    seconds = [[100 * abs(a - b) for b in range(places)] for a in range(places)]
    visits = [vrp.Visit(f"C{i}", f"C{i}", i + 1, 1, start, 10_000, 60) for i, start in enumerate(opens)]
    vehicles = [vrp.Vehicle("V", 10, 0, departure_time=0)]
    places = [vrp.Location(0, 0)] * places
    return vrp.VehicleRoutePlan("line", places, vehicles, visits, durations=[seconds], distances=[seconds])


@pytest.mark.parametrize(
    ("opens", "waiting"),
    [
        ([0, 400, 0, 800], 220),  # stop 1 is reached at 260 and waits 140, stop 3 at 720 and waits 80
        ([0, 260, 0, 0], 0),  # it opens as the vehicle arrives
    ],
)
def test_the_cost_by_hand(opens, waiting):
    plan = line_plan(opens)
    plan.vehicles[0].visit_indices = [0, 1, 2, 3]
    assert vrp.constraint_costs(plan)["idle_time_cost"]["costs"] == [waiting, 0]  # the vehicle, the unassigned visits


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "idle_time_cost"]
    config = step_limited(vrp, 2_000)
    config.run.full_assert = True
    plan = vrp.solve(line_plan([0, 400, 0, 800]), config=config, constraints=[*others, IdleTimeCost(weight=1)])
    assert plan.score.soft == -620  # C0, C2, C1, C3: 600 s of driving and 20 s of waiting
```

```sh
uv run pytest -q tests/vehicle_routing tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
ctest --test-dir build --output-on-failure     # this use case's: vrp_test, vrp_plugin_test, vrp_group_moves_test
```

The other tests find the new constraint by themselves. `vrp_plugin_test` walks at random with every constraint at a weight, and compares each vehicle's cost with a fresh calculation and every preview with the score after the move.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `vrp.constraint_info()`, and a line to `CHANGELOG.md`.

**On a problem of your own**, solve with every score checked the same way, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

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
| a function of each visit's late minutes | [`LateCurveCost`](../../../optimaru/vehicle_routing/cpp/vrp/score/constraint/late_curve.hpp) with that function; no class of your own | the same as `maxEndTimeCost` | below |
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

`cost()` stays as it is. `piecewise_cost()` returns exactly what `cost()` returns for the written-out route, or `false` to decline. On plans with windows nothing is gained.

**More rules**

- **Answer the preview in a global.** One global constraint without `supports_preview()` switches the previews off for the whole assembly. Every candidate is then applied, scored and undone, and the iterated local search does not run.
- **Keep `on_reset()` light**: at most one pass over the visits. It runs on every rebuild of the score, and a rejected ruin, route elimination or iterated local search step causes one: about once in eleven steps.
- **Say where it costs nothing.** Override `costsNothingOn(vehicle)` when a vehicle field, or something the plan may not have, switches the constraint on. Set such a plan flag in `on_reset()` before you call the base's `on_reset()` (`visit_order_cost.hpp`).
- **Say when equal vehicles score equally.** Override `tells_alike_lists_apart()` to return false when the constraint reads nothing of a vehicle that `lists_alike` (`model/domain.hpp`) does not compare. The default, true, is safe but makes the search try every empty vehicle instead of one of each kind.
- **A new `Vehicle` field** that a constraint reads goes into `lists_alike` too. `vrp_plugin_test` counts the fields and stops the build until you raise the count. It does not notice a renamed or replaced field.
- **Keep raw costs whole numbers**, so sums stay exact.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- The checks against `vrp::reference::score` (`tests/vehicle_routing/cpp/vrp_reference.hpp`), an independent recompute of the capacities, windows, end times and driving times, if the constraint costs something on their plans. Waiting does: add its cost there.
- `vrp_plugin_test` also asks that its random walk reaches a cost above 0 for every constraint that is on. Waiting does. A constraint that reads a new field needs that field in `busyInstance()`.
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

In thousand steps per second (0.22.0, one thread of an Apple M4 Max with other work running, median of 7 runs):

| Assembly | This plan | Every window open all day |
| --- | --- | --- |
| the defaults | 103 to 108 | 107 to 110 |
| + the example of step 2 at weight 0.1 | 30 | 54 |
| + the example of step 4 at weight 0.1 | 29 | 88 |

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
| `_constraints/<subject>_cost.py` | new | | | the default in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/vehicle_routing/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/vehicle-routing/README.md`, `CHANGELOG.md` | | a row, a line | | defaults, score text, usage example |
| `tests/vehicle_routing/cpp/vrp_reference.hpp` and the other tests | | | | the cost, expected scores |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
