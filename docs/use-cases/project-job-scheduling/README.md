# Project job scheduling

Pick an execution mode and a start for every job of several projects, so that the jobs run in order, no resource is used beyond its capacity, and the projects finish early. The literature calls this multi-project, multi-mode RCPSP.

Derived from the Timefold Quickstarts `project-job-scheduling` example (Apache-2.0), translated and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import project_job_scheduling as pj
from optimaru.project_job_scheduling.demo import generate_demo_data

schedule = generate_demo_data()
result = pj.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_medium, result.score_soft)
```

The demo has 2 projects, 24 jobs and 7 resources. The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

Every job has one **allocation**, and the solver decides two things for it:

- `execution_mode_id`, one of the job's modes;
- `delay`, the days it waits after its last predecessor ends.

The dates follow: a job starts when its predecessors are done, plus its delay, and runs for the duration of its mode. Dates are whole days from 0.

| Field | Meaning |
|---|---|
| project `release_date` (0), `critical_path_duration` (0) | their sum is the day the project should end, the reference for its delay. The release date does not hold a project back |
| resource `capacity`, `renewable` (true) | units per day if renewable (people, machines), units for the whole schedule if not (a budget) |
| resource `project_id` (none) | the project it belongs to, for information. A resource without one must be renewable |
| job `project_id`, `job_type` ("STANDARD") | `"SOURCE"` and `"SINK"` are the start and the end of a project, each with one mode of duration 0 |
| job `successor_job_ids` ([]) | the jobs that may start only when this one has ended |
| job `execution_modes` | at least one, each with an `id`, a `duration` in days and `resource_requirements` (`resource_id`, `requirement`) |
| allocation `job_id`, `pinned` (false) | exactly one allocation per job. A pinned one keeps its mode and delay, and needs both. SOURCE and SINK are always pinned |
| `delay_range_size` (500) | delays run from 0 to this minus 1 |

A solved allocation also has its `start_date` and `end_date`. These raise `ValueError`:

- a repeated or unknown id;
- a cycle among the jobs;
- a mode that is not one of the job's, or a delay outside the range;
- a resource whose capacity and requirements add up to more than 2^31 - 1.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `non_renewable_resource_capacity_cost` | `NonRenewableResourceCapacityCost` | hard | 1 | resource units of total use above capacity, summed over the non-renewable resources |
| `renewable_resource_capacity_cost` | `RenewableResourceCapacityCost` | hard | 1 | resource-unit-days of use above capacity, summed over (renewable resource, day) |
| `project_delay_cost` | `ProjectDelayCost` | **medium** | 1 | days the SINK of each project ends after `release_date + critical_path_duration`, summed over the projects |
| `makespan_cost` | `MakespanCost` | soft | 1 | the latest SINK end date, as a day index (one value for the schedule, a max, not a sum) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per (mode, delay) value: allocations the reference plan gave it that now have another execution mode or delay ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Any of them can take any of the three levels, and none is a reward. `disruption_cost` is counted per value; the others are global: each has one total for the whole schedule.

- **Medium outranks soft.** One medium unit counts as 10^9 soft units inside the engine. A weight is in units of its level, never with the 10^9 in it: `ProjectDelayCost(weight=2)` costs two medium units per day.
- The levels stay apart while the medium total is below about 9 x 10^6 and the soft total below 10^9.
- `score_medium` and `score_soft` are whole numbers, so a fractional weight is rounded there. `constraints.score()` gives the exact value.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the one total of a constraint:

```python
from optimaru.project_job_scheduling.constraints import MakespanCost, get_constraints

result = pj.solve(schedule, time_limit_seconds=5.0, constraints=[
    *get_constraints(),
    MakespanCost(exponent=2, offset=40),   # + (days beyond day 40)^2
])
```

## How it searches

- **Start**: the allocations one after another, in the order given, each with the mode and delay that cost least. Small delays are tried first.
- **Moves**: change a mode or delay (`moves.change_weight`, 0.75), swap two (`moves.swap_weight`, 0.25), ruin and recreate.
- **`custom_moves.serial_schedule`** (on): changes the order of the schedule, or one or two modes, and places every allocation again, as early as its predecessors and the renewable resources allow. Projects that are late come first.
- **`custom_moves.share`** (0.2): half of this share of the steps goes to that move. It costs more than a small move.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 16 x the number of allocations, between 400 and 3,200.

Keep the serial schedule move on: small moves alone rarely improve a tight schedule, because one longer delay shifts every successor. With it, the makespans of 20 generated instances (30 to 120 activities) added up to 21% less after 30 s: 4,044 instead of 5,138 (2026-11-12). Two limits:

- A `delay_range_size` shorter than the schedule needs takes away much of its effect. A job that fits nowhere gets the longest delay, over capacity.
- It leaves the non-renewable resources to the score.

## Enterprise constraints

These 4 constraints belong to the optimaru Enterprise edition, which the optimaru API runs. This engine declares them but does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. They take the same five knobs as every constraint, and the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `job_time_window_cost` | hard | `earliest_starts`, `latest_ends` | Periods a job starts before its earliest start in earliest_starts, plus periods it ends after its latest end in latest_ends (both on the schedule's clock, by job index): a delivery of material that a job must wait for, or a milestone inside a project. One unit of cost is one period too early or too late; 0 means every listed job runs inside its window. |
| `project_deadline_cost` | hard | `deadlines` | Periods a project finishes after its deadline in deadlines (on the schedule's clock). One unit of cost is one period late; 0 means every listed project meets its deadline. |
| `resource_leveling_cost` | soft | none | Per renewable resource, the sum over time of the change in units used from one period to the next, so that crews and machines are used steadily rather than in peaks. One unit of cost is one unit of change; 0 means every resource is used at a constant level. |
| `weighted_project_delay_cost` | soft | `weights` | Each project's delay beyond its critical path, times its weight in weights (1 when not listed), so that important projects finish first. One unit of cost is one weighted period; 0 means no project is delayed. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). Allocations are matched by id, and one the solution leaves out is placed by the start. Pinned allocations keep the value they have on `problem`.

```python
again = pj.solve(pj.with_initial_solution(schedule, result), time_limit_seconds=5.0)
```

`recommend_placements` scores an allocation at each mode and delay, and `explain_placements` breaks a score down by allocation: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/project_job_scheduling/cpp/pjs/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem, its `optimaru::SolutionTraits` (**assignment** shape: one number per allocation for mode and delay) and the score levels |
| `score/constraint/` | one component per constraint, and in `schedule_dates.hpp` the dates they share; `constraints.hpp` makes the default set from these files |
| `score/calculation/score_calculator.cpp` | the input checks, the dates, and the score of a finished schedule built from nothing |
| `move/custom/` | one move per `*_move.hpp`, each with its switch in `custom_moves`; `serial_schedule_move.hpp` is an example. The build registers a move of your own, and `pjs_plugin_test` checks its scores |
| `move/custom/serial_schedule.hpp` | `serialSchedule` and `serialScheduleInOrder`: turn an order of the allocations into a schedule. A move of your own can call them |
| `solver.cpp` | the engine setup. `engineConfig.construction.difficulty` orders the allocations for the start |

Build and test:

```sh
OPTIMARU_USE_CASES=project_job_scheduling uv sync && uv run pytest -q tests/project_job_scheduling
cmake -B build -DOPTIMARU_USE_CASES=project_job_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Benchmark

[`benchmarks/project-job-scheduling`](../../../benchmarks/project-job-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 7 and 13 were ties.
