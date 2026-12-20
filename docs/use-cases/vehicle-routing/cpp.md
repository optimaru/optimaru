# Vehicle Routing — C++

The C++ lives in [`optimaru/vehicle_routing/cpp/`](../../../optimaru/vehicle_routing/cpp); the paths below are relative to it,
and its C++ tests are in [`tests/vehicle_routing/cpp/`](../../../tests/vehicle_routing/cpp).

The C++ optimization **core** of the vehicle-routing use case, derived from the
Timefold Quickstarts `vehicle-routing` example (Apache-2.0; see the repository NOTICE): the
domain model, the scoring (hard / medium / soft levels) and the
solve, running on the generic engine in [`core/optimaru/`](../../../core/optimaru).

Scope: optimization core only — no REST layer, no web UI.

## Build & run

```sh
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
./build/vehicle_routing/vrp_demo                 # default: 25 visits, 6 vehicles, 3s
./build/vehicle_routing/vrp_demo 77 6 5          # 77 visits, 6 vehicles, 5s
./build/vehicle_routing/vrp_demo 77 6 5 --no-alns # ruin & recreate off, as a control
./build/vehicle_routing/vrp_test                 # hand-computed fixtures + engine integration
```

## The C++ types

| Type                                             | What it holds / does                             |
| ------------------------------------------------ | ------------------------------------------------ |
| `struct VehicleRoutePlan` (`domain.hpp`)         | the whole problem and its solution: `locations`, `vehicles`, `visits`, the unassigned pool `unassignedVisitIndices`, one `durationMatrices` and one `distanceMatrices` entry per travel profile, and the `score` |
| `struct Vehicle`                                 | capacity, start location, end location (`-1` = open route), travel profile, departure time, the optional route policies, extra `capacities`, the driver's `breaks`, and the decision: `std::vector<int> visitIndices`, the ordered visits it serves (+ derived `breakStartTimes`, `breakPositions`) |
| `struct Visit`                                   | location, demand, time window (or several, `timeWindows`), service duration, unassigned penalty, group and the visits it comes after, extra `demands`, the visit its load is picked up at (`pickupVisitIndex`) (+ derived `vehicleIndex`, `arrivalTime`) |
| `walkSchedule` (`model/schedule.hpp`)            | times one route: arrivals, the next open window (`Visit::serviceStart`) and where each break goes; every path that times a route calls it |
| `ScoreCalculator::updateShadowVariables`         | recomputes every visit's derived `vehicleIndex` / `arrivalTime` and every vehicle's break starts from the routes |
| `Score`                                          | the hard / medium / soft levels (lexicographic compare): the engine's `optimaru::HardMediumSoftScore` |
| `HaversineDrivingTimeCalculator` (`haversine.{hpp,cpp}`) | the straight-line fallback: haversine meters, and those meters at 50 km/h for the seconds; `fillMissingMatrices` fills every profile matrix left empty |
| `ScoreCalculator` (test reference) + `fuse()` (`score/fused_calculator.hpp`) | a full recompute of the core five; and the fused terms the search runs on, in the engine's `SummedSequenceObjective` (see Scoring below) |
| `Solver` (`solver.hpp`)                          | wraps `core/optimaru/`'s `optimaru::Solver`: construction heuristic + local search |
| `Solver::Config::time_limit`                     | wall-clock budget (default 30 s)                 |
| `Solver::Config::target_score`                   | stop early once the best score reaches it; `{0, kNoLevelFloor, kNoLevelFloor}` stops at the first feasible solution, which may still leave visits unassigned |

### The four constraints

The four default constraints, under their
component names (`vrp/constraints/<subject>_cost.hpp`; the
registry name is the struct name with a lower-case first letter):

- **Hard** `VehicleCapacityCost` (`vehicleCapacityCost`) — penalize
  `totalDemand - capacity` when overloaded.
- **Hard** `MaxEndTimeCost` (`maxEndTimeCost`) — penalize lateness
  (`arrivalTime + serviceDuration` past `maxEndTime`), rounded up to whole
  minutes.
- **Medium** `UnassignedVisitsCost` (`unassignedVisitsCost`) — penalize each
  unassigned visit by `Visit::unassignedPenalty()`, which defaults to its
  service duration in minutes but can be set per visit — see
  below. Weight 1 in medium units; the domain folds medium into the engine's
  soft level as `medium * 10^9` (`kMediumFold` in `domain.hpp`).
