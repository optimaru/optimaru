# Vehicle routing (C++)

The C++ core of the [vehicle-routing](README.md) use case: the domain model, the scoring and the solve, on the generic engine in [`core/optimaru/`](../../../core/optimaru). It has no REST layer and no user interface.

It lives in [`optimaru/vehicle_routing/cpp/`](../../../optimaru/vehicle_routing/cpp); the paths below are relative to `vrp/` in it. The tests are in [`tests/vehicle_routing/cpp/`](../../../tests/vehicle_routing/cpp). Derived from the Timefold Quickstarts `vehicle-routing` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)).

## Build and run

```sh
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
./build/vehicle_routing/vrp_demo                  # default: 25 visits, 6 vehicles, 3s
./build/vehicle_routing/vrp_demo 77 6 5           # 77 visits, 6 vehicles, 5s
./build/vehicle_routing/vrp_demo 77 6 5 --no-alns # without the kick of a stalled search
./build/vehicle_routing/vrp_test                  # hand-computed fixtures + engine integration
```

The demo turns the kick of a stalled search on. `Solver::Config` has it off by default (`ruin_recreate = false`), so `--no-alns` is the default configuration.

## The C++ types

| Type | What it holds / does |
| --- | --- |
| `VehicleRoutePlan` (`model/domain.hpp`) | the problem and its solution: `locations`, `vehicles`, `visits`, the pool `unassignedVisitIndices`, one duration and one distance matrix per travel profile, and the `score` |
| `Vehicle` | its limits, capacities and breaks, and the decision: `visitIndices`, its visits in order. Derived: `breakStartTimes`, `breakPositions` |
| `Visit` | location, demand, windows, service time, penalty, group. Derived: `vehicleIndex`, `arrivalTime` |
| `walkSchedule` (`model/schedule.hpp`) | times one route: arrivals, windows, breaks. Everything that times a route by walking it calls this |
| `HaversineDrivingTimeCalculator` (`model/haversine.hpp`) | the straight lines at 50 km/h that fill every matrix left empty |
| `defaultConstraints()`, `addDefaultConstraints` (`constraints.hpp`) | the default assembly, one component per constraint in `score/constraint/` |
| `ScoreCalculator` (`score/calculation/score_calculator.hpp`) | the reference full recompute, for the tests and the demo. `updateShadowVariables` refreshes the derived fields |
| `Solver`, `calculateScore` (`solver.hpp`) | the solve, and the score of the routes as they are |
| `Solver::Config::time_limit` | wall-clock budget (default 30 s) |
| `Solver::Config::target_score` | stops once the best score reaches it. `{0, kNoLevelFloor, kNoLevelFloor}` stops at the first feasible solution, which may leave visits unassigned |

## Scoring

- `Solver::solve(plan)`, every parallel start and `calculateScore(plan)` score on the default assembly. The [guide](README.md#constraints) has the table. A component's registry name is its struct name with a lower-case first letter.
- `Solver::solve(plan, calculator)` scores exactly what it is given, and runs one start. Pass your assembly through `withAlwaysOnConstraints(assembly, plan)` (`constraints.hpp`) first, as the Python bindings do. It adds `ProfileForbiddenVisitCost` when the plan forbids visits, and refuses a plan with preferred visits whose assembly lacks `ProfilePreferredVisitCost`.
- `ScoreCalculator::score` recomputes five constraints: `VehicleCapacityCost`, `MaxEndTimeCost`, `UnassignedVisitsCost`, `TravelTimeCost` and `VehicleMaxEndTimeCost`. The search never calls it. `vrp_test` and `vrp_plugin_test` hold the assembly to it on plans that set no other limit.
- `ScoreChecks::Full` checks the score against a full recompute of the assembly after every move.

**The unassigned pool.** Every visit sits in exactly one list. The plan has one extra list, at index `vehicles.size()`, for the unassigned visits. So leaving a visit out and taking it back are ordinary relocate moves.

**`Visit::unassignedPenaltyMinutes`** defaults to `kUnassignedPenaltyAuto`, the service time in whole minutes. With service times under a minute that is 0, and routing nothing is the best plan: set it.

## How it runs on the generic engine

`Solver` translates its `Solver::Config` into an `optimaru::Settings`. Then the engine runs:

1. **Construction**: cheapest insertion, the tightest time window first, then the larger demand. `constructGroups` has placed the visit groups before that.
2. **Local search**, with late acceptance by default. Each step makes one move:

| Move | What it does | Setting |
| --- | --- | --- |
| relocate, swap, 2-opt, Or-opt, 2-opt\* tail swap | one sampled small move | `relocate_weight`, `list_swap_weight`, `two_opt_weight`, `or_opt_weight`, `tail_swap_weight` |
| CROSS-exchange | swaps two runs of visits between routes. Off by default | `cross_exchange_weight` |
| iterated local search | ruins `iterated_local_search_min_ruin` to `iterated_local_search_max_ruin` visits, repairs, then descends around every visit that got new neighbours | `iterated_local_search_weight` |
| ruin and recreate (ALNS) | takes visits out and puts them back; the ruins are chosen by how well they did | `ruin_recreate_as_move_weight` |
| granular descent | the best relocate, swap, 2-opt, 2-opt\* or bounded CROSS move on nearby route pairs (Toth & Vigo 2003) | `descent_weight`, `granular_descent` |
| ejection chain | puts an unassigned visit in, or makes a relocation that breaks capacity, then repairs the breach; accepted or refused as a whole | `ejection_chain_weight` |
| route elimination | empties a short route into the others | `route_elimination_weight` |
| `groupRuinRecreate` | takes a [visit group](README.md#visit-groups) out, with visits near it, and puts each group back whole | `group_ruin_recreate` |

- The ruins are random, related, worst, whole-route and SISR substring removal. They are selected by roulette wheel, segmented roulette wheel, α-UCB or at random (`ruin_recreate_selection_type`).
- **Nearby lists**: moves and ruins take partners from the `driving_time_nearby_size` nearest visits by driving time. With `driving_time_nearby_wait_weight` or `driving_time_nearby_late_weight` above 0, the least wait and lateness between the two visits count too (`timeWindowProximity` in `model/nearby.hpp`; Vidal et al. 2013). A visit with several windows counts as open from the first start to the last end.
- **Adaptive penalty** (`adaptive_penalty`, off by default): the acceptance rule, the greedy repair (also in route elimination and the kick) and the iterated local search compare hard points at a price (`core/optimaru/accept/hard_price.hpp`) that keeps about half of the candidates feasible. [Measured with the settings it is for](python.md#longer-iterated-local-search).
- **Previews**: a candidate route is priced from sums kept per route (`score/constraint/route_sums.hpp`) and from time-window segments (`model/time_segments.hpp`), without walking it. Constraints that cannot answer that way get the candidate route written out. [Make it cheaper per move](extending.md#4-make-it-cheaper-per-move) has the choices.
- **The kick**: `ruin_recreate = true` (`perturbation.enabled` in Python) ruins and repairs a stalled solution whatever the result scores. It is off by default because it did harm on tightly loaded fleets.

The names above are `Solver::Config` fields. In Python they are grouped, such as `config.strategies.route_elimination_weight`.
