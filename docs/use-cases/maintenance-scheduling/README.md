# Maintenance scheduling

Give each maintenance job a crew and a start date, so that no crew does two jobs at once, jobs stay inside their dates and each ends close to its ideal date.

Derived from the Timefold Quickstarts `maintenance-scheduling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import maintenance_scheduling as mnt

schedule = mnt.generate_demo_data()          # 14 jobs, 3 crews, 8 weeks
mnt.solve(schedule, time_limit_seconds=5.0, random_seed=42)      # solved in place
print(schedule.score, schedule.score.is_feasible())
for i, job in enumerate(schedule.jobs):
    print(job.name, schedule.crews[schedule.crew_index_of(job.crew_date)].name, schedule.job_start_date(i))
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API, with JSON models and calendar dates.

## Model

The solver decides a crew and a start date per job. The end date follows from the start date and the duration.

| Field | Meaning |
|---|---|
| `from_date`, `to_date` | the calendar; `to_date` is exclusive. Jobs start on its weekdays (Mon-Fri) |
| crew `id`, `name` | who can do jobs; any crew can do any job |
| job `duration_in_days` | working days (>= 0); weekends are skipped |
| job `min_start_date` | earliest start (None = no limit) |
| job `max_end_date`, `ideal_end_date` | latest and preferred end (None = none) |
| job `tags` | jobs that share a tag should not run on the same days |
| job `pinned` | the job keeps its crew and date, and still counts in the score |

- **End dates are exclusive.** Five working days from a Monday end on the Saturday.
- **Overlaps count calendar days**, so a job open over a weekend also overlaps on that weekend.
- Dates are `datetime.date` in the JSON models and days since 1970-01-01 in the compiled classes.
- Two crews or two jobs with one id raise `ValueError`. So does a schedule with jobs but no crew, or no weekday in its calendar.

The engine sees one number per job: `crew_date = start_date_index * crew_count + crew_index`, `-1` when unassigned. `start_date_index` counts the weekdays of the calendar (`schedule.start_dates()`).

## Constraints

A **cell** is one start date of one crew.

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `min_start_date_cost` | `MinStartDateCost` | hard | 1 | per cell: days its jobs start before their `min_start_date` |
| `max_end_date_cost` | `MaxEndDateCost` | hard | 1 | per cell: days its jobs' (exclusive) end date passes their `max_end_date` |
| `before_ideal_end_date_cost` | `BeforeIdealEndDateCost` | soft | 1 | per cell: days its jobs end before their `ideal_end_date` |
| `after_ideal_end_date_cost` | `AfterIdealEndDateCost` | soft | 1,000,000 | per cell: days its jobs end after their `ideal_end_date` |
| `crew_conflict_cost` | `CrewConflictCost` | hard | 1 | one total: overlapping calendar days, summed over the job pairs of a crew |
| `tag_conflict_cost` | `TagConflictCost` | soft | 1,000 | one total: shared tags x overlapping calendar days, summed over job pairs |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per cell: jobs the reference plan started there that now have another crew or start date, or none ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- All are on by default except `disruption_cost`. None is a reward.
- Each can be `level="hard"` or `level="soft"`. There is no medium level: `level="medium"` raises `ValueError`.
- At the default weights a day late costs as much as 1,000 tag-conflict days or 1,000,000 days early.
- Unassigned jobs cost nothing.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the raw cost per cell, or the one total of the two conflict constraints. With `clip=False` and an offset, every cell counts, also an empty one.

```python
from optimaru.maintenance_scheduling.constraints import TagConflictCost, get_constraints

