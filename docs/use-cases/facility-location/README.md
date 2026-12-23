# Facility location

Derived from the Timefold Quickstarts `facility-location` example
(Apache-2.0; see the repository [NOTICE](../../../NOTICE)),
built on this repository's C++ engine (`core/optimaru/`).
The classic FLP: pick one facility for every consumer.

## Usage

```sh
OPTIMARU_USE_CASES=facility_location uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/facility_location
```

```python
from optimaru import facility_location as fl

facilities = [
    fl.Facility("F1", fl.Location(51.50, -0.12), 50_000, 300),   # id, location, setup cost, capacity
    fl.Facility("F2", fl.Location(51.52, -0.08), 40_000, 300),
]
consumers = [fl.Consumer(f"C{i}", fl.Location(51.49 + i * 0.005, -0.10), 30) for i in range(10)]
problem = fl.FacilityLocationProblem(
    facilities, consumers, fl.Location(51.44, -0.16), fl.Location(51.56, -0.01)
)
fl.solve(problem, time_limit_seconds=5.0, random_seed=42)          # solves in place
print(problem.score, problem.total_cost())
```

`solve` returns the problem it was given, solved in place; the score is its `score` (`.hard`, `.soft`). It takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`facility_location.SolverConfig`) and `constraints` (see below). The C++ side builds and tests with:

```sh
cmake -B build -DOPTIMARU_USE_CASES=facility_location && cmake --build build -j
ctest --test-dir build
```

## Domain (assignment shape)

- `Consumer.facility` — the only decision variable. An index into `facilities`,
  `-1` = unassigned.
- `Facility` — a plain problem fact; the score calculator maintains its aggregates
  (assigned demand, consumer count).
- Distance = `ceil(Euclidean degree distance x 111 km)` (`Location.distance_to`), or the
  problem's `distances` when given: consumer-to-facility meters, consumer-major
  (`distances[consumer][facility]`), such as road distances from a routing service. A given
  matrix must be consumer count x facility count with every value in 0..2^53, or scoring and
  solving raise `ValueError`. `total_distance_meters()` reports meters from the same source.
- `Consumer.distance_weight` (default 1, finite, at least 0) is what one meter of that
  consumer's distance costs in `distance_from_facility_cost`. Give it a consumer's volume or
  its trips per period and that cost becomes volume x distance, the transport side of a
  network study; at 1 it counts plain meters, as before. A weighted distance above 2^53, or
  weighted distances that can sum above it, raise `ValueError` too: past 2^53 the score
  would stop being exact.
- Two facilities or two consumers of one id make scoring and solving raise `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per facility (0 = no violation) |
|---|---|---|---|---|
| `facility_capacity_cost` | `FacilityCapacityCost` | hard | 1 | `max(0, assigned demand - capacity)` while used |
| `facility_setup_cost` | `FacilitySetupCost` | soft | 2 | its setup cost while it serves at least one consumer |
| `distance_from_facility_cost` | `DistanceFromFacilityCost` | soft | 6 | summed consumer-to-facility distance (m) x each consumer's `distance_weight`, rounded to an integer per consumer |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | consumers the reference plan assigned to the facility that are now on another facility or unassigned (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

Every constraint is flippable (`level="hard"` / `level="soft"`), none is a reward and the
three others are scored by default (`default_enabled`); `disruption_cost` is scored only when
picked with a reference plan, and its 1 per consumer competes with meters and setup costs, so
give it a weight in those units (what keeping one consumer's facility is worth);
`facility_location.constraint_info()` reports exactly this table from the C++
components (`kDefaultLevel` / `kDefaultWeight`).

The problem carries no weights: they come only from constraint selections, e.g.
`constraints=[FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=5)]`
to weigh distance 5 instead of 6.

Besides `weight`, `level` and `exponent`, every constraint takes `offset` and `clip`
(keyword-only), and may be picked several times. Each facility's raw cost `x` is shaped as
`sign(x) * max(0, |x| - offset) ** exponent` (`clip=True`, the default) or
`(x - offset) ** exponent`, sign-preserving (`clip=False`, which lowers the penalty of every
facility below the offset, an unused one included); `offset=0` is the plain shaping. Both
apply per facility, not to the total. `clip=False` with an offset is refused on hard (the
capacity constraint by default), because hard 0 must mean no violation. Each pick is its own
instance with its own knobs, and the instances add up:

```python
fl.solve(problem, constraints=[
    FacilityCapacityCost(),
    FacilitySetupCost(),
    DistanceFromFacilityCost(),                                    # 6 x distance
    DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500),  # + 0.01 x (distance beyond 500 m)^2
])
```

`fl.constraint_costs(problem, picks)` keys the second pick `distance_from_facility_cost#2`.

