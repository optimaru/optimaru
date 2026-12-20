# Vehicle routing

Derived from the Timefold Quickstarts `vehicle-routing` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

Domain model, constraints and API details: [`python.md`](python.md) and [`optimaru/vehicle_routing/cpp/`](cpp.md).

## Usage

```sh
OPTIMARU_USE_CASES=vehicle_routing uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/vehicle_routing
```

```python
from optimaru import vehicle_routing as vrp

locations = [vrp.Location(37.5665, 126.9780),   # index 0: the depot
             vrp.Location(37.5700, 126.9820)]   # index 1: a customer
vehicles = [vrp.Vehicle("V1", capacity=10, start_location_index=0, departure_time=7 * 3600)]
visits = [vrp.Visit("C1", "Customer 1", location_index=1, demand=3,
                    min_start_time=8 * 3600, max_end_time=18 * 3600, service_duration=600)]
plan = vrp.VehicleRoutePlan("demo", locations, vehicles, visits)

solved = vrp.solve(plan, time_limit_seconds=5.0, random_seed=42)   # solves in place and returns the plan
print(solved.score, solved.routes())            # 0hard/0medium/-38soft {'V1': ['C1']}
```

`solve` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`vrp.SolverConfig`, whose fields include `stop.time_limit_seconds`, `run.random_seed`, `run.parallel_solver_count` and `run.full_assert`; the keywords override a copy of it) and `constraints` (see below). `Solver(config).solve(plan)` and `Solver(config).solve_with_constraints(plan, picks)` run locally on the compiled plan. Set options on `config` before constructing the solver. To work with JSON, use `optimaru.vehicle_routing.models.solve_request(...)`, which also takes `constraints=`. To build and test the C++ code, run:

