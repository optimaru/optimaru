# Facility location

Give each consumer one facility, so that no facility serves more than its capacity and the setup cost of the facilities in use plus the distances to the consumers is as low as possible.

Derived from the Timefold Quickstarts `facility-location` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)).

## Usage

```python
from optimaru import facility_location as fl

facilities = [
    fl.Facility("F1", fl.Location(51.50, -0.12), 50_000, 300),   # id, location, setup cost, capacity
    fl.Facility("F2", fl.Location(51.52, -0.08), 40_000, 300),
]
consumers = [fl.Consumer(f"C{i}", fl.Location(51.49 + i * 0.005, -0.10), 30) for i in range(10)]   # id, location, demand
problem = fl.FacilityLocationProblem(facilities, consumers)
fl.solve(problem, time_limit_seconds=5.0, random_seed=42)        # solved in place
print(problem.score, problem.total_cost(), problem.assignment()) # assignment: a facility position per consumer
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API, with JSON models.

## Model

The solver decides one thing per consumer: `facility`, a position in `facilities` (`-1` = unassigned).

| Field | Meaning |
|---|---|
| facility `id`, `location` | latitude and longitude in degrees |
| facility `setup_cost` (>= 0) | paid once when the facility serves at least one consumer |
| facility `capacity` (>= 0) | the demand it can serve |
| consumer `id`, `location`, `demand` (>= 0) | who is served, where, and how much capacity it takes |
| consumer `distance_weight` (1.0, >= 0) | what one meter costs for this consumer. Give a volume or trips per period, and the cost becomes volume x distance |
| `distances` (none) | your own meters, `distances[consumer][facility]`, such as road distances |

- **Without `distances`** a distance is the straight line in degrees x 111 km, rounded up to a meter. It does not correct for latitude.
- **With `distances`** the matrix needs a row per consumer and a value per facility, each from 0 to 2^53.
- `ValueError` is raised for a matrix of another shape, for weighted distances that can add up to more than 2^53, and for two facilities or two consumers with one id.
- `south_west_corner` and `north_east_corner` are map corners for a display. The solver does not read them.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per facility (0 = no violation) |
|---|---|---|---|---|
| `facility_capacity_cost` | `FacilityCapacityCost` | hard | 1 | `max(0, assigned demand - capacity)` while used |
| `facility_setup_cost` | `FacilitySetupCost` | soft | 2 | its setup cost while it serves at least one consumer |
| `distance_from_facility_cost` | `DistanceFromFacilityCost` | soft | 6 | summed consumer-to-facility distance (m) x each consumer's `distance_weight`, rounded to an integer per consumer |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | consumers the reference plan assigned to the facility that are now on another facility or unassigned ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- All are on by default except `disruption_cost`. Each can be `level="hard"` or `level="soft"`; none is a reward.
- `disruption_cost` competes with meters and setup costs. Give it the weight that keeping one consumer's facility is worth.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the raw cost of each facility, not the total. With `clip=False` and an offset, an unused facility counts too.

```python
from optimaru.facility_location.constraints import DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost

