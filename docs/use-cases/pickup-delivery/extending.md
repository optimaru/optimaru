# Pickup and delivery: adding a constraint, step by step

Add a constraint to pickup and delivery in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its twenty-four constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `rideTimeCost`: the seconds each request spends on board, from leaving its pickup to reaching its dropoff. No existing constraint prices that.

## How a plan is scored

- The score is kept per **unit**: one vehicle. Its **members** are the stops of its route, in order. The unassigned stops form one more list, the pool.
- A move changes one or two routes, so only those are scored again. A **global** constraint looks across routes and is told about every changed one: the three coupling constraints (both stops routed, same vehicle, pickup first), `unassigned_requests_cost` and `request_group_cost`.
- Every solve scores on an assembly of components (`cpp/pdp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- Before a move is made, the engine asks what the changed routes would cost (a **move preview**). It hands over each candidate route as pieces of the routes that exist. A rejected move is never written.
- Fifteen of the twenty-four read one shared context, `RouteWalks` ([`route_walks.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/route_walks.hpp)): the driving, end time, lateness and load along every route. It walks a candidate once, from the first stop that differs.
- A constraint says in `costsNothingOn(vehicle)` when a vehicle can cost nothing, for example because it does not set the limit. The engine then never asks it about that vehicle.
- `ScoreCalculator` (`cpp/pdp/score/calculation/score_calculator.cpp`) recomputes from nothing the seven constraints every plan has: `vehicle_capacity_cost`, `max_end_time_cost`, the three coupling constraints, `unassigned_requests_cost` and `travel_time_cost`. `pdp_plugin_test` compares it with the assembly on plans that use no other field.

## 1. Change a constraint that exists

```python
import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import LatencyCost, MaxEndTimeCost, get_constraints

plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)
changed = {"max_end_time_cost", "latency_cost", "vehicle_fixed_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    MaxEndTimeCost(level="soft", weight=600),                          # hard by default
    LatencyCost(weight=0.01),                                          # off by default (weight 0)
]                                                                      # vehicle_fixed_cost: dropped
pdp.solve(plan, time_limit_seconds=10, constraints=picks)              # solves in place
```

To try weights without solving again, score a finished plan with other picks:

