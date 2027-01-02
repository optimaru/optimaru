# Assembly-line balancing

Put every task on one station of a paced line, so that no station exceeds the cycle time, no task comes before the work it depends on, and as few stations as possible are used. This is the SALBP-1 problem of the literature (Scholl 1999; Otto, Otto and Scholl 2013), with zoning and allowed stations added.

## Usage

```python
from optimaru import assembly_line_balancing as alb
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingProblemModel, PrecedenceModel, TaskModel

problem = AssemblyLineBalancingProblemModel(
    cycle_time=5,
    tasks=[TaskModel(id="A", duration=3), TaskModel(id="B", duration=3), TaskModel(id="C", duration=2)],
    precedences=[PrecedenceModel(before="A", after="B")],
)
result = alb.solve(problem, time_limit_seconds=1.0, random_seed=42)   # a new, solved model
print({task.id: task.station for task in result.tasks}, result.stations_used)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per task: `station`, counted from 0 (-1 = unassigned). Durations and the cycle time are whole numbers in one time unit of your choice.

| Field | Meaning |
|---|---|
| `cycle_time` | the most work one station may hold |
| `max_stations` (none) | how many stations the line may use: indices 0 to `max_stations` - 1 |
| task `duration` | its processing time |
| task `min_station` (0), `max_station` (none) | the first and last station it may go to |
| task `fixed_station` (none) | the station it must be on. A penalty, not a pin: the solver may move it |
| task `forbidden_stations` ([]) | stations it may not be on |
| `precedences` ([]) | `before` and `after`: `after` may share the station of `before`, but not come earlier |
| `same_station_groups` ([]) | an `id` and at least two `task_ids` that belong on one station |
| `different_station_pairs` ([]) | `first` and `second` may not share a station |

A solved model also has `stations_used`, `station_loads`, `score_hard` and `score_soft`. A station inside the line can be empty: it has a load of 0 and does not count as used.

These raise `ValueError`:

- a repeated task id, two groups with one id, or an id no task has;
- a cycle in `precedences`;
- a `duration` or `cycle_time` of 0 or less, or a `max_stations` below 1;
- in the model, a station (`min_station`, `max_station`, `fixed_station`, `forbidden_stations`) at or above the number of tasks, or a `fixed_station` outside the task's own allowed stations;
- durations that add up to more than 2^53.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) | Unit |
|---|---|---|---|---|---|
| `station_capacity_cost` | `StationCapacityCost` | hard | 1 | `max(0, load - cycle_time)` | per station |
| `task_precedence_cost` | `TaskPrecedenceCost` | hard | 1 | precedences with `station(before) > station(after)` (a duplicate counts per copy) | global |
| `max_stations_cost` | `MaxStationsCost` | hard | 1 | per task `max(0, station - max_stations + 1)` | per station |
| `task_station_bounds_cost` | `TaskStationBoundsCost` | hard | 1 | per task `max(0, min_station - station) + max(0, station - max_station)` | per station |
| `fixed_task_stations_cost` | `FixedTaskStationsCost` | hard | 1 | 1 per task off its `fixed_station` | per station |
| `forbidden_task_stations_cost` | `ForbiddenTaskStationsCost` | hard | 1 | 1 per task on one of its `forbidden_stations` (a station listed twice counts once) | per station |
| `same_station_groups_cost` | `SameStationGroupsCost` | hard | 1 | per group `max(0, distinct stations of its members - 1)` | global |
| `different_station_pairs_cost` | `DifferentStationPairsCost` | hard | 1 | 1 per pair sharing a station (a pair of a task with itself always) | per station |
| `used_stations_cost` | `UsedStationsCost` | soft | 1 | stations with a load > 0 (the SALBP-1 objective) | global |
| `workload_imbalance_cost` | `WorkloadImbalanceCost` | soft | **0** (off) | max - min load over the used stations | global |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | tasks the reference plan put on the station that are now on another station or unassigned ([Replanning](../../solving.md#replanning-with-minimal-disruption)) | per station |

All are on by default except `workload_imbalance_cost` and `disruption_cost`. Any of them can be hard or soft, and none is a reward. There is no medium level: `level="medium"` raises `ValueError`. An unassigned task costs nothing.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each station, or the one total of a global:

```python
from optimaru.assembly_line_balancing.constraints import UsedStationsCost, get_constraints

solved = alb.solve(problem, time_limit_seconds=1.0, constraints=[
    *get_constraints(),                        # the defaults
    UsedStationsCost(weight=10, offset=4),     # + 10 per used station beyond the fourth
])
```

- `clip=False` with an offset is refused on a hard constraint. On a soft one it lowers the cost of every station below the offset, empty ones too.
- `max_stations_cost` and `forbidden_task_stations_cost` look only at the stations they can charge: those from `max_stations` on, and those some task forbids. `clip=False` changes no other station.
- Hard costs are rounded per station.

## How it searches

- **Start**: tasks in precedence order, each on the current station while it has room, else on the next one. A task with a `fixed_station` goes there.
- **Moves**: move a task (`moves.change_weight`, 0.75), swap two (`moves.swap_weight`, 0.25), ruin and recreate.
- **`custom_moves.close_station`** (on): empties a used station in one move, preferring the lighter ones, and puts its tasks where precedence and room allow. `custom_moves.share` (1.0) sets how often.
- **`selection.value_recommender_probability`** (0.5): how often a move picks a station that breaks no precedence and no station limit of the task, instead of any station.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 8 x the number of tasks, between 400 and 3,200.

The solver may use as many stations as there are tasks, or as the start needed if that is more.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). Tasks are matched by id; one that is left out, or at -1, is placed by the start.

- The solution may break rules: `max_stations`, the allowed stations and `fixed_station` stay penalties.
- A station at or above max(number of tasks, 2^20) raises `ValueError`.

```python
from optimaru.assembly_line_balancing import with_initial_solution

warm = alb.solve(with_initial_solution(problem, result), time_limit_seconds=1.0)
```

`recommend_placements` scores a task at each station, and `explain_placements` breaks a score down by task: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/assembly_line_balancing/cpp/alb/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: a station per task) |
| `score/constraint/` | one component per constraint, and their bases in `common.hpp`; `constraints.hpp` makes the default set from these files |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished line built from nothing |
| `construct/construction.cpp` | the start. `tests/assembly_line_balancing/reference_assembly_line_balancing.py` has the same one in Python, and tests compare the two |
| `solver.cpp` | the engine setup |
| `move/custom/` | one move per file, each with its switch in `custom_moves`. Copy `close_station_move.hpp` for a move of your own: the build registers it, and `alb_plugin_test` checks its scores |

Build and test:

```sh
OPTIMARU_USE_CASES=assembly_line_balancing uv sync && uv run pytest -q tests/assembly_line_balancing
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=assembly_line_balancing && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

`./build/assembly_line_balancing/alb_demo 5` solves a line of 100 tasks for 5 seconds.

## Benchmark

[`benchmarks/assembly-line-balancing`](../../../benchmarks/assembly-line-balancing/README.md#results) compares this use case with OR-Tools CP-SAT on the public SALBP-1 archive of Otto et al. On 2026-12-27 (30 s per solver) the engine reached the archive's best known station count on all 15 lines of 20 to 100 tasks and CP-SAT on 14. On five lines of 1,000 tasks, where CP-SAT was not run, the engine ended between 6.8% below and 2.9% above it.