```sh
cmake -B build -DOPTIMARU_USE_CASES=vehicle_routing && cmake --build build -j
ctest --test-dir build   # vrp_test, vrp_plugin_test (assembly == monolith,
                                         # raw costs by hand, catalog, medium level),
                                         # vrp_group_moves_test (visit groups)
```

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
| --- | --- | --- | --- | --- |
| `vehicle_capacity_cost` | `VehicleCapacityCost` | hard | 1 | per vehicle: summed visit demand above the capacity (the peak load when loads are [picked up on the route](#pickups-on-the-route) or [collected](#backhauls-collections-on-the-way-back), or with reload stops) |
| `vehicle_capacities_cost` | `VehicleCapacitiesCost` | hard | 1 | per vehicle: summed visit `demands` above its `capacities`, added over the extra dimensions (see [Capacity dimensions](#capacity-dimensions); the peak loads when loads are picked up on the route) |
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per vehicle: time-window lateness (arrival + service past the visit's `max_end_time`, or past the last of its `time_windows` when it meets none), in whole minutes rounded up |
| `vehicle_break_cost` | `VehicleBreakCost` | hard | 1 | per vehicle: minutes, rounded up, by which its breaks start after their `latest_start` (see [Driver breaks](#driver-breaks)) |
| `travel_time_cost` | `TravelTimeCost` | soft | 1 | per vehicle: driving seconds — start depot → visits, plus the leg to the end depot when the vehicle has one (`end_depot`) |
| `travel_distance_cost` | `TravelDistanceCost` | soft | 0 (opt-in) | per vehicle: driving meters over the same legs, from the distances of the vehicle's travel profile, times its `unit_distance_cost` (1 by default) |
| `max_travel_time_cost` | `MaxTravelTimeCost` | hard | 1 | per vehicle: driving seconds above `max_travel_time` (0 = no limit) |
| `max_route_duration_cost` | `MaxRouteDurationCost` | hard | 1 | per vehicle: route duration seconds above `max_route_duration` (0 = no limit) |
| `vehicle_max_end_time_cost` | `VehicleMaxEndTimeCost` | hard | 1 | per vehicle: seconds the route ends after the vehicle's `max_end_time` (0 = no limit) |
| `max_stops_cost` | `MaxStopsCost` | hard | 1 | per vehicle: visits above `max_stops` (0 = no cap), reload stops not counted |
| `max_route_radius_cost` | `MaxRouteRadiusCost` | hard | 1 | per vehicle: meters the farthest visit lies beyond `max_route_radius_meters` from the start depot (0 = no limit) |
| `enclosing_circle_radius_cost` | `EnclosingCircleRadiusCost` | soft | 0 (opt-in) | per vehicle: radius in meters of the smallest circle around its visits (0 with fewer than two) |
| `min_capacity_utilization_cost` | `MinCapacityUtilizationCost` | soft | 1 | per used vehicle: demand short of `capacity * min_load_ratio` (0 = no target) |
| `route_duration_cost` | `RouteDurationCost` | soft | 0 (opt-in) | per used vehicle: seconds from departure to the route end |
| `latency_cost` | `LatencyCost` | soft | 0 (opt-in) | per vehicle: seconds from departure to each visit's arrival, summed |
| `vehicle_fixed_cost` | `VehicleFixedCost` | soft | 1 | per used vehicle: its `fixed_cost` |
| `visit_order_cost` | `VisitOrderCost` | hard | 1000 | per vehicle: pairs of its visits served the wrong way round, a visit before one its `after` names (see [Visit groups](#visit-groups)) |
| `backhaul_order_cost` | `BackhaulOrderCost` | hard | 1000 | per vehicle with `backhauls_last`: pairs of a `backhaul` visit and a delivery of a depot load, in one trip, with the backhaul first (see [Backhauls](#backhauls-collections-on-the-way-back)) |
| `profile_forbidden_visit_cost` | `ProfileForbiddenVisitCost` | hard | 1000 | per vehicle: its visits that its travel profile lists in `forbidden_visits`; always scored (see [Profile visits](#profile-visits)) |
| `profile_preferred_visit_cost` | `ProfilePreferredVisitCost` | soft | 600 | per vehicle: its visits that some vehicle's profile lists in `preferred_visits` and its own does not |
| `visit_group_cost` | `VisitGroupCost` | hard | 1000 | grouped visits that are not where most of their `group` is: on another vehicle, or unassigned while the others ride |
| `unassigned_visits_cost` | `UnassignedVisitsCost` | medium | 1 | penalty minutes of the visits left unrouted (`unassigned_penalty_minutes`, by default the service time in whole minutes) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per vehicle: visits its reference route held that are on another vehicle or unassigned, plus `predecessor_weight` per visit whose predecessor changed (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

That is the `list_constraints()` order: the twenty per-vehicle unit constraints
(each vehicle; `constraint_costs()` lists the unassigned pool as one more cell, always
0, which no route constraint evaluates), then the two globals, `visit_group_cost` and
`unassigned_visits_cost`. `optimaru.vehicle_routing.constraint_info()` reports exactly this
table from the C++ components (`kDefaultLevel` / `kDefaultWeight`). Every
constraint is flippable onto any of the three levels (`level="hard"`, `"medium"` or
`"soft"`, or a `Level`), none is a reward, and every one at a weight above 0 is scored
by default (`default_enabled`); the four opt-in objectives (weight 0) are measured
but move no score until given a weight. The route-policy constraints cost 0 while their
vehicle field is 0, and `vehicle_capacities_cost` and `vehicle_break_cost` while no vehicle
lists `capacities` or `breaks`. Those two evaluate only the vehicles that list them (their
`"units"` in `constraint_costs()`), so a literal offset (`clip=False`) charges only those
vehicles, and on a plan without them the search never asks either.

**One scoring path.** Every solve scores on a constraint assembly: the default constraints
(`solve_request`, `vrp.solve(plan)` and `Solver(config).solve(plan)` without constraints) or the
ones you pick, and `calculate_score(plan)` on the defaults. The search itself runs on fused
terms of the same constraints when it can (`cpp/vrp/score/fused_calculator.hpp`): when every
constraint that can cost anything on the plan is one of them and the plan has no break, no
visit with several windows and no load picked up on the route. The fused terms cover
`vehicle_capacity_cost`, `travel_time_cost`, `unassigned_visits_cost`, `max_end_time_cost`,
`vehicle_max_end_time_cost`, `max_stops_cost`, `max_travel_time_cost`,
`min_capacity_utilization_cost`, `vehicle_fixed_cost`, `travel_distance_cost`,
`vehicle_capacities_cost`, `max_route_duration_cost`, `route_duration_cost`, `latency_cost` and
the two profile visit constraints, with any knobs; a constraint at weight 0, or one that
evaluates no vehicle on the plan (a limit no vehicle sets), does not count. The assembly scores
the result either way, so the score and `constraint_costs()` do not depend on it.

**The medium level.** `unassigned_visits_cost` is the domain's medium level. The
domain declares its fold once (`kMediumFold = intoSoft(10^9)` in `domain.hpp`):
the engine compares `Score`, so medium lands in soft as
`medium * 10^9 + soft`, which keeps the 3-level `Score` lexicographic. Its weight
is in medium units (default 1). `level="hard"` charges one hard unit per penalty
minute; `level="soft"` one soft unit per penalty minute; an explicit weight is in units
of the level in effect. Any other constraint may move onto medium the same way
(`TravelTimeCost(level="medium")` charges one medium unit per driving second), and a
repeated pick carries its own level. `constraint_costs()` carries
`"medium_fold": {"kind": "into_soft", "unit": 1e9}` on every entry, so
`optimaru.vehicle_routing.constraints.score()` folds exactly like the engine. A plugin-path
solve (`constraints=`) reports `plan.score` and every `on_new_best` score from
the calculator's three levels (`levelScores()`), not by decoding the folded soft,
so a soft total of 10^9 or more stays on soft in both.

**Exponent.** It shapes each unit's raw cost before the weight: per vehicle for
the unit constraints, on the single total for `unassigned_visits_cost`.

**Offset, clip and repeats.** Every constraint takes the knobs `weight`, `level`,
`exponent`, `offset` and `clip` (`offset` and `clip` keyword-only), and may be picked
several times. A raw cost `x` (per vehicle, or the unassigned total) is
shaped as `sign(x) * max(0, |x| - offset) ** exponent` (`clip=True`, the default) or
`(x - offset) ** exponent`, sign-preserving (`clip=False`, which lowers the penalty of
every vehicle below the offset, an idle one included; the unassigned pool is no vehicle
and is never charged); `offset=0` is the plain power. Both apply per vehicle, not to the
total. `clip=False` with an offset is refused on hard (by default, every constraint the
table lists as hard), because hard 0 must mean no violation; medium folds into soft here,
so it takes the literal formula. A negative offset with `clip=True`, such as
`TravelTimeCost(offset=-60)`, is a fixed charge of 60 per vehicle that drives; the engine
recomputes it for every route a move changes, so the solve takes about half as many steps
per second. Each pick is its own instance with its own knobs, and the instances add up:

```python
from optimaru.vehicle_routing.constraints import TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost

vrp.solve(plan, time_limit_seconds=5.0, random_seed=42, constraints=[
    VehicleCapacityCost(),
    UnassignedVisitsCost(),
    TravelTimeCost(),                                         # driving seconds
    TravelTimeCost(weight=1e-9, exponent=3, offset=7200),     # + 1e-9 x (seconds beyond 2 h)^3
])
```

`vrp.constraint_costs(plan, picks)` keys the second pick `travel_time_cost#2`; its
per-vehicle entries list the vehicles they evaluate as `"units"`.

**Where could a visit go?** `vrp.recommend_placements(plan, visit_id, top=5)` scores the
visit at every position of every route (the unassigned pool is never a candidate) and returns
the best, each with the constraints whose totals change; `vrp.explain_placements(plan)`
gives each routed visit the score with it unassigned and each unassigned one its best place
and the constraints in the way. A visit in a group of several is refused and skipped: its
group moves together. On a request, `models.recommend_request` and `models.explain_request`
answer the same in JSON values (see the use-case guide's "Recommend and explain
placements").

**Names.** Every constraint name ends in `_cost` (C++ struct, header file, registry
name, Python spec class, module-level default instance and catalog name); in
`vehicle_fixed_cost` that ending is the constraint's own subject (the vehicle's fixed cost),
not an added suffix. `max_end_time_cost` is the visit deadline and
`vehicle_max_end_time_cost` the vehicle's own end bound. The model FIELDS keep their plain
names (`max_travel_time`, `max_route_duration`, `max_end_time`, `max_stops`,
`max_route_radius_meters`, `min_load_ratio`, `fixed_cost`, `unit_distance_cost`,
`unassigned_penalty_minutes`, `capacities`, `demands`, `breaks`, `time_windows`, `picked_up_at`,
`reload`, `backhaul`, `backhauls_last`).
`unassigned_visits_cost` defaults to weight 1 in medium units: `level="soft"` demotes it to
soft and `level="hard"` charges 1 hard unit per penalty minute. `enclosing_circle_radius_cost`
defaults to weight 0 (opt-in).

## Visit groups

Orders the input has already merged into one job get the same `group`: a name on
`VisitModel` (`None` or an empty name is no group), `Visit.group_index` on a plan
(-1 for none). The visits of a group ride **one vehicle together, or all stay
unassigned**. A group holds any number of visits and a visit belongs to at most
one. Other visits may be served between them.

`after` puts a **partial order** on a group: it lists the visits of the same
group that are served before this one on the route (`Visit.after_visit_indices`
on a plan). Visits the order does not relate may be served either way round.

```python
VisitModel(id="load", group="job-4", location=...)
VisitModel(id="unload-a", group="job-4", after=["load"], location=...)
VisitModel(id="unload-b", group="job-4", after=["load"], location=...)   # a and b in either order
VisitModel(id="sign-off", group="job-4", after=["unload-a", "unload-b"], location=...)
```

A visit may only come after visits of its own group, the order must have no
cycle, and a visit is named once; anything else is refused (`ValueError`).

Two hard constraints score it, both at weight 1000, well above a typical lateness
or overload, so a broken group is mended before windows are polished:

- `visit_group_cost` counts the grouped visits that are not where most of their
  group is, on a vehicle or on none. A group of three with one visit on another
  vehicle costs 1, and so does one with a visit left unassigned while two ride;
  spread over three vehicles it costs 2. Every visit that joins the others takes
  1 off, which is the slope the engine's one-visit moves follow back to a whole
  group.
- `visit_order_cost` counts, per vehicle, the pairs of its visits that are served
  the wrong way round. A pair whose visits ride different vehicles is left to
  `visit_group_cost`.

The search moves a group as one unit. Before the engine's construction runs,
each group is placed whole on the vehicle that takes all of its visits for the
least added driving, every visit at its cheapest slot behind the ones it comes
after (`constructGroups`); a group no vehicle takes is parked unassigned, whole.
A group partly on a caller's `initial_route` is completed on that vehicle; when
the rest does not fit there, it waits and the group starts split, for the search
to mend.
A domain move operator, `groupRuinRecreate` (`vrp/search/moves/group_moves.hpp`), then takes a
group out of its route, alone or with up to `ruin_recreate.group_ruin_max_visits` more visits
(the groups and single visits of nearby stops, or other groups), and puts each
unit back on one vehicle, the larger units first. That is how a group changes
vehicle, how groups trade places, and how a waiting group gets routed; the
engine's own moves reorder a group inside its route and are priced by the two
constraints when they would split one. The operator is registered only for a
plan with groups, so a plan without them is solved exactly as before.

The slots it offers are the ones the plan allows: the vehicle's capacity, every
visit's window, and the vehicle limits that are set (`max_end_time`,
`max_route_duration`, `max_travel_time`, `max_stops`), whatever level those
constraints are scored on. The visits of a group go onto a vehicle in an order
that respects `after`, each at its cheapest slot once the earlier ones are in;
one such offer costs a walk of the route per visit, so groups are meant to be a
handful of visits, not dozens.

What the operator is worth, on generated instances of 90 visits around one depot
with morning or afternoon windows, visits in groups of three picked at random
(4 s, 5 seeds, mean driving seconds; every group whole and in order in all 60
results):

| Instances | with `groupRuinRecreate` (default) | the engine's moves alone | nothing grouped |
| --- | --- | --- | --- |
| half the visits grouped | 8,986 | 10,760 | 6,256 |
| half grouped, each group a chain | 9,769 | 11,182 | 6,256 |
| every visit grouped, each group a chain | 12,647 | 15,709 | 6,256 |
| half grouped in chains, a tighter fleet | 10,185 | 11,277 | 6,447 |

The operator drives 10% to 20% less and is better in 19 of the 20 pairs. The last
column is what such groups cost: three visits picked at random across town and
tied to one vehicle pull every route across town, so these plans drive 44% to
102% more than the same visits left free. Groups whose visits lie near each
other cost far less. A grouped plan also settles early: on two of these instances
a 60 s solve ends within 2% of a 4 s one, while nine seeds end 3% and 6% apart
(10 s), so another seed buys more than a longer run. `parallel_solver_count` runs such seeds side by side: with four starts the same
4 s end 0.8% to 2.4% shorter on the four classes above (5 seeds each: shorter in
17 of the 20 pairs and longer in none; under a step limit the first start is the
single-start solve, so more starts cannot do worse, while under a time limit the
starts share the machine's cores).

Every entry point scores a grouped plan with the default constraints, which hold these
two: `solve_request`, `vrp.solve(plan)`, `Solver(config).solve(plan)` and the C++
`Solver::solve(plan)`. On a plan where some group holds two visits or more (a visit alone
in its group changes nothing) the search runs on the constraint assembly itself, not on
fused terms. `parallel_solver_count` runs that many starts, each start on a set of its own.
`calculate_score(plan)` (C++ `calculateScore`) reads such a plan the same way,
so it returns the score the solve stored and prices a split or reversed group
on a plan built by hand. Both
constraints are engine-only: the CP-SAT reference has no plugin for them and
reads neither `group` nor `after`.

## Profile visits

A travel profile also says which visits its vehicles take. `forbidden_visits` lists
the visits a vehicle on the profile may not serve (a job that needs a skill the
technician lacks, a street the truck does not fit); `preferred_visits` lists the
visits that should go to a vehicle on the profile (the customer's usual technician,
a job the profile does best). A profile may consist of these lists alone and drive
on the travel of another profile (`same_travel_as`), so one profile per skill set
shares one set of travel dicts:

```python
from optimaru.vehicle_routing.models import TravelProfile

profiles = {
    "road": TravelProfile(durations=seconds),       # the shared travel
    "basic": TravelProfile(same_travel_as="road", forbidden_visits=["boiler-3", "gas-7"]),
    "gas": TravelProfile(same_travel_as="road", preferred_visits=["gas-7"]),
}
# VehicleModel(..., profile="basic"), VehicleModel(..., profile="gas")
```

- `profile_forbidden_visit_cost` (hard, weight 1000) counts, per vehicle, the visits
  it serves that its profile forbids. It is **always on**: on a plan with forbidden
  visits, a constraint list without a hard instance of it at a weight above 0 gets one
  at its defaults, so leaving it out, or picking it soft or at weight 0 (which then
  scores beside it as picked), never lifts the ban; `constraint_costs(plan, picks)`
  reports that instance. On a plan without forbidden visits nothing is added. A visit that no vehicle may serve stays unassigned, since that
  costs only medium.
- `profile_preferred_visit_cost` (soft, weight 600) counts, per vehicle, the visits
  that some vehicle's profile prefers and its own does not. A preference of a profile
  no vehicle drives on counts nowhere, and an unassigned visit is left to
  `unassigned_visits_cost`. Weight 600 against `travel_time_cost`'s 1 per driving
  second: a vehicle that does not prefer a visit takes it only when that saves more
  than ten minutes of driving. A request whose vehicles drive on a profile with
  preferred visits needs this constraint among its `constraints` (`ValueError`
  otherwise: the lists would be ignored); the default set has it. A profile no vehicle
  drives on prefers nothing, so its list asks for nothing either. A forbidden visit in a
  vehicle's `initial_route` is accepted: the route is only a start, and the search
  moves the visit off.
- A visit id must be one of the visits, at most once per list, and not in both lists
  of one profile (`ValueError`). `same_travel_as` names another profile that gives its
  own travel; the profile that names it gives no `durations`, `distances` or
  `missing_value`. Profiles that drive alike share one matrix in the engine, and so
  do all profiles that give no travel at all (straight lines).
- Every entry point scores a plan with such lists on the default constraints, which
  hold both profile visit constraints; the search runs on fused terms of them for up to
  four entries (`profile_visits` lists). The group
  operators never place a visit on a vehicle whose profile forbids it; the engine's
  own moves are judged by the hard cost. On a plan without lists both constraints
  cost 0 and the search is the one it was before.
- On a compiled plan the lists are `vrp.ProfileVisits(forbidden_visit_indices,
  preferred_visit_indices)` entries (visit indices, strictly increasing) in
  `VehicleRoutePlan(..., profile_visits=[...])`, which a vehicle names by
  `profile_visits_index` (-1 for none). Both constraints are engine-only: the CP-SAT
  reference has no plugin for them.

## Time windows

A visit is served in one window, `[min_start_time, max_end_time]` (the whole day by
default), or in one of several: `time_windows` on `VisitModel` (`Visit.time_windows` on a
plan), `[start, end]` pairs in seconds, in time order and not overlapping, given instead of
`min_start_time` / `max_end_time`.

```python
VisitModel(id="shop", location=..., service_duration=600,
           time_windows=[(9 * 3600, 12 * 3600), (14 * 3600, 18 * 3600)])   # closed over lunch
```

A vehicle that arrives is served in the first window whose end it can still meet (arrival
plus service duration at the end or before), waiting for that window to open; a window
it is already too late for is skipped. A visit that meets none is late against the last
window: `max_end_time_cost` charges arrival + service past the last end, as it charges
`max_end_time` for one window. A plan with such a visit has its `min_start_time` and
`max_end_time` set to the first window's start and the last one's end, which is what the
construction order and the group operators read; they treat the gap between the windows
as open, and the score corrects them. `vehicle_metrics` counts the wait for the window in
`waiting_seconds`.

## Driver breaks

A vehicle may list its driver's breaks: `breaks` on `VehicleModel`, each
`{"earliest_start", "latest_start", "duration"}` in seconds (`vrp.Break` on a plan),
in the order they are taken (`earliest_start` never decreases).

```python
VehicleModel(id="truck-1", capacity=40, start_depot="D", end_depot="D",
             breaks=[{"earliest_start": 11 * 3600, "latest_start": 13 * 3600, "duration": 1800}])
```

The route takes each break on one of its legs, the drive from the depot or a visit to the
next visit, or the closing leg, in this order of preference:

1. while waiting at the next visit for its window, when the break fits in the wait whole
   (it starts at the arrival, the end of a break taken there before it, or `earliest_start`,
   whichever is latest, and no later than `latest_start`): nothing moves;
2. after the next visit, when it can still start in its window there: the break waits
   for a later leg;
3. before driving the leg: it starts when the vehicle is ready to leave, or at
   `earliest_start` when that is later (the driver waits for it), and every arrival behind it
   moves back by the break and that wait.

A break whose `earliest_start` comes before the route would end is taken on the closing leg
when no earlier leg took it, and moves the route end; one whose `earliest_start` is at the
end or later is not taken, nor is a break of a vehicle without visits. The arrival times,
`max_end_time_cost`, the route end and every limit on it (`max_route_duration`,
`max_end_time`, `route_duration_cost`) include the breaks. A break that starts after its
`latest_start` (the vehicle leaves too late, or an earlier break pushed it out) costs
`vehicle_break_cost`: the minutes late, rounded up, hard at weight 1. After a break taken
while waiting at a visit, the breaks behind it wait for a later leg even when that makes
them late; give breaks windows that do not overlap to keep clear of that.

`RouteSolution.breaks` reports, per vehicle, the breaks its route takes: `break_index`
(its place in the vehicle's `breaks`), `start_time`, `duration` and `position` (how many
of the route's visits come before it). `VehicleMetrics.break_seconds` adds up their
durations; a break taken while waiting is break time, not `waiting_seconds`. On a solved plan, `Vehicle.break_start_times` and `Vehicle.break_positions`
hold the same per break (-1 when not taken).

## Capacity dimensions

`capacity` and `demand` are one dimension. A vehicle may hold more, such as weight and
volume: `capacities` on `VehicleModel` (`Vehicle.capacities`), one number per extra
dimension, and `demands` on `VisitModel` (`Visit.demands`), the visit's demand in each,
in the same order. Every vehicle lists the same number of capacities; a visit lists that
many demands or fewer (a dimension it leaves out is 0). `vehicle_capacities_cost` (hard,
weight 1) charges, per vehicle, the demand above each capacity, added over the dimensions,
so give the dimensions in units of comparable size or reweigh it. `capacity` stays in
force beside them: a vehicle that only has extra dimensions can take a large `capacity`
and visits `demand=0`. `min_load_ratio` reads `capacity` and `demand` only.

```python
VehicleModel(id="truck-1", capacity=40, capacities=[1200, 18], start_depot="D")   # pallets; kg, m3
VisitModel(id="shop", location=..., demand=2, demands=[350, 4])
```

Every entry point scores these on the default constraints, as it does every plan:
`solve_request`, `vrp.solve(plan)`, `Solver(config).solve(plan)` and `calculate_score(plan)`.
A plan where some visit has two windows or more, or some vehicle a break, is searched on the
constraint assembly itself, which takes fewer steps per second than fused terms; capacity
dimensions (up to four) stay on the fused terms. A plan without them is solved exactly as
before. The group operators' insertion scan reads
only the first window's start and the last one's end, and neither breaks nor dimensions;
the score judges what it proposes. `vehicle_capacities_cost` and `vehicle_break_cost` are
engine-only: the CP-SAT reference has no plugin for them and reads none of the three
inputs.

## Pickups on the route

A visit's load leaves the depot on the vehicle by default. `picked_up_at` on `VisitModel`
(`Visit.pickup_visit_index` on a plan, -1 for the depot) names another visit of its
[group](#visit-groups), one it lists in `after`, where its load is picked up instead: the
vehicle carries it from that visit to this one. A pickup-and-delivery order is two visits,
and depot deliveries ride on the same routes:

```python
VisitModel(id="o7-pickup", group="o7", location=..., demand=0)
VisitModel(id="o7-delivery", group="o7", after=["o7-pickup"], picked_up_at="o7-pickup",
           location=..., demand=3, demands=[120])
VisitModel(id="shop", location=..., demand=5)                     # from the depot
```

The group keeps the two on one vehicle (`visit_group_cost`) and `after` keeps the pickup
first (`visit_order_cost`); a `picked_up_at` not in `after` is refused. Each visit keeps its
own window, service duration and unassigned penalty, so the pickup may have a window of its
own.

When some visit sets it, the two capacity costs hold the **peak load** instead of the
summed demand: the vehicle leaves the depot with the loads of the visits not picked up on
the route, drops each visit's load there and takes on the loads picked up there, and the
most it carries at any one point, in each dimension, is held against `capacity` and
`capacities`. A delivery whose pickup is not earlier on the same route (a split or reversed
group) counts as loaded at the depot. Without pickups the peak is the summed demand (with
demands of 0 or more), so nothing else changes. `picked_up_at` acts through the two
capacity costs, so a request whose constraints leave out both is refused.

A plan with pickups has groups, so every entry point scores it on the constraint assembly
(the default constraints unless the request picks others). The capacity costs then preview
a move by walking the candidate route instead of from prefix sums. The group operators'
insertion scan holds the load on every leg against `capacity` the same way, so a pair goes
where it fits only because earlier stops emptied the vehicle; it still reads no extra
dimension. `min_capacity_utilization_cost` and the solution's `VehicleMetrics.load` stay the
summed demand of the route's visits, the load it delivers. The CP-SAT reference reads no `picked_up_at`; the [pickup-delivery](../pickup-delivery/README.md)
use case solves requests that are all pickup-and-delivery pairs.

## Several trips: reload stops

A vehicle that goes back to a depot to load again makes several trips in one route. A
visit with `reload=True` is such a stop: the vehicle unloads what it carries from the depot
and takes on the loads of the visits up to its next reload stop (or the end of the route).
It leaves its start depot with the loads of the visits before its first reload stop. Give the
reload stop the depot's location and the loading time as its `service_duration`; its time
windows work as any visit's.

```python
from optimaru.vehicle_routing.models import (
    DepotModel, RoutePlanRequest, RoutingInput, VehicleModel, VisitModel, solve_request,
)
from optimaru.vehicle_routing.constraints import (
    MaxStopsCost, TravelTimeCost, UnassignedVisitsCost, VehicleCapacitiesCost,
    VehicleCapacityCost, VehicleFixedCost, VisitGroupCost, VisitOrderCost,
)

depot = (37.50, 127.00)
visits = [VisitModel(id=f"c{i}", location=(37.50 + 0.01 * i, 127.01), demand=5, service_duration=300)
          for i in range(4)]
reloads = [VisitModel(id="reload-1", location=depot, demand=0, reload=True, service_duration=900)]
vehicles = [VehicleModel(id=f"V{k}", capacity=10, start_depot="D", end_depot="D", fixed_cost=100_000)
            for k in range(2)]
solution = solve_request(
    RoutePlanRequest(
        time_limit_seconds=1,
        model_input=RoutingInput(depots=[DepotModel(id="D", location=depot)], vehicles=vehicles,
                                 visits=visits + reloads),
    ),
    constraints=[VehicleCapacityCost(), VehicleCapacitiesCost(), MaxStopsCost(), UnassignedVisitsCost(),
                 VisitGroupCost(), VisitOrderCost(), TravelTimeCost(), VehicleFixedCost()],
)
# One vehicle, two trips: c0 c1 reload-1 c2 c3 (in some order), instead of two vehicles.
print({v: [s.visit_id for s in stops] for v, stops in solution.routes.items() if stops})
print({v: m.trips for v, m in solution.vehicle_metrics.items() if m.stops})
```

**Up to k trips per vehicle.** A reload stop is a visit, so it is served once: give k - 1
reload stops per vehicle that may make k trips. Several may share a location, and any
vehicle may use any of them; to keep one to a vehicle or to the vehicles of its depot, list
the others in that vehicle's travel profile's `forbidden_visits` ([profile
visits](#profile-visits)). Give about as many as the routes need: each one is one more
element for the search to place, and a large surplus slows it down.

**What changes.** With a reload stop in the plan the two capacity costs hold the most a
route carries at any one point, per trip, as with [pickups on the route](#pickups-on-the-route)
(a load picked up on the route rides on past a reload stop). A reload stop has no demand, no
`demands`, no group, no `after` and no `picked_up_at` (refused otherwise); it does not count
toward `max_stops`, and it is optional: left off every route it costs nothing, unless its
`unassigned_penalty_minutes` says otherwise. The driving to and from it, and its service
time, count as any visit's toward the route's time and distance, and so does its arrival
toward `latency_cost` and its location toward the two radius costs. `reload` acts through the
capacity costs, so a request whose constraints leave out both is refused. In the solution
the reload stops on a route stay in `routes` (one that costs nothing where it sits, such as
at the depot before the first visit, may stay there without starting a trip), unused ones are
not listed in `unassigned`; `VehicleMetrics.stops` leaves them out, and `VehicleMetrics.trips`
counts the trips that serve at least one visit (0 for an idle vehicle). The group operators' insertion scan holds the load per trip as the costs do. The
CP-SAT reference reads no `reload`.

## Backhauls: collections on the way back

A vehicle that delivers from the depot often comes back empty. A visit with `backhaul=True`
is a **collection** (a return, empty pallets, goods from a supplier): its load (`demand`,
`demands`) is picked up there and carried to the end of its trip, which is the end depot,
the next reload stop or, on an open route, the last stop. The two capacity costs then hold
the peak load, as with [pickups on the route](#pickups-on-the-route): the vehicle leaves with
the loads of the deliveries, drops each one, and takes each collection on; a reload stop
unloads what was collected before it loads the next trip.

A **rear-loaded** vehicle cannot reach a delivery behind what it has collected. Set
`backhauls_last=True` on it, and in each of its trips every backhaul comes after every
delivery of a depot load: `backhaul_order_cost` (hard, weight 1000) counts each (backhaul,
delivery) pair of a trip served backhaul first. A delivery here is a visit that is no
backhaul and no reload stop, has no `picked_up_at` and has some demand above 0; a
pickup-and-delivery order and a visit with nothing to unload may go anywhere. A vehicle
without the flag (a side-opening one) mixes them freely, and so does every vehicle of a plan
that has no backhaul.

```python
VisitModel(id="shop-12", location=..., demand=4)                         # delivery
VisitModel(id="return-7", location=..., demand=2, backhaul=True)         # collection
VehicleModel(id="rear-1", capacity=20, start_depot="D", end_depot="D", backhauls_last=True)
```

A backhaul visit is no reload stop and has no `picked_up_at`, and no visit names it as its
`picked_up_at` (refused otherwise); it may be in a group. `backhaul` acts through the
capacity costs and `backhauls_last` through `backhaul_order_cost`, so a request whose
constraints leave them out is refused. To let collections slip to another day before
deliveries do, give them a lower `unassigned_penalty_minutes`. A plan with backhauls is scored
on the constraint assembly; the group operators' insertion scan holds the collected load on
every leg up to the end of its trip and, on a rear-loaded vehicle, puts a backhaul only behind
the deliveries of its trip. `min_capacity_utilization_cost` and `VehicleMetrics.load` stay the
summed demand of the route's visits. The CP-SAT reference reads no `backhaul` or
`backhauls_last`.

## Enterprise constraints

These 31 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.vehicle_routing.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `workload_balance_cost` | soft | `measure`, `vehicles`, `used_only` | The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration or driving time (seconds), driving distance (meters), stops, or load. One unit of cost is one unit of that measure; 0 means every counted vehicle does the same amount of work. |
| `incompatible_visits_cost` | hard | `pairs` | Pairs of visits that must not be served by the same vehicle, such as food and chemicals, or two customers who must not share a truck. One unit of cost is one listed pair on one route; 0 means no route holds both visits of a pair. |
| `max_route_distance_cost` | hard | `max_meters`, `per_vehicle` | Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it. |
| `max_continuous_driving_cost` | hard | `max_driving_seconds`, `min_rest_seconds` | Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds (a break, or waiting at a stop). The defaults are four and a half hours and 45 minutes. One unit of cost is one second over; 0 means no driver drives longer than the limit without resting. |
| `territory_cost` | soft | `visit_zones`, `vehicle_zones` | Visits served by a vehicle whose territories do not include the visit's zone. A visit without a zone, or a vehicle without territories, is never counted. One unit of cost is one such visit; 0 means every vehicle stays in its own territories. |
| `driver_consistency_cost` | soft | `previous_vehicle` | Visits served by another vehicle than the one listed for them in previous_vehicle, so that customers keep the driver they know. One unit of cost is one such visit; 0 means every listed visit keeps its vehicle. |
| `soft_deadline_cost` | soft | `deadlines`, `priorities` | Seconds a visit starts after its soft deadline (seconds on the plan's clock, like the time windows), times the visit's priority in priorities (1 when not listed). Unlike a time window, being late is allowed but costs. One unit of cost is one weighted second late; 0 means every deadline is met. |
| `max_waiting_time_cost` | soft | `max_seconds` | Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. One unit of cost is one second over; 0 means no stop makes the driver wait longer than the limit. |
| `vehicle_overtime_cost` | soft | `regular_end_seconds`, `per_vehicle` | Seconds a route ends after the regular end of its driver's shift (regular_end_seconds for every vehicle, or per_vehicle), the overtime that is paid extra. One unit of cost is one second of overtime; 0 means every route ends within regular hours. |
| `emission_cost` | soft | `grams_per_meter`, `per_vehicle`, `load_factor` | Grams of CO2 the routes emit: meters driven times the vehicle's grams per meter (per_vehicle, or grams_per_meter), raised by load_factor at full load in proportion to the load on board. One unit of cost is one gram; 0 means nothing is driven. |
| `route_compactness_cost` | soft | none | Meters, in a straight line, between each visit and the centre of the visits on its route, so that routes cover tight areas that do not overlap. One unit of cost is one meter; 0 means every route serves a single place. |
| `last_in_first_out_cost` | hard | none | Visits whose load, picked up at an earlier visit of their group (picked_up_at), is not the last load still on board when it is delivered, so that a rear-loaded vehicle never has to move other loads to reach it. One unit of cost is one such delivery; 0 means every load comes off in reverse loading order. |
| `visit_time_gap_cost` | hard | `pairs`, `min_gap_seconds`, `max_gap_seconds`, `from_end` | For each listed pair (first, second), the seconds by which the second visit's service starts outside the allowed gap after the first: no sooner than min_gap_seconds and, when set, no later than max_gap_seconds, counted from the end of the first visit's service (from its start with from_end off). The two visits may be on different vehicles; a pair with an unassigned visit is not counted. One unit of cost is one second outside the gap; 0 means every pair keeps its gap. |
| `visit_position_cost` | hard | `first`, `last` | Visits listed in first that are not the first stop of their route, and visits listed in last that are not the last stop, such as a pickup that must come before everything else or a drop at the end of the day. Reload stops are not counted as stops. One unit of cost is one such visit; 0 means every listed visit that is served opens or closes its route as asked. |
| `visit_vehicle_cost` | soft | `costs` | The sum of the listed costs (visit, vehicle, cost) over the visits served by that vehicle: a fee per order, a technician's ranking for a customer, or any graded preference. A pair that is not listed costs nothing. One unit of cost is one unit of the listed cost; 0 means no visit is on a vehicle it has a cost with. |
| `direct_sequence_cost` | hard | `pairs`, `either_order` | Listed pairs (first, second) whose second visit is not the very next stop after the first on the same route; with either_order on, the two only have to be next to each other. A pair is counted when its first visit is served, wherever the second is; a reload stop between them breaks the sequence. One unit of cost is one broken pair; 0 means every served pair is driven back to back. |
| `synchronized_arrival_cost` | hard | `visit_groups`, `tolerance_seconds` | For each group of visits (visit_groups: visit, group label), such as a job that needs two crews at once, the seconds between the earliest and the latest service start of its served visits beyond tolerance_seconds. The visits may be on different vehicles. One unit of cost is one second apart; 0 means every group starts within the tolerance. |
| `min_stops_cost` | soft | `min_stops`, `per_vehicle` | Stops a used vehicle falls short of its minimum: min_stops for every vehicle, or a minimum of its own in per_vehicle. A vehicle with no visit is not counted, and reload stops are not stops. One unit of cost is one missing stop; 0 means every vehicle that goes out has enough stops to be worth sending. |
| `group_contiguity_cost` | soft | `visit_groups` | For each route and each group label (visit_groups: visit, group label), the number of separate runs of that group's visits beyond one: a building, a street or a customer whose stops should be served one after another. Visits without a label interrupt a run; reload stops do not. One unit of cost is one interruption; 0 means every route serves each group in one go. |
| `zone_switch_cost` | soft | `visit_zones` | Times a route moves from a stop in one zone to a stop in another (visit_zones: visit, zone label), so that a route finishes one area before entering the next. Visits without a zone and reload stops are passed over. One unit of cost is one change of zone; 0 means every route stays in a single zone. |
| `waiting_time_cost` | soft | `rate`, `per_vehicle` | Seconds the vehicles wait at stops between arriving and starting service, times the vehicle's rate (rate for every vehicle, or per_vehicle), so that idle time is priced apart from driving. One unit of cost is one second waited at rate 1; 0 means every service starts on arrival. |
| `max_continuous_work_cost` | hard | `max_work_seconds`, `min_rest_seconds` | Seconds a driver works (driving and service together) beyond max_work_seconds since the last rest of at least min_rest_seconds (a break, or waiting at a stop). The defaults are six hours and 30 minutes. One unit of cost is one second over; 0 means no driver works longer than the limit without resting. |
| `max_time_in_vehicle_cost` | hard | `max_seconds`, `per_visit` | Seconds a visit's goods spend on the vehicle beyond their limit (max_seconds for every visit, or per_visit), for perishable or chilled loads. The time runs from when the goods were loaded (the route's departure, the departure from the last reload stop before the visit, or from the visit that picked them up on the route) to the start of the visit's service. One unit of cost is one second over; 0 means every load is delivered in time. |
| `planned_arrival_deviation_cost` | soft | `planned`, `tolerance_seconds` | Seconds between the start of a visit's service and the time already promised for it (planned: visit, seconds on the plan's clock), beyond tolerance_seconds either way, so that a re-plan keeps the appointments customers were told. An unassigned visit is not counted. One unit of cost is one second off; 0 means every listed visit starts when it was promised. |
| `min_route_duration_cost` | soft | `min_seconds`, `per_vehicle`, `used_only` | Seconds a route's duration (from the vehicle's departure to the end of its route) falls short of the minimum: min_seconds for every vehicle, or per_vehicle, such as guaranteed paid hours. With used_only (the default) a vehicle with no visit is not counted; without it an idle vehicle is short of its whole minimum. One unit of cost is one second short; 0 means every counted vehicle works its minimum. |
| `max_visits_per_type_cost` | hard | `visit_types`, `limits` | Visits of a type (visit_types: visit, type label) on one vehicle beyond that type's limit (limits: type label, most visits per vehicle), such as at most two installations per technician a day. A type without a limit is free. One unit of cost is one visit too many; 0 means no vehicle exceeds a limit. |
| `required_companion_cost` | hard | `visit_types`, `requires` | Visits of a dependent type (visit_types: visit, type label) on a vehicle that serves no visit of the type it requires (requires: dependent type, required type), such as a delivery that needs the equipment another stop of the same route loads. One unit of cost is one such visit; 0 means every dependent visit rides with a visit of its required type. |
| `load_distance_cost` | soft | none | The load on board times the meters driven, summed over every leg of every route, so that heavy drops come early and little is hauled far. The load follows the route as the capacity cost reads it. One unit of cost is one unit of load carried one meter; 0 means nothing is carried anywhere. |
| `deadhead_cost` | soft | `max_meters`, `per_vehicle` | Meters of a route's first leg (start depot to first stop) and last leg (last stop to end depot, when the route returns) together, beyond the vehicle's allowance: max_meters for every vehicle, or per_vehicle. One unit of cost is one meter over; 0 means every route works close to its depots. |
| `max_vehicles_used_cost` | hard | `value`, `vehicles` | Vehicles that serve at least one visit beyond value, counted over the listed vehicles (vehicles; not set = every vehicle), such as only three of the hired trucks at once. One unit of cost is one vehicle too many; 0 means at most value of the counted vehicles go out. |
| `fleet_makespan_cost` | soft | none | Seconds from the earliest departure to the latest route end over the vehicles that serve a visit, so that the whole day's work is finished as early as possible. One unit of cost is one second; 0 means no vehicle goes out. |

## Starting from an existing solution

```python
from optimaru.vehicle_routing.models import solve_request, with_initial_solution

solution = solve_request(request)                        # request: a RoutePlanRequest
next_request = with_initial_solution(request, solution)  # or solution.model_dump(mode="json")
better = solve_request(next_request)
```

`with_initial_solution` returns a new request whose vehicles carry `initial_route`, a list of visit ids. The solve keeps those routes as its starting point and construction places only the visits in no route, so a partial solution works and the `unassigned` visits get another try. With `time_limit_seconds=0` a complete solution comes back as it went in. An unknown id or a visit routed twice raises `ValueError`.

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **sequence** shape; the domain solver that configures the
engine is `optimaru/vehicle_routing/cpp/vrp/solver.hpp` + `optimaru/vehicle_routing/cpp/vrp/solver.cpp`.

**Adding a move.** The engine already mixes relocate / swap / 2-opt / Or-opt / 2-opt\* tail swap moves
(weights in `Solver::Config`). The one domain move is `groupRuinRecreate` in `optimaru/vehicle_routing/cpp/vrp/search/moves/group_moves.cpp` (on the insertion scan of `visit_insertion.cpp`), registered for plans with [visit groups](#visit-groups) — use it as a template. A new move is a
`optimaru::MoveOperator<…>` registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/vehicle_routing/cpp/vrp/solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** `difficulty` is already set in `optimaru/vehicle_routing/cpp/vrp/solver.cpp` (tightest time window and largest demand first). Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, moved to the default fast path and measured.

## Benchmark

[`benchmarks/vehicle-routing`](../../../benchmarks/vehicle-routing) compares this use case with
the OR-Tools Routing solver on the same instances, rescored by the same evaluator.