```python
from optimaru.pickup_delivery.constraints import score

raw = pdp.constraint_costs(plan, picks)  # raw cost of every constraint, per vehicle
print(score(raw, picks))                 # the (hard, soft) those picks give this plan, medium folded in
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`. The [table in the guide](README.md#constraints) shows which of the twenty-four wait for a weight or a field: check it before you write a new one.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base by what the constraint reads. All are in [`score/constraint/common.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/common.hpp):

| The constraint reads | Base | You write |
| --- | --- | --- |
| a figure of one route that `RouteWalks` keeps (driving, end time, lateness, load, stops) | `detail::RouteWalksConstraint` | `of(vehicle, totals)` |
| anything else of one route, and is 0 for the pool | `detail::PerVehicleConstraint` | `cost(plan, unit, members)` |
| one route, and prices the pool too (`required_vehicle_cost`, `squared_order_age_cost`) | `PdpUnitConstraint` | `cost()`, the pool included |
| both stops of each request, wherever they sit | `RequestCouplingConstraint` | `requestCost(plan, delivery, pickupUnit, pickupPosition, dropoffUnit, dropoffPosition)` |
| anything else across routes (`request_group_cost`) | `PdpGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` |

The example reads the arrival times of one route, so it takes the second.

**1. The component**, `optimaru/pickup_delivery/cpp/pdp/score/constraint/ride_time_cost.hpp`:

```cpp
#ifndef PDP_SCORE_CONSTRAINT_RIDE_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_RIDE_TIME_COST_HPP

#include <utility>

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Soft, weight 0 (opt-in, default_enabled = false): rideTimeCost — how long
// a request stays on board. Raw cost per vehicle = the sum over the requests
// it picks up and then drops off of (arrival at the dropoff - departure from
// the pickup), in seconds; 0 = the vehicle carries nothing (and the pool
// list). A request whose dropoff is not behind its pickup on this route
// counts nothing here: the coupling constraints price it. Give it a weight to keep
// goods or passengers from being driven around.
struct RideTimeCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RideTimeCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("rideTimeCost", weight, kDefaultLevel) {}
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        Seconds ride = 0;
        std::vector<std::pair<int, Seconds>> onBoard;  // request, when it left its pickup
        detail::walkRoute(p, u, m, [&](int nodeIndex, Seconds arrival) {
            const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
            if (node.pickup) {
                onBoard.emplace_back(node.deliveryIndex,
                                     std::max(arrival, node.minStartTime) + node.serviceDuration);
                return;
            }
            for (const auto& [request, leftAt] : onBoard) {
                if (request == node.deliveryIndex) ride += arrival - leftAt;
            }
        });
        return static_cast<double>(ride);
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_RIDE_TIME_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `ride_time_cost` from it.
- `cost()` reads the plan's facts and its arguments only. It never reads `Node::vehicleIndex` or `Node::arrivalTime`: those describe the routes as last scored, not the candidate.
- For times, `detail::walkRoute(plan, unit, members, onNode)` calls `onNode(nodeIndex, arrival)` in route order and returns the driving seconds. `detail::routeMetrics(plan, unit, members)` returns the driving seconds, the end time and the summed latency.
- `Node::deliveryIndex` is a stop's request; `Node::pickup` says which of the two stops it is.
- Do not price what another constraint prices. Here a request with its dropoff first, or on another vehicle, adds nothing: the coupling constraints price it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`.
- A medium weight is in medium units (`unassignedRequestsCost`: 1 per minute of service left out). The domain folds medium into the engine's score itself, as `medium * 10^9 + soft` (`kMediumFold` in `domain.hpp`).
- A hard constraint returns whole numbers: a hard contribution is rounded per vehicle. Choose its weight against `ScoreCalculator::kCouplingPenalty` (1000: the couplings, required vehicle, groups) and `ScoreCalculator::kPinnedPenalty` (10^12: pinned stops).

**2. The assembly**, `cpp/pdp/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<RideTimeCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score. The catalog lists the unit constraints first and the globals after them, so the new one follows `profilePreferredRequestCost`.

**3. The Python spec**, `optimaru/pickup_delivery/_constraints/ride_time_cost.py`:

```python
from ..._constraint import Constraint


class RideTimeCost(Constraint):
    """Seconds each request spends on board, pickup to dropoff. Default: soft, weight 0 (opt-in)."""

    name = "ride_time_cost"
    label_en = "Ride time"
    label_ko = "탑승 시간"
    description_en = (
        "For every request a vehicle picks up and then drops off, the seconds from leaving the pickup to "
        "arriving at the dropoff. One unit of cost is one second on board; 0 means nothing is carried. "
        "Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량이 픽업한 뒤 하차하는 요청마다, 픽업 지점을 떠난 때부터 하차 지점에 도착할 때까지의 시간(초)을 "
        "더합니다. 차량에 실려 있는 1초가 비용 1이며, 0이면 실어 나르는 요청이 없습니다. 기본 가중치가 "
        "0이므로 쓰려면 가중치를 직접 지정해야 합니다."
    )
```

**4. Its default instance**, in `optimaru/pickup_delivery/constraints.py`: the import `from ._constraints.ride_time_cost import RideTimeCost`, `ride_time_cost = RideTimeCost()` with the other instances, that instance in `_DEFAULTS` after `profile_preferred_request_cost`, and both names in `__all__`.

Build and use it (`pdp` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=pickup_delivery
uv sync --reinstall-package optimaru       # rebuilds optimaru.pickup_delivery._core
```

```python
from optimaru.pickup_delivery.constraints import RideTimeCost

others = [spec for spec in get_constraints() if spec.name != "ride_time_cost"]
picks = [*others, RideTimeCost(weight=0.1)]
plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)
config = pdp.SolverConfig()
config.stop.step_limit = 300_000
config.run.random_seed = 1
pdp.solve(plan, config=config, constraints=picks)
raw = pdp.constraint_costs(plan, picks)
print(sum(raw["ride_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

This prints 99,762 seconds on board and 19,769 of driving. At weight 0 the same solve leaves 247,373 seconds on board and drives 15,926 (0.20.0).

## 3. Check it

**Cases worked out by hand**, in `verifyRawCostsByHand()` of `tests/pickup_delivery/cpp/pdp_plugin_test.cpp`. Their plan, `buildHandInstance()`, has four stops 100 s apart on a line, with 60 s of service each. Vehicle 0 serves p1 d1 p2 d2 and arrives at 100, 260, 420 and 580. `byHand()` takes a positive and a zero case, each with the raw cost of vehicle 0, vehicle 1 and the pool:

```cpp
    // p1 is left at 160 and d1 reached at 260, p2 left at 480 and d2 reached
    // at 580: 100 + 100 s on board.
    byHand(
            "rideTimeCost", keep, {200.0, 0.0, 0.0},
            [](PdpRoutePlan& p) { p.vehicles[0].nodeIndices.clear(); }, none);
    // d1 before p1: r1 counts nothing (pickupBeforeDropoffCost prices it).
    // r2: p2 left at 680, d2 reached at 780.
    byHand(
            "rideTimeCost", [](PdpRoutePlan& p) { p.vehicles[0].nodeIndices = {1, 0, 2, 3}; },
            {100.0, 0.0, 0.0}, [](PdpRoutePlan& p) { p.vehicles[0].nodeIndices = {1, 0}; }, none);
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=pickup_delivery && cmake --build build -j
ctest --test-dir build --output-on-failure     # pdp_test, pdp_plugin_test, pdp_request_moves_test
uv run pytest -q tests/pickup_delivery tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the new one:

| File | What to add |
| --- | --- |
| `tests/pickup_delivery/cpp/pdp_plugin_test.cpp` | in `verifyCatalog()`, the count and the row `rowIs<RideTimeCost>(rows[19], "rideTimeCost", Level::Soft, 0.0, false)`. The five globals become rows 20 to 24 |
| `tests/pickup_delivery/test_constraint_specs.py` | the list in `test_list_constraints_matches_the_spec_names`, and `EXPECTED_INFO` |
| [README.md](README.md) | the row in the constraint table, equal to `pdp.constraint_info()` |
| `constraints.py`, `_core.pyi`, `common.hpp`, `constraints.hpp`, `examples/pickup-delivery.ipynb` | the counts and lists in the text |

**Incremental against full.** Solve with every score checked against a full recompute, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
pdp.solve(plan, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

The component of step 2 gets each candidate route written out and walks all of it. The ones that read `RouteWalks` share one walk, which starts at the first changed stop. What each kind costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a figure of the route that `RouteWalks` keeps | `detail::RouteWalksConstraint` and a static `of(vehicle, totals)` | one shared walk from the first changed stop | [`latency_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/latency_cost.hpp), [`vehicle_capacity_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/vehicle_capacity_cost.hpp) |
| another sum along the walk | the same, and a field of `RouteWalks::State` and `Totals` that `step()` adds to | the same walk | `latency` in [`route_walks.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/route_walks.hpp) |
| any other function of one route | `detail::PerVehicleConstraint` with `cost()` over `members` | each changed route written out, and one walk of it | step 2 |
| a term per request over both stops | `RequestCouplingConstraint`: `requestCost()` | one call per request the move touches, before and after | [`paired_request_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/paired_request_cost.hpp) |
| anything else across routes | `PdpGlobalConstraint` with `supports_preview()` and `preview_cost()` | what your preview costs | [`request_group_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/request_group_cost.hpp) |

- **Say where it costs nothing.** When a vehicle field switches the constraint on, override `costsNothingOn(vehicle)`, as [`max_route_radius_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/max_route_radius_cost.hpp) does.
- **In `requestCost()`, read the arguments, not the plan's routes.** It is asked about places a request does not have yet.
- **Answer the preview in a global.** One global constraint without `supports_preview()` and `preview_cost()` (or `supports_piecewise_preview()` and `piecewise_preview_cost()`) makes the engine apply every move, score it and undo the rejected ones. The scores stay right, but the search is slower.
- **Allocate nothing in `cost()`.** Size buffers in `on_reset()` and clear them after each call. Keep `on_reset()` to one pass over the requests: with `strategies.route_elimination_weight` above 0 it runs often, once per rejected elimination.
- **Keep raw costs whole numbers**, so sums stay exact.

**The example.** Ride time looks back from every dropoff to its pickup, so the shared walk cannot carry it as a sum. What can go is the vector it allocates in each call. This version keeps one slot per request (`mutable`, since `cost()` is `const`):

```cpp
    // One slot per request, sized once per rebuild: cost() below then needs
    // no allocation and no search for a dropoff's pickup.
    void on_reset(const PdpRoutePlan& plan) override {
        PerVehicleConstraint::on_reset(plan);
        leftAt_.assign(plan.deliveries.size(), kNotOnBoard);
    }
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        Seconds ride = 0;
        detail::walkRoute(p, u, m, [&](int nodeIndex, Seconds arrival) {
            const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
            Seconds& leftAt = leftAt_[static_cast<std::size_t>(node.deliveryIndex)];
            if (node.pickup) {
                leftAt = std::max(arrival, node.minStartTime) + node.serviceDuration;
            } else if (leftAt != kNotOnBoard) {
                ride += arrival - leftAt;
            }
        });
        for (int nodeIndex : m) {  // scratch, cleared after use
            const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
            leftAt_[static_cast<std::size_t>(node.deliveryIndex)] = kNotOnBoard;
        }
        return static_cast<double>(ride);
    }

private:
    static constexpr Seconds kNotOnBoard = std::numeric_limits<Seconds>::min();
    mutable std::vector<Seconds> leftAt_;  // request -> when it left its pickup
```

`cost()` returns the same numbers, so the solves end on the same score. The slots must be clear after every call: the next one can be a preview of another route.

## 5. Turn it on by default

Do this when every solve should use the constraint. The search follows the weight by itself. The full recompute must follow too when the constraint costs something on a plan that sets no extra field, as this one does: `verifyAssemblyParity()`, `verifyIncremental()` and `verifyMediumLevel()` of `pdp_plugin_test` fail until both agree.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The full recompute**, `cpp/pdp/score/calculation/score_calculator.cpp`: include the header, read the weight into a `kRideWeight` next to `kTravelWeight`, add the weight and the level to the two `static_assert`s, and add the term to `ScoreCalculator::score()`:

```cpp
    // --- Soft: rideTimeCost, seconds on board ---
    // From the pickup's departure to the dropoff's arrival, for every request
    // whose two stops ride one vehicle, pickup first.
    for (const Delivery& delivery : plan.deliveries) {
        const Node& pickup = plan.nodes[static_cast<std::size_t>(delivery.pickupNodeIndex)];
        const Node& dropoff = plan.nodes[static_cast<std::size_t>(delivery.dropoffNodeIndex)];
        if (pickup.vehicleIndex < 0 || pickup.vehicleIndex != dropoff.vehicleIndex) continue;
        if (position[static_cast<std::size_t>(delivery.pickupNodeIndex)] >
            position[static_cast<std::size_t>(delivery.dropoffNodeIndex)])
            continue;
        const Seconds leftAt =
                std::max(pickup.arrivalTime, pickup.minStartTime) + pickup.serviceDuration;
        score.soft -= kRideWeight * (dropoff.arrivalTime - leftAt);
    }
```

**3. What states a default score**, and changes with it

- The row in `verifyCatalog()`, and `EXPECTED_INFO`.
- Checks that expect driving to be the whole soft score, in `pdp_test`, `pdp_plugin_test` and `tests/pickup_delivery/test_pdp.py`.
- `pdp_request_moves_test`: with ride time priced, the check that the request moves reach better plans in the same number of steps does not hold on its five seeds.
- The constraint table and the score text in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings, and `CHANGELOG.md`.
- The CP-SAT model of the benchmark ([`constraints.py`](../../../benchmarks/pickup-delivery/cpsat/pickup_delivery_cpsat/model/constraints.py)): add a plugin that subclasses the spec to `REGISTRY`, or the name to `ENGINE_ONLY` in `cpsat/tests/test_solve.py` and `test_model.py`.
- The benchmark passes its own lists (`ENGINE_CONSTRAINTS`, `CPSAT_CONSTRAINTS` in `cpsat/pickup_delivery_cpsat/public_benchmark.py`), so a new default enters it only when both lists and the CP-SAT model have it.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import get_constraints

steps = 300_000
for label, picked in (("default", None), ("picks", get_constraints())):
    plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)  # solve() works in place
    config = pdp.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    pdp.solve(plan, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e3:5.1f} k steps/s  {plan.score}")
```

Both lines must end on the same score.

Measured on this instance (100 requests, 10 vehicles; optimaru 0.20.0, one thread of an Apple M4 Max, CPU time, median of seven runs). Differences of a few percent are noise.

| Assembly | Thousand steps per second |
| --- | --- |
| twenty-four constraints, default | 91.7 |
| twenty-four constraints, picked | 92.6 |
| + the example at weight 0 | 93.9 |
| + the example of step 2 at weight 0.1 | 81.0 |
| + the example of step 4 at weight 0.1 | 85.8 |
| twenty-five constraints by default (step 5) | 80.6 |

Compare two rates only when both solves end on the same score, as steps 2 and 4 do. Other rows visit other plans.

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)
    pdp.solve(plan, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = pdp.constraint_costs(plan, picks)
    print(seed, plan.score, sum(raw["ride_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

For a constraint that is on by default, `./build/pickup_delivery/pdp_demo 60 6 10` (requests, vehicles, seconds) solves a generated instance: compare a build from before the change with one from after it. The commands for the Li & Lim instances and CP-SAT are in the [benchmark README](../../../benchmarks/pickup-delivery/README.md).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/pdp/score/constraint/<subject>_cost.hpp` | new | | `on_reset`, slots | weight |
| `cpp/pdp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/ride_time_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | the default in the text |
| `tests/pickup_delivery/cpp/pdp_plugin_test.cpp` | | cases, catalog row | | catalog row, expected soft scores |
| `tests/pickup_delivery/test_constraint_specs.py` | | lists | | `EXPECTED_INFO` |
| `docs/use-cases/pickup-delivery/README.md`, `python.md`, `_core.pyi`, the notebook | | table row, counts | | defaults, score text |
| `cpp/pdp/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/pickup_delivery/cpp/pdp_test.cpp`, `pdp_request_moves_test.cpp`, `test_pdp.py` | | | | expected scores |
| `benchmarks/pickup-delivery/cpsat` (the model, its tests, the lists) | | | | the same constraint, the lists |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