## C++

- `optimaru/facility_location/cpp/fl/model/domain.hpp` — domain + `optimaru::SolutionTraits` specialization
- `optimaru/facility_location/cpp/fl/score/constraint/` — one component per constraint: `facility_capacity_cost.hpp`,
  `facility_setup_cost.hpp`, `distance_from_facility_cost.hpp` (+ `common.hpp`);
  `optimaru/facility_location/cpp/fl/constraints.hpp` assembles the default set (`defaultConstraints()`)
- `score_calculator` — full recompute: the reference the assembly is checked against, `calculate_score`
  and the final score of a default solve
- `solver` — engine wrapper (construction, late acceptance in stages, the macro moves
  `CloseFacilityMove` and `SwapFacilityMove`, adaptive ruin & recreate)
- `optimaru/facility_location/cpp/main.cpp` — demo instance
  (30 facilities x capacity 150, 60 consumers x demand 15, London box, setup cost N(50000, 10000²))

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=facility_location
cmake --build build -j4
./build/facility_location/fl_test         # per-constraint hand checks + 3000 random moves incremental==full + ScoreChecks::Full solve
./build/facility_location/fl_plugin_test  # default assembly == full recompute, raw costs by hand, catalog, overrides
./build/facility_location/fl_demo 10   # 10 s solve; checks hard 0 + every consumer assigned (exit 0)
```

## Python

pybind11 package `facility_location` (module `optimaru.facility_location._core`).

```bash
OPTIMARU_USE_CASES=facility_location uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/facility_location
```

```python
from optimaru import facility_location as fl

problem = fl.FacilityLocationProblem(facilities, consumers)
fl.solve(problem, time_limit_seconds=5.0, random_seed=42)
print(problem.score, problem.used_facility_count(), problem.total_cost())
```

The pydantic v2 serialization mirror is `optimaru.facility_location.models`
(`FacilityLocationProblemModel.from_core / to_core`).

## Search

The construction gives every consumer its best facility one by one, which opens many
facilities; late acceptance then works with the engine's change / swap moves, its
ruin-and-recreate kicks, and two macro moves of the domain (a third is off by default)
(`optimaru/facility_location/cpp/fl/move/custom/`, registered in `fl/solver.cpp`). They exist because
`facility_setup_cost` is a step function: a facility stops costing only when its last
consumer leaves, and starts costing with its first.

- **`CloseFacilityMove`** (`custom_moves.close_facility`) empties one used facility in one move:
  its consumers go to the nearest facilities with room, or all together to one other site.
- **`SwapFacilityMove`** (`custom_moves.swap_facility`) opens a closed facility and closes the one
  that serves its surroundings. The closed one's consumers go to their nearest facility
  with room, and then each facility with room takes the consumers that are nearer to it
  than to where they are. Without this move the search keeps the facilities it first
  settles on and only improves who goes where.
- **`OpenFacilityMove`** (`custom_moves.open_facility`, off by default) is the second half of
  the swap on its own: it opens a closed facility and lets it take the consumers nearer to it
  than to where they are, closing none. It is the one move that reaches a solution with one
  facility more.

The shortlists the moves read (`buildFacilityPreference`, `buildNearestConsumers`), the plan
the swap and the open moves fill (`FacilityPlan`: its census, the step that sends a consumer to
its nearest facility with room and the one that lets a facility with room take the consumers
nearer to it) is in
`optimaru/facility_location/cpp/fl/move/custom/facility_plan.hpp` and `OpenFacilityMove` in
`open_facility_move.hpp` beside it, so a move of a build's own
([docs/extending.md](../../extending.md#a-builds-own-moves)) can use them.

A solve that starts from nothing runs
[late acceptance in stages](../README.md#late-acceptance-in-stages), and from the first
restart on it draws the two macro moves on a tenth of the steps `custom_moves.share`
allows: a later stage takes worse solutions for a long while, and the macro moves, which
each make a pass over every consumer, would take the steps that settle who goes where. A
solve from a given assignment has no stages and keeps the full share.

Measured on the six instances that
[`benchmarks/facility-location`](../../../benchmarks/facility-location) had before its
ladder grew to 20 (`small`, `demo`, `medium`, `medium-2`, `large`, `xlarge`; 30 s, three
seeds, one thread), as the mean cost above OR-Tools CP-SAT's at 30 s on 8 workers:

| search | mean cost above CP-SAT's |
| --- | ---: |
| 0.5.0: no swaps, one history | 1.91% |
| stages | 1.71% |
| swaps and stages, the full share throughout | 0.51% |
| swaps and stages, a tenth of the share from the first restart on (the default) | 0.07% |

A short solve gains too: after 50,000 steps the mean cost of a 200-consumer instance over
8 seeds is 3.10 million, against 3.22 million in 0.5.0. From a given assignment the mean
cost above CP-SAT's is 0.15% to 0.80% with the swaps and 2.40% to 3.00% without, on the 60-
and the 200-consumer instance (36 seeds, 300,000 steps, from a rough assignment and from a
solved 80% of the consumers). What the search still cannot do is open a facility without
closing another: a solve from a plan that needs one more facility for its new consumers
keeps the plan's facilities.


## Enterprise constraints

These 5 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.facility_location.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `max_open_facilities_cost` | hard | `value` | Facilities in use beyond value, a budget on how many sites may open. One unit of cost is one facility too many; 0 means at most value facilities serve consumers. |
| `max_service_distance_cost` | hard | `max_distance` | Distance between a consumer and its facility beyond max_distance, a promise such as next-day delivery range. One unit of cost is one unit of distance over; 0 means every consumer is within reach. |
| `facility_utilization_balance_cost` | soft | none | The gap, in percentage points, between the most and the least utilized open facility (demand served over capacity). One unit of cost is one percentage point; 0 means every open facility is as full. |
| `required_facility_cost` | hard | `facilities` | Facilities listed in facilities that serve no consumer: sites that are already running, or are committed, and must stay part of the network. One unit of cost is one listed facility left unused; 0 means every listed facility serves at least one consumer. |
| `min_open_facilities_cost` | hard | `value` | Facilities in use short of value, a floor on how many sites open (for resilience, or coverage a contract asks for). One unit of cost is one facility too few; 0 means at least value facilities serve consumers. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` returns a copy of `problem` whose search starts from `solution`, which is `FacilityLocationProblemModel.from_core(problem)` or that model as a JSON dict. `solve` takes the engine object, so convert the result with `to_core()`:

