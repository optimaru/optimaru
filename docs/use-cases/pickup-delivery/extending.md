# Pickup and delivery: adding a constraint, step by step

Add a constraint to pickup and delivery in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `rideTimeCost`: the seconds each request spends on board, from leaving its pickup to reaching its dropoff. No constraint of this engine prices that. (The Enterprise `max_ride_time_cost` prices the seconds over a limit.)

## How a plan is scored

- The score is kept per **unit**: one vehicle. Its **members** are the stops of its route, in order. The unassigned stops form one more list, the pool.
- A move changes one or two routes, so only those are scored again. A **global** constraint looks across routes and is told about every changed one: the three coupling constraints (both stops routed, same vehicle, pickup first), `unassigned_requests_cost` and `request_group_cost`.
- Every solve scores on an assembly of components (`cpp/pdp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- Before a move is made, the engine asks what the changed routes would cost (a **move preview**). It hands over each candidate route as pieces of the routes that exist. A rejected move is never written.
- Most of them read one shared context, `RouteWalks` ([`route_walks.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/route_walks.hpp)): the driving, end time, lateness and load along every route. It walks a candidate once, from the first stop that differs.
- A constraint says in `costsNothingOn(vehicle)` when a vehicle can cost nothing, for example because it does not set the limit. The engine then never asks it about that vehicle.
- The full recompute, `calculateScore()` in `cpp/pdp/solver.cpp`, scores a finished plan with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`. The [table in the guide](README.md#constraints) shows which constraints wait for a weight or a field: check it before you write a new one.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/common.hpp) by what the constraint reads:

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

// Off by default (weight 0). Seconds on board. Per vehicle: the sum over the requests it picks up
// and then drops off of (arrival at the dropoff - departure from the pickup). The coupling
// constraints price a request whose stops are apart or in the wrong order.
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

**2. The Python spec**, `optimaru/pickup_delivery/_constraints/ride_time_cost.py`:

```python
from ..._constraint import Constraint


