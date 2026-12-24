# Pickup and delivery: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its
twenty-four constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | two C++ test cases, a catalog row, two lists in the tests |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `rideTimeCost` measures how many seconds each request spends on board,
from departure at pickup to arrival at dropoff. `travel_time_cost` prices the driving and
`latency_cost` the time from the vehicle's departure to each stop; no constraint prices how
long the goods or passengers ride. Every snippet below was compiled and run, and every figure
measured, on 0.20.0, the first release with a single scoring path. Timing results may vary
with the solver version.

## How a plan is scored

A request is a pickup and a dropoff, and each stop is given a place on a
vehicle's route. The score is kept per **unit**: one vehicle, with the stops of
its route, in order, as its **members**. Stops on no route sit in one more list,
the unassigned pool; only `required_vehicle_cost` and `squared_order_age_cost`
evaluate it. A move changes one or two routes, so only those are scored again. A
constraint that has to see both stops of a request wherever they are (the three coupling
constraints, `unassigned_requests_cost`, `request_group_cost`) is a global constraint
and is told about every changed route.

Every solve scores on an **assembly**: one component per constraint, `cpp/pdp/score/constraint/`.

| | `pdp.solve(plan)` | `pdp.solve(plan, constraints=[...])` |
| --- | --- | --- |
| Constraints | the twenty-four, at their defaults | the ones you list, with your settings |
| Steps per second | 91.7 thousand | 92.6 thousand |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(plan, calculator)`: one start) |

The speeds are the generated instance `pdp.build_random_instance(100, 10, seed=7)`
(100 requests, so 200 stops, and 10 vehicles), 300,000 steps, one thread of an
Apple M4 Max; [step 6](#6-measure) has the script. With one seed and a step limit the two make the
same moves and end on the same plan.

Fifteen of the twenty-four read one shared context, `RouteWalks`
([`route_walks.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/route_walks.hpp)).
It keeps the walk of every route stop by stop: the driving, the end time, the lateness, the load.
Before a move is made, the engine asks what the changed routes would cost (a **move preview**) and
hands over each candidate route as pieces of the routes that exist. The context walks a candidate
once, from the first stop that differs, and the eleven constraints that read a figure of a route
all read that walk. It also says which requests the move touches, so the four coupling globals
price those again and no others. A move that is rejected is never written.

A constraint that costs nothing on a vehicle whatever it drives (a limit the vehicle does not set)
says so in `costsNothingOn()`, and the engine never asks it there. So the limits a plan does not
use take no time.

`ScoreCalculator` (`cpp/pdp/score/calculation/score_calculator.cpp`) computes, from nothing, the
seven constraints every plan has: `vehicle_capacity_cost`, `max_end_time_cost`, the three coupling
constraints, `unassigned_requests_cost` and `travel_time_cost`. It is there to check the assembly:
`pdp_plugin_test` compares the two on 300 random route layouts and over 1,500 random list moves, on
plans that set no vehicle limit, pin nothing, bind no request, group none and list no profile
requests.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import LatencyCost, MaxEndTimeCost, get_constraints

plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)
changed = {"max_end_time_cost", "latency_cost", "vehicle_fixed_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/pickup_delivery/constraints.py).
Stop here if the constraint you need is one of the twenty-four: five are objectives that
wait for a weight (`travel_distance_cost`, `enclosing_circle_radius_cost`,
`route_duration_cost`, `latency_cost`, `squared_order_age_cost`), nine cost nothing until a vehicle or a
request sets their field (`max_travel_time`, `max_route_duration`, `max_end_time`,
`max_stops`, `max_route_radius_meters`, `min_load_ratio`, `fixed_cost`,
`pinned_stops`, `required_vehicle`), `request_group_cost` until two requests
share a `group`, and two until a travel profile lists requests (`forbidden_requests`,
`preferred_requests`).

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

Seventeen of the nineteen per-route constraints derive from one base in
[`score/constraint/common.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/common.hpp),
`detail::PerVehicleConstraint`. You write one function, `cost(plan, unit, members)`: the raw cost of
vehicle `unit` driving the stops `members` in that order. It reads the plan's facts and its
arguments, and never `Node::vehicleIndex` or `Node::arrivalTime`: those describe the routes as they
were last scored, not the candidate the engine asks about. `common.hpp` derives a route's times from
its members instead: `detail::walkRoute(plan, unit, members, onNode)` calls `onNode(nodeIndex,
arrival)` in route order and returns the driving seconds, and `detail::routeMetrics(plan, unit,
members)` returns the driving seconds, the route's end time and the summed latency. A node knows its
request (`Node::deliveryIndex`) and whether it is the pickup (`Node::pickup`).

Pick the base by what the constraint reads:

| The constraint reads | Base | You write |
| --- | --- | --- |
| a figure of one route the shared walk keeps (driving, end time, lateness, load, stops) | `detail::RouteWalksConstraint` | `of(vehicle, totals)` |
| anything else of one route, and is 0 for the pool | `detail::PerVehicleConstraint` | `cost()` |
| one route, and prices the pool too (`required_vehicle_cost`, `squared_order_age_cost`) | `PdpUnitConstraint` | `cost()`, the pool included |
| both stops of each request, wherever they sit | `RequestCouplingConstraint` | `requestCost(plan, delivery, pickupUnit, pickupPosition, dropoffUnit, dropoffPosition)` |
| anything else across routes (`request_group_cost`) | `PdpGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` |

The example reads one route's arrival chain, so it is one function. Four edits:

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

The name passed to the base, `"rideTimeCost"`, is the struct name with a lower-case
first letter. Python derives `ride_time_cost` from it. A request whose dropoff comes
first, or rides another vehicle, adds nothing: `pickupBeforeDropoffCost` and
`sameVehicleCost` price that, and a constraint priced twice would push the search twice.

The defaults live in these two constants and nowhere else; Python reads them through
`pdp.constraint_info()`. `kDefaultLevel` is `Hard`, `Medium` or `Soft`, and the weight
is in units of that level. A medium constraint states its weight in medium units
(`unassignedRequestsCost`: 1, one medium unit per minute of service left out): the
domain folds the medium level into the engine's score itself, as
`medium * 10^9 + soft` (`kMediumFold` in `domain.hpp`), so no weight carries the
10^9. A hard constraint returns whole numbers, because a hard contribution is rounded per
vehicle. The coupling constraints, `requiredVehicleCost` and `requestGroupCost` default to
`ScoreCalculator::kCouplingPenalty` (1000) and `pinnedStopsCost` to
`ScoreCalculator::kPinnedPenalty` (10^12); a new hard constraint picks its weight against
those.

**2. The assembly**, `cpp/pdp/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<RideTimeCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no solve changes and the full recompute stays as it is. The
catalog lists the unit constraints first and the globals after them, so the new
constraint comes after `profilePreferredRequestCost` whatever line it is emplaced on.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/pickup_delivery/_constraints/ride_time_cost.py`:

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

**4. Its default instance**, in `optimaru/pickup_delivery/constraints.py`: the import `from ._constraints.ride_time_cost import RideTimeCost`, `ride_time_cost = RideTimeCost()`
with the other instances, that instance in `_DEFAULTS` after
`profile_preferred_request_cost` (`_DEFAULTS` is in `list_constraints()` order: the unit
constraints, then the five globals), and both names in `__all__`.

Build and use it:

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

On the generated plan that prints 99,762 seconds on board and 19,769 of driving. A
default solve of the same length (`constraints=None`) leaves 247,373 seconds on board
and drives 15,926: at weight 0.1 the search drives 24% more to cut the ride time by
60%.

What the base gave you: the engine calls `cost()` for the routes a move changes and
for no others, never asks about the pool list, and reports the constraint per vehicle in
`constraint_costs()`.

## 3. Check it

**Cases worked out by hand**, in `tests/pickup_delivery/cpp/pdp_plugin_test.cpp`,
next to the other cases of `verifyRawCostsByHand()`. Their plan
(`buildHandInstance()`) has four stops 100 s apart on a line, 60 s of service each,
windows open all day; vehicle 0 serves p1 d1 p2 d2 and arrives at 100, 260, 420 and
580. `byHand()` takes a positive and a zero case, each with the raw cost of vehicle 0,
vehicle 1 and the pool:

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

**The counts.** A twenty-fifth constraint fails one check of `pdp_plugin_test` and three
Python tests. Update them:

- `pdp_plugin_test.cpp`: `rows.size() == 24` in `verifyCatalog()`. Add the row after
  `profilePreferredRequestCost`, `rowIs<RideTimeCost>(rows[19], "rideTimeCost", Level::Soft,
  0.0, false)`; the five globals become rows 20 to 24;
- `tests/pickup_delivery/test_constraint_specs.py`: the list in
  `test_list_constraints_matches_the_spec_names`, and `EXPECTED_INFO`, which
  `test_constraint_info_reports_the_cpp_defaults` and
  `test_weight_none_means_the_component_default` read.

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
pdp.solve(plan, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

`pdp_plugin_test` does the same for the default assembly, which now holds the constraint
at weight 0: 1,500 random list moves against `ScoreCalculator::score`, and a 2-second
solve under `ScoreChecks::Full`. A constraint at weight 0 is not asked on a move, so those
check the others; the solve above, with the constraint picked, is what checks it.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `pdp.constraint_info()`; add the row. The constraints are
also counted or listed in the text under the README table ("the nineteen per-vehicle
unit constraints", "the five opt-in objectives"), in the docstrings of
`constraints.py` and `_core.pyi`, and in the comments of `common.hpp` and
`constraints.hpp`. The notebook `examples/pickup-delivery.ipynb` prints the
constraint list.

## 4. Make it cheaper per move

Before a move is made, every constraint with a weight is asked for the cost of each route the move
would change (see [How a plan is scored](#how-a-plan-is-scored)). The component of step 2 has the
candidate route written out for it and walks it from the depot; the ones that read `RouteWalks`
share one walk that starts at the first changed stop. Counted with a throwaway counter in the
example on the generated plan, over 300,000 steps: 5.1 calls of `cost()` per step at weight 0.1,
and 30 in the whole solve at weight 0, all from rebuilds of the score. So a constraint left at
weight 0 costs a move nothing.

What each kind of constraint costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a figure of the route that `RouteWalks` keeps (driving, end time, lateness, load, stops) | `detail::RouteWalksConstraint` and a static `of(vehicle, totals)` | one shared walk from the first changed stop | [`latency_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/latency_cost.hpp), [`vehicle_capacity_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/vehicle_capacity_cost.hpp) |
| another sum along the walk | the same, and a field of `RouteWalks::State` and `Totals` that `step()` adds to | the same walk | `latency` in [`route_walks.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/route_walks.hpp) |
| any other function of one route | `detail::PerVehicleConstraint` with `cost()` over `members` | each changed route written out, and one walk of it | step 2 |
| a term per request over both stops | `RequestCouplingConstraint`: `requestCost()` | one call per request the move touches, before and after | [`paired_request_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/paired_request_cost.hpp) |
| anything else across routes | `PdpGlobalConstraint` with `supports_preview()` and `preview_cost()` | what your preview costs | [`request_group_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/request_group_cost.hpp) (on `optimaru::GroupPlacement`) |

`requestCost()` is asked for places a request does not have yet, so read its arguments and not the
plan's routes.

**Say where the constraint costs nothing.** When a vehicle field switches the constraint on,
override `costsNothingOn(vehicle)`; the scope then leaves the other vehicles out, as in
[`max_route_radius_cost.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/score/constraint/max_route_radius_cost.hpp).
Ride time has no such field: every vehicle can cost something.

**Answer the preview in a global.** The engine prices a move before it is made only when every global
constraint in the assembly says what its total would be: `supports_preview()` and `preview_cost()`,
or, without writing the candidate routes out, `supports_piecewise_preview()` and
`piecewise_preview_cost()`. One global that does not answer sends the whole assembly back to
applying every move, scoring it and undoing the rejected ones. The scores stay right; the speed does
not. `full_assert` (step 3) checks every preview against the applied score.

**Compute what you can once per rebuild.** `on_reset()` runs when the score is rebuilt: 3 times
in 300,000 steps here, and 2,986 times in 30,000 with `strategies.route_elimination_weight = 0.1`,
since a rejected route elimination puts the routes back from a snapshot. So a table built in
`on_reset()` is cheap with the defaults; keep it to a pass over the requests.

**The example.** Step 2 keeps the requests on board in a `std::vector` it allocates
in each call, and looks each dropoff's pickup up in it. One slot per request, sized
in `on_reset()` and left cleared after each call, takes both away (`mutable`, as
`cost()` is `const`; the scratch vectors of `TrolleyCapacityCost` in order picking
work the same way):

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

The slots have to be clear again after every call, because the next call can be a preview of
another route. `cost()` returns what it returned before, and the solves end on the same scores.
In thousand steps per second:

| | At weight 0.1 |
| --- | --- |
| step 2 | 81.0 |
| with the slots | 85.8 |
| the twenty-four constraints without it, for reference | 92.6 |

A solve with another constraint visits other plans, so the last row is a reference, not a
baseline. What the constraint still costs is its walk: ride time looks from every dropoff back to
its pickup, which is not a sum the shared walk could carry.

**Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count: seconds,
minutes and demand units keep sums exact.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search follows
the weight by itself, since it scores on the assembly. The full recompute must follow too when the
constraint costs something on a plan that sets nothing, as this one does: `pdp_plugin_test`
compares the two on random route layouts (`verifyAssemblyParity()`) and over random list moves
(`verifyIncremental()`), and `verifyMediumLevel()` compares the two folds of one plan ("default:
the fold equals the three-level Score adapter"); all three fail from the moment the weight is not
0 until both sides agree. `pdp_test` compares them too.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1.0;`.
It must be a whole number, because the full recompute adds in `int64`.

**2. The full recompute**, `cpp/pdp/score/calculation/score_calculator.cpp`. Include the header, read
the weight off the component into a `kRideWeight` next to `kTravelWeight`, add
weight and level to the two `static_assert`s, and add the term to
`ScoreCalculator::score()`, which has the node derived fields and each node's
position at hand:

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

The default solve ran at 80.6 thousand steps per second with the constraint in it at weight 1,
against 91.7 without: it visits other plans, so the two speeds are not the cost of the term.

**3. What else moves.** A constraint that is on by default changes every default score.
With the example at weight 1 these failed, and are expected to:

- the catalog checks of step 3 again: the row's weight and `default_enabled` in
  `verifyCatalog()`, and `EXPECTED_INFO` (`test_constraint_info_reports_the_cpp_defaults`,
  `test_weight_none_means_the_component_default`);
- checks that state a default soft score as driving alone: in `pdp_test.cpp` "an open
  route charges no leg back home" and "an end depot adds exactly the last-stop ->
  depot leg"; in `pdp_plugin_test.cpp` "travelTimeCost alone reproduces the soft
  level" and eight checks of `verifyMediumLevel()`, whose hand plan carries r1 for
  100 s (soft -300 where they expect -200); in
  `tests/pickup_delivery/test_pdp.py`,
  `test_routes_are_open_unless_the_vehicle_has_an_end_depot` (`-50soft` where it
  expects `-30soft`) and `test_travel_distance_cost_reads_the_distance_matrix`;
- `pdp_request_moves_test`, "the request moves reach better plans in the same number
  of steps": on five seeds of a default solve it asks the solve with the request moves
  to win more often than the one without (`ruin_recreate.request_ruin` and `custom_moves.bundle`
  off). With ride time priced it does not;
- the usage examples, the constraint tables, the score text and the list of what the
  full recompute scores in [README.md](README.md), [python.md](python.md), `constraints.py`,
  `__init__.py`, `_core.pyi`, `bindings.cpp`, `solver.hpp`, `score_calculator.hpp`,
  `common.hpp`, `constraints.hpp`, and `CHANGELOG.md`;
- the CP-SAT model, kept in the benchmark
  ([`cpsat/pickup_delivery_cpsat/model/constraints.py`](../../../benchmarks/pickup-delivery/cpsat/pickup_delivery_cpsat/model/constraints.py)):
  a plugin subclassing the spec, with its defaults from `constraint_info()`, added to `REGISTRY`;
  an engine-only constraint goes into `ENGINE_ONLY` of `cpsat/tests/test_solve.py` and `test_model.py` instead. The benchmark
  ([`benchmarks/pickup-delivery`](../../../benchmarks/pickup-delivery)) is not moved
  by a new default: it passes its own lists (`ENGINE_CONSTRAINTS`,
  `CPSAT_CONSTRAINTS` in `cpsat/pickup_delivery_cpsat/public_benchmark.py`), so a
  constraint enters it only when it is added to both lists and to the CP-SAT model.

## 6. Measure

**Steps per second.** The same number of steps with one seed, on the generated instance of
step 1:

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

Both lines end on the same score, `0hard/0medium/-15926soft`: same seed, same steps, same scoring.

| Measured, median of seven runs, by CPU time (thousand steps per second) | Generated instance |
| --- | --- |
| default solve, twenty-four constraints | 91.7 |
| picks, twenty-four constraints | 92.6 |
| picks, twenty-four + the constraint of step 2 at weight 0 (`get_constraints()`) | 93.9 |
| picks, twenty-four + the constraint of step 2 at weight 0.1 | 81.0 |
| picks, twenty-four + the constraint with the slots of step 4 at weight 0.1 | 85.8 |
| default solve, twenty-five constraints (step 5) | 80.6 |

All rows were taken in one session on a machine that was not idle, which is why they count CPU time
and not the wall time the script prints; read a difference of a few percent as noise. Compare two
rates only when the two solves end on the same score: then they made the same moves, and the
difference is the scoring.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
plans at the same budget over several seeds, before and after: the score, and the
raw totals the constraint trades against each other.

```python
for seed in range(1, 6):
    plan = pdp.build_random_instance(request_count=100, vehicle_count=10, seed=7)
    pdp.solve(plan, time_limit_seconds=10, random_seed=seed, constraints=picks)
    raw = pdp.constraint_costs(plan, picks)
    print(seed, plan.score, sum(raw["ride_time_cost"]["costs"]), sum(raw["travel_time_cost"]["costs"]))
```

For a constraint that is on by default (step 5), `./build/pickup_delivery/pdp_demo 60 6 10`
(requests, vehicles, seconds) solves a generated instance and prints
every new best: build the tree before and after the change into two build
directories and run the two binaries in turn. The comments on `Solver::Config` in
[`solver.hpp`](../../../optimaru/pickup_delivery/cpp/pdp/solver.hpp) show
what such comparisons report. Against CP-SAT and on the Li & Lim instances, the
commands are in the [README](../../../benchmarks/pickup-delivery/README.md) of
`benchmarks/pickup-delivery`; they score the lists named in step 5, not the
defaults.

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
| `benchmarks/pickup-delivery/cpsat` (the model, its parity tests in `tests/`, the lists) | | | | the same constraint, the lists |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