mnt.solve(schedule, time_limit_seconds=1.0, constraints=[
    *get_constraints(),                                  # the defaults
    TagConflictCost(weight=100, exponent=2, offset=10),  # + 100 x (tag-conflict days beyond 10)^2
])
```

## How it searches

- **Start**: jobs in their order, each at its best place.
- **Moves**: give one job another place, swap two jobs, ruin and recreate, and `InsertJobMove`.
- **`InsertJobMove`** (`custom_moves.insert_job`, on by default) puts a job on another date, on its crew or another one, and the crew's jobs in its way make room: later ones go later, earlier ones go earlier.
- **Guided moves**: a changed job gets a start date inside its own window (from `min_start_date` to the last start that ends by `ideal_end_date`) and a crew that is free, when one is found. Half of the moves try a job that is in a tag conflict. The settings are `selection.window_value_probability` (1.0), `selection.free_crew_candidates` (4) and `selection.hot_job_probability` (0.5).
- **With `constraints=` the guided moves are off**, because they aim at the default constraints.
- **Ruin and recreate as an ordinary move**: `strategies.ruin_recreate_weight` is its share of the steps (0 = off, the default) and `strategies.ruin_recreate_max_ruin` its size (12).
- A solve from nothing runs [late acceptance in stages](../../solving.md#late-acceptance-in-stages).

## Starting from an existing solution

`with_initial_solution(problem, solution)` takes JSON models and starts the search from a solved one ([the shared contract](../../solving.md#starting-from-an-existing-solution)):

```python
from optimaru.maintenance_scheduling.models import MaintenanceScheduleModel

solved = MaintenanceScheduleModel.from_core(schedule)           # `schedule` solved above
again = mnt.solve(mnt.with_initial_solution(solved, solved), time_limit_seconds=1.0, random_seed=43)
print(again.score_hard, again.score_soft)
```

- Jobs are matched by id. The construction places only the jobs the solution leaves out.
- A pinned job keeps its place in `problem`, whatever the solution says.
- `ValueError`: an unknown id, a job with only one of `crew_id` and `start_date`, a start date that is not a weekday of the calendar.

`recommend_placements` ranks the places of a job and `explain_placements` breaks the score down: [Recommend and explain placements](../../explaining.md).

## Enterprise constraints

These 3 constraints belong to the optimaru Enterprise edition. `optimaru.maintenance_scheduling.constraints` declares them (`enterprise_constraints()` lists them), so you can pick them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. The level is the one they get with `level=None`, and indices are positions in the problem's lists. [Enterprise constraints](../../constraints.md#enterprise-constraints) has the rest.

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `crew_workload_balance_cost` | soft | none | The gap between the crew with the most job days and the one with the fewest. One unit of cost is one day; 0 means every crew works as many days. |
| `max_parallel_jobs_cost` | hard | `value` | Per day, the jobs in progress beyond value, such as a site's limit on lanes closed or machines down at once. One unit of cost is one job too many on one day; 0 means no day has more than value jobs. |
| `preferred_crew_cost` | soft | `preferred` | Jobs done by a crew other than one listed for them in preferred, such as the crew certified for the equipment. One unit of cost is one such job; 0 means every listed job goes to a preferred crew. |

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/maintenance_scheduling/cpp/mnt/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: one value per job, the `crew_date`) |
| `model/demo_data.cpp` | the demo instances, the same on every platform |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases and the per-day counts |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | `prepare()` (the checks and the lookups), and the score of a finished schedule built from nothing |
| `move/custom/` | one move per file, `<subject>_move.hpp`. The build registers it in every start and gives it a switch in `custom_moves` ([Adding a move](../../adding-a-move.md)). `InsertJobMove` is the example to copy; `date_windows.hpp` has the start dates worth proposing per job |
| `solver.hpp`, `solver.cpp` | the engine setup, the guided moves, and `MoveContext`, what a move can read |

Build and test:

```sh
OPTIMARU_USE_CASES=maintenance_scheduling uv sync && uv run pytest -q tests/maintenance_scheduling
cmake -B build -DOPTIMARU_USE_CASES=maintenance_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/maintenance_scheduling/mnt_demo 15 --large     # the 48-job demo for 15 s; checks hard 0
```

## Benchmark

[`benchmarks/maintenance-scheduling`](../../../benchmarks/maintenance-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on 20 instances, scored by the same evaluator (2026-12-27, 30 s per solver). From 28 jobs up CP-SAT found no solution in that time.