class RideTimeCost(Constraint):
    """Seconds each request spends on board, pickup to dropoff. Default: soft, weight 0 (off)."""

    name = "ride_time_cost"
    label_en = "Ride time"
    label_ko = "탑승 시간"
    description_en = (
        "For every request a vehicle picks up and then drops off, the seconds from leaving the pickup to "
        "arriving at the dropoff. One unit of cost is one second on board; 0 means nothing is carried. "
        "Off by default (weight 0)."
    )
    description_ko = (
        "한 차량이 픽업한 뒤 하차하는 요청마다 픽업 지점에서 출발해 하차 지점에 도착할 때까지 걸린 시간(초)을 "
        "더합니다. 1초가 비용 1이며, 0이면 운송하는 요청이 없습니다. 기본 가중치가 0이라 가중치를 "
        "지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`pdp` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=pickup_delivery
uv sync                                    # rebuilds optimaru.pickup_delivery._core
```

The build also rewrites `optimaru/pickup_delivery/_catalog.py`, which imports the class and makes its instance `ride_time_cost`. Commit that file with yours.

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

This prints 96,370 seconds on board and 19,905 of driving. At weight 0 the same solve leaves 231,522 seconds on board and drives 15,394 (0.22.0).

## 3. Check it

**A test file of its own**, `tests/pickup_delivery/test_ride_time_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""ride_time_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import RideTimeCost, get_constraints

from .._settings import step_limited


def line_plan(route):
    """p1 d1 p2 d2 at places 1 to 4, 100 s apart, with 60 s of service each. The vehicle leaves place 0 at 0."""
    seconds = [[100 * abs(a - b) for b in range(5)] for a in range(5)]
    stops = enumerate(["p1", "d1", "p2", "d2"])
    nodes = [pdp.Node(name, i + 1, 0, 10_000, 60, i // 2, i % 2 == 0) for i, name in stops]
    requests = [pdp.Delivery("r1", 0, 1, 4), pdp.Delivery("r2", 2, 3, 4)]
    vehicle = pdp.Vehicle("V", 10, 0, 0)
    vehicle.node_indices = route
    places = [pdp.Location(0, 0)] * 5
    plan = pdp.PdpRoutePlan("line", places, [vehicle], nodes, requests, durations=[seconds], distances=[seconds])
    plan.rebuild_unassigned_pool()
    return plan


@pytest.mark.parametrize(
    ("route", "on_board"),
    [
        ([0, 1, 2, 3], 200),  # r1 from 160 to 260, r2 from 480 to 580
        ([1, 0, 2, 3], 100),  # d1 before p1: only r2 counts, from 680 to 780
        ([1, 0], 0),
    ],
)
def test_the_cost_by_hand(route, on_board):
    costs = pdp.constraint_costs(line_plan(route))["ride_time_cost"]["costs"]
    assert costs == [on_board, 0]  # the vehicle, the unassigned stops


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "ride_time_cost"]
    config = step_limited(pdp, 2_000)
    config.run.full_assert = True
    plan = pdp.solve(line_plan([]), config=config, constraints=[*others, RideTimeCost(weight=1)])
    assert plan.score.soft == -600  # p1 d1 p2 d2: 400 s of driving and 200 s on board
```

```sh
uv run pytest -q tests/pickup_delivery tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=pickup_delivery && cmake --build build -j
ctest --test-dir build --output-on-failure     # this use case's: pdp_test, pdp_plugin_test, pdp_request_moves_test
```

The other tests find the new constraint by themselves. `pdp_plugin_test` walks at random with every constraint at a weight, and compares each vehicle's cost with a fresh calculation and every preview with the score after the move.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `pdp.constraint_info()`, and a line to `CHANGELOG.md`.

**On a problem of your own**, solve with every score checked the same way, and every preview against the score after the move. A difference raises `RuntimeError` ("Score corruption: ..."):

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
- **Answer the preview in a global.** One global constraint without `supports_preview()` and `preview_cost()` (or `supports_piecewise_preview()` and `piecewise_preview_cost()`) makes the engine apply every move, score it and undo the rejected ones.
- **Allocate nothing in `cost()`.** Size buffers in `on_reset()` and clear them after each call. Keep `on_reset()` to one pass over the requests: with `strategies.route_elimination_weight` above 0 it runs often, once per rejected elimination.
- **Keep raw costs whole numbers**, so sums stay exact.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

**The example.** Ride time looks back from every dropoff to its pickup, so the shared walk cannot carry it as a sum. What can go is the vector it allocates in each call. This version keeps one slot per request (`mutable`, since `cost()` is `const`; include `<limits>` and `<vector>`):

```cpp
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
        for (int nodeIndex : m) {  // clear the slots for the next call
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

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- The checks against `pdp::reference::score` (`tests/pickup_delivery/cpp/pdp_reference.hpp`), an independent recompute of the capacities, windows, couplings, unassigned requests and driving times, if the constraint costs something on their plans. Ride time does: add its cost there.
- `pdp_plugin_test` also asks that its random walk reaches a cost above 0 for every constraint that is on. Ride time does. A constraint that reads a new field needs that field in `busyInstance()`.
- Checks that expect driving to be the whole soft score, in `pdp_test`, `pdp_plugin_test` and `tests/pickup_delivery/test_solve.py`.
- `pdp_request_moves_test`: with ride time priced, the check that the request moves reach better plans in the same number of steps does not hold on its five seeds.
- The constraint table and the score text in [README.md](README.md), [python.md](python.md), the Python docstrings, and `CHANGELOG.md`.
- The CP-SAT model of the benchmark ([`constraints.py`](../../../benchmarks/pickup-delivery/cpsat/pickup_delivery_cpsat/model/constraints.py)): add a plugin that subclasses the spec to `REGISTRY`, or the name to `ENGINE_ONLY` in `cpsat/tests/test_solve.py`.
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
| the defaults | 91.7 |
| the defaults, picked | 92.6 |
| + the example at weight 0 | 93.9 |
| + the example of step 2 at weight 0.1 | 81.0 |
| + the example of step 4 at weight 0.1 | 85.8 |
| the example on by default (step 5) | 80.6 |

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
| `_constraints/<subject>_cost.py` | new | | | the default in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/pickup_delivery/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/pickup-delivery/README.md`, `CHANGELOG.md` | | a row, a line | | defaults, score text |
| `tests/pickup_delivery/cpp/pdp_reference.hpp` and the other tests | | | | the cost, expected scores |
| `benchmarks/pickup-delivery/cpsat` (the model, its tests, the lists) | | | | the same constraint, the lists |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