fl.solve(problem, time_limit_seconds=1.0, constraints=[
    FacilityCapacityCost(),
    FacilitySetupCost(),
    DistanceFromFacilityCost(),                                     # 6 x distance
    DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500),  # + 0.01 x (distance beyond 500 m)^2
])
```

## How it searches

- **Start**: consumers in their order, each at its best facility. This opens many facilities.
- **Moves**: give one consumer another facility, swap two, ruin and recreate, and the moves below. They change whole facilities, because a setup cost goes away only with the last consumer.

| Setting | Default | What the move does |
|---|---|---|
| `custom_moves.close_facility` | on | empties one facility: its consumers go to the nearest ones with room, or all to one other site |
| `custom_moves.swap_facility` | on | opens a closed facility and closes the one that serves its surroundings |
| `custom_moves.resite_facility` | on | opens and closes up to two facilities each around one consumer, then settles who goes where |
| `custom_moves.open_facility` | off | opens a closed facility and closes none |

- `custom_moves.close_facility_keep` (8) is how many near facilities the moves that close one look at for a consumer that has to leave; 0 turns those moves off.
- `custom_moves.share` (1) is the share of the steps these moves divide with the small ones.
- A solve from nothing runs [late acceptance in stages](../../solving.md#late-acceptance-in-stages).

## Starting from an existing solution

`with_initial_solution(problem, solution)` takes JSON models and starts the search from a solved one ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.facility_location.models import FacilityLocationProblemModel

solved = FacilityLocationProblemModel.from_core(problem)        # `problem` solved above
again = fl.solve(fl.with_initial_solution(solved, solved), time_limit_seconds=1.0, random_seed=43)
print(again.score_hard, again.score_soft)
```

Consumers are matched by id. The construction places only the consumers the solution leaves out. `ValueError`: other facilities than in the problem or another order of them, an unknown id, a `facility` out of range.

`recommend_placements` ranks the facilities for a consumer and `explain_placements` breaks the score down: [Recommend and explain placements](../../explaining.md).

## Enterprise constraints

These 5 constraints belong to the optimaru Enterprise edition. `optimaru.facility_location.constraints` declares them (`enterprise_constraints()` lists them), so you can pick them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level is the one they get with `level=None`, and indices are positions in the problem's lists. [Enterprise constraints](../../constraints.md#enterprise-constraints) has the rest.

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `facility_utilization_balance_cost` | soft | none | The gap, in percentage points, between the most and the least utilized open facility (demand served over capacity). One unit of cost is one percentage point; 0 means every open facility is as full. |
| `max_open_facilities_cost` | hard | `value` | Facilities in use beyond value, a budget on how many sites may open. One unit of cost is one facility too many; 0 means at most value facilities serve consumers. |
| `max_service_distance_cost` | hard | `max_distance` | Distance between a consumer and its facility beyond max_distance, a promise such as next-day delivery range. One unit of cost is one unit of distance over; 0 means every consumer is within reach. |
| `min_open_facilities_cost` | hard | `value` | Facilities in use short of value, a floor on how many sites open (for resilience, or coverage a contract asks for). One unit of cost is one facility too few; 0 means at least value facilities serve consumers. |
| `required_facility_cost` | hard | `facilities` | Facilities listed in facilities that serve no consumer: sites that are already running, or are committed, and must stay part of the network. One unit of cost is one listed facility left unused; 0 means every listed facility serves at least one consumer. |

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/facility_location/cpp/fl/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape) |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | `prepare()` (the checks and the distances), and the score of a finished assignment built from nothing |
| `move/custom/` | one move per file, `<subject>_move.hpp`. The build registers it in every start and gives it a switch in `custom_moves` ([Adding a move](../../adding-a-move.md)). Copy one for a move of your own; `facility_plan.hpp` has what they share: the lists of near facilities and consumers, and `FacilityPlan` |
| `solver.hpp`, `solver.cpp` | the engine setup, and `MoveContext`, what a move can read |

Build and test:

```sh
OPTIMARU_USE_CASES=facility_location uv sync && uv run pytest -q tests/facility_location
cmake -B build -DOPTIMARU_USE_CASES=facility_location && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/facility_location/fl_demo 10     # 30 facilities, 60 consumers, 10 s; checks hard 0
```

## Benchmark

[`benchmarks/facility-location`](../../../benchmarks/facility-location/README.md#results) compares this use case with OR-Tools CP-SAT on 20 instances, scored by the same evaluator (2026-12-27, 30 s per solver). Both reach the same score on 10 of the 13 instances with up to 200 consumers, and CP-SAT is up to 0.7% better on the other three. On the 7 with 600 and 1,200 consumers CP-SAT is 0.5% to 2.0% better.