```python
from optimaru.facility_location.models import FacilityLocationProblemModel

solved = FacilityLocationProblemModel.from_core(problem)        # `problem` solved above
restart = fl.with_initial_solution(solved, solved).to_core()    # same facts, so it can be both arguments
fl.solve(restart, time_limit_seconds=5.0, random_seed=43)
print(restart.score, restart.total_cost())
```

Consumers are matched by id. A consumer the solution leaves out is placed by the construction heuristic, and a complete solution is exactly where the search starts. `facility` is a position in `facilities`, so a solution that lists different facilities, or the same ones in another order, raises `ValueError`. So do unknown ids and out-of-range values, before anything reaches the engine, which does not range-check.

`recommend_placements` scores a consumer (by id) at each facility and ranks the best; `explain_placements` breaks the solution's score down by placement and by constraint. Both are local and read-only: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **assignment** shape; the domain solver that configures the
engine is `optimaru/facility_location/cpp/fl/solver.hpp` + `optimaru/facility_location/cpp/fl/solver.cpp`.

**Adding a move.** The engine already mixes change / swap moves
(weights in `Solver::Config`). `CloseFacilityMove` (empties a facility by moving all its consumers) and `SwapFacilityMove` (opens one facility and closes another) are defined one per header in `optimaru/facility_location/cpp/fl/move/custom/` and registered in `optimaru/facility_location/cpp/fl/solver.cpp` (`runEngine`) — use them as the template; `OpenFacilityMove` is there too, and what the swap stands on is in `optimaru/facility_location/cpp/fl/move/custom/facility_plan.hpp`. A new move is a
`optimaru::BatchMove<…>`, as these three are (it proposes which consumers go where, and the
engine scores, writes and undoes), or a `optimaru::MoveOperator<…>`, registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/facility_location/cpp/fl/solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** Entities are placed in index order (First Fit). Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, turned on by default and measured.

## Benchmark

[`benchmarks/facility-location`](../../../benchmarks/facility-location) compares this use case with OR-Tools CP-SAT on the same instances.