- **Soft** `TravelTimeCost` (`travelTimeCost`) — penalize each vehicle's total
  driving seconds (start depot → visits, plus the leg to
  `Vehicle::endLocationIndex` when it is set; routes are open by default and end
  at their last visit), on the matrix of the vehicle's profile.

`Solver::solve(plan)` also scores the vehicle's own deadline there,
`VehicleMaxEndTimeCost` (`vehicleMaxEndTimeCost`, hard, weight 1: the seconds a
route ends after `Vehicle::maxEndTime`, 0 while it is 0), as the assembly does.

The plugin path adds the other optional route policies (`MaxTravelTimeCost`,
`MaxRouteDurationCost`, `MaxStopsCost`,
`MaxRouteRadiusCost`, `MinCapacityUtilizationCost`, `VehicleFixedCost`) and
the opt-in weight-0 objectives (`EnclosingCircleRadiusCost`,
`RouteDurationCost`, `LatencyCost`), and the two constraints of visit groups
(`VisitGroupCost`, `VisitOrderCost`: `Visit::groupIndex` and
`Visit::afterVisitIndices`), and the two constraints of profile visits
(`ProfileForbiddenVisitCost`, always on, and `ProfilePreferredVisitCost`:
`VehicleRoutePlan::profileVisits` and `Vehicle::profileVisitsIndex`), and `VehicleCapacitiesCost` (`Vehicle::capacities`
against `Visit::demands`), `VehicleBreakCost` (`Vehicle::breaks`) and
`BackhaulOrderCost` (`Vehicle::backhaulsLast` against `Visit::backhaul`); see the
package README for the table and for how groups are placed and moved
(`visit_insertion.hpp`, `group_moves.hpp`). A C++ caller that assembles its own
constraints for `Solver::solve(plan, calculator)` passes the assembly through
`withAlwaysOnConstraints(assembly, plan)` (`vrp/constraints.hpp`) first, as the
Python bindings do: it adds `ProfileForbiddenVisitCost` when the plan forbids
visits and refuses a plan with preferred visits whose assembly lacks
`ProfilePreferredVisitCost`; the solve itself scores exactly what it is given.

## How it runs on the generic engine

The moves, the descents and the ruins draw their partners from each visit's
nearby list: the `driving_time_nearby_size` nearest visits by driving time.
With `driving_time_nearby_wait_weight` or `driving_time_nearby_late_weight`
above 0 a visit's neighbours are ranked by `timeWindowProximity`
(`model/nearby.hpp`; Vidal et al. 2013) instead: the driving time plus the
weighted least wait and least lateness between the two visits, the nearer of
both directions; a negative weight counts as 0. On wide time windows this
keeps visits of the same part of the day together and ends with fewer
vehicles: paired 30-second solves on the 60 Gehring & Homberger instances, two
seeds, with 0.02 and 1, mean gap to the best known 1.25% against 1.41%; the
Solomon set unchanged. On the default configuration the gain holds from 600
visits up (-0.36 points on held-out Gehring & Homberger instances) and Solomon
comes out 0.09 points worse, so both are 0 by default.

`Solver` (`solver.hpp`) is a thin wrapper that translates its
`Solver::Config` into an `optimaru::Settings`. The engine then does:

1. **Construction heuristic** — cheapest insertion, in First-Fit-Decreasing
   order (tightest time window and largest demand first).
2. **Local search** — the sampled move mix (relocate / swap / 2-opt / or-opt /
   2-opt\* tail swap / CROSS-exchange), plus a granular
   best-improvement descent (Toth & Vigo 2003) on nearby route pairs. The descent enumerates
   relocate, swap, 2-opt, 2-opt\* and bounded ExchangeNM moves, then applies
   the best candidate through the same acceptor (late acceptance by default).
   It is enabled by `granular_descent` and controlled by
   `granular_descent_max_segment`, `granular_descent_candidate_routes`, and
   `descent_weight`.
   An ejection chain (`ejection_chain_weight`) covers what single moves
   cannot reach on a tightly loaded fleet: it inserts an unassigned visit (or
   takes the best-soft relocation that breaks capacity), repairs the breach
   with strictly hard-improving relocations and swaps, and lets the acceptor
   judge the whole chain as one move.
   An iterated local search (`iterated_local_search_weight`) is the main engine
   on large instances: ruin a few visits (`iterated_local_search_min_ruin` ..
   `iterated_local_search_max_ruin`), repair them, then descend with relocate /
   swap / 2-opt / 2-opt\* / CROSS (and Or-opt up to
   `iterated_local_search_max_segment`) around every touched visit's nearby
   neighbours until the routes are locally
   optimal, and let the acceptor judge the local optimum. With
   `iterated_local_search_near` the descent re-examines only the visits a
   change gave a new predecessor, successor or route (a ruin and repair, an
   applied move, another strategy's change, an undone iteration) instead of
   every visit of a changed route:
   far fewer previews per iteration on long routes, so more iterations in the
   same time (on by default; `false` examines every visit of a changed route
   again). The descent then no longer ends in a local
   optimum over every changed route: a visit whose neighbour moved elsewhere is
   not looked at again. All of these
   strategies score candidates through the calculator's move previews. On the
   fused terms (`score/fused_calculator.hpp`): O(1) per piece of the candidate
   route from per-route prefix sums, with the lateness, the deadlines and the
   route's duration taken from the time-window segments of the pieces
   (`model/time_segments.hpp`; a late piece is walked until its times rejoin
   its own route's). On a plan where no deadline can bind (the capacitated
   benchmarks) the segments are skipped. When the search runs on the assembly
   itself, the engine's decomposed calculator previews a move per component: the four default
   components and `vehicleMaxEndTimeCost` answer in O(pieces) from shared
   per-route prefix sums and the same segments (`constraints/route_sums.hpp`),
   the other optional policies by re-costing the written-out candidate route
   when their limit is set, so the same strategies run on any constraint
   assembly.
3. **Adaptive ruin & recreate (ALNS)** — destroy-and-repair runs as an
   acceptor-judged move (`ruin_recreate_as_move_weight`). The unconditional
   stagnation kick is available (`ruin_recreate = true`) but off by default:
   on a tightly loaded fleet the kicked solution is one the search never
   recovers from, and the best stops moving (see `Solver::Config`).

The solver uses adaptive large-neighborhood search with
four operator-selection schemes (roulette wheel, segmented roulette wheel,
α-UCB, random), configurable acceptance criteria, and the ruin operators that
matter on routing problems — SISR substring removal and whole-route removal
alongside random / related / worst. Everything is on `Solver::Config`;
`ruin_recreate = true` turns the stagnation kick on (off by default, see above).

### Two design points worth knowing

**The unassigned pool.** A visit may be left unassigned,
but the engine's sequence-shape requires every element to live in exactly one list.
So `VehicleRoutePlan` carries one extra virtual list at index
`vehicles.size()` holding the unassigned visits. That is what makes assigning
and unassigning ordinary relocate moves — with genuinely list-less elements the
solver could never drop an unprofitable visit nor recover a dropped one, and
the medium-level constraint would be unreachable.

**`Visit::unassignedPenaltyMinutes`.** The default rule — penalize an unassigned
visit by its service duration — is degenerate when service durations are 0 or a
few seconds: the penalty rounds to zero and "route nothing" becomes the
optimum. This field states what dropping a visit actually costs, defaulting to
`kUnassignedPenaltyAuto`, which applies the default rule. Real
instances (see the benchmark) set it explicitly.

## Scoring: one assembly, searched on fused terms

- The constraint assembly (`DecomposedCalculator`, `vrp/constraints.hpp`) —
  what every solve scores on: `addDefaultConstraints` for `Solver::solve(plan)`
  and `calculateScore(plan)`, the caller's for `Solver::solve(plan, calculator)`.
  Authoritative: every solve finishes with it.
- `fuse()` (`score/fused_calculator.hpp`) — what the search runs on when every
  constraint of the assembly that can cost anything on the plan is a term of
  the engine's `SummedSequenceObjective`
  (`core/optimaru/score/summed_sequence_objective.hpp`), which keeps each
  term's prefix sums or time-window segments per route, so a move costs a few
  operations per piece of a candidate route instead of a walk of it. It picks
  the smallest of three term lists that holds them:
  - `CoreCalculator` (`score/core_calculator.hpp`): the core five at their
    defaults (`CapacityTerm`, `TravelTimeTerm`, `UnassignedTerm`,
    `ScheduleTerm`);
  - `LeanCalculator`: those and the route's duration, with any knobs;
  - `FusedCalculator`: every term, with the knobs of each instance.
  On a plan with breaks, several windows on a visit, loads picked up on the
  route or a constraint no term computes, the search runs on the assembly.
- `ScoreCalculator::score` — a full recompute of the core five, kept as the
  tests' independent reference.

They must agree. `vrp_test` and `vrp_plugin_test` check the fused terms against the
assembly and `ScoreCalculator::score` on random layouts and knobs, and every preview
against the applied score; `ScoreChecks::Full` re-verifies the search's score against
a full recompute after *every* move (including the ruin & recreate path).
