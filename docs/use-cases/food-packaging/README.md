# Food packaging

Put packaging jobs on production lines, in order, so that they are done in time. Every change of product inserts a cleaning time that depends on the product before, and an operator who runs several lines can clean only one of them at a time.

Derived from the Timefold Quickstarts `food-packaging` example model (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import food_packaging as fp

solution = fp.generate_demo_data()
result = fp.solve(solution, time_limit_seconds=5.0, random_seed=42)
print(result.score)
```

The demo plant has 5 lines and 100 jobs. The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) shows the problem as JSON and the rest of the Python API.

## Model

The solver decides two things per line: `job_ids`, its jobs in the order they run, and `operator_id`. A job on no line is unassigned.

| Field | Meaning |
|---|---|
| product `cleaning_durations` ({}) | cleaning time by the id of the product made just before on the line. A pair without an entry may never be neighbours |
| line `start_date_time` | when its first job starts, without cleaning |
| line `operator_id` (None) | who runs it. The solver fills in what is missing and may change it |
| line `job_ids` ([]) | the jobs it already has, in order: the solve starts from them |
| job `product_id`, `duration` | what is made, and how long it takes |
| job `ideal_end_time`, `max_end_time` | when it should be done, and when it must be |
| job `pinned` (False) | the job keeps its line and position. The pinned jobs of a line are its first ones |
| job `min_start_time`, `priority`, schedule `from_date`, `to_date` | information only: no constraint reads them |

Times are read to the minute; a `datetime` without a zone is read as UTC, one with a zone is converted, and those of the result have none. A solved job has its `line_id`, `start_cleaning_date_time`, `start_production_date_time` and `end_date_time`.

These raise `ValueError`:

- a repeated or unknown id, or a negative cleaning duration;
- a pair of products without a cleaning time, when two unpinned jobs (or the last pinned job of a line and an unpinned one) could meet. Give every pair that can meet a time;
- times beyond 2^40 minutes, or durations plus one longest cleaning per job above 2^31 minutes.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per line: minutes its jobs end after `max_end_time` |
| `after_ideal_end_time_cost` | `AfterIdealEndTimeCost` | medium | 1 | per line: minutes its jobs end after `ideal_end_time` |
| `squared_makespan_cost` | `SquaredMakespanCost` | soft | 1 | per line: (end of its last job - line start)^2, 0 for an empty line |
| `operator_cleaning_conflict_cost` | `OperatorCleaningConflictCost` | hard | 1 | global: overlapping cleaning minutes of job pairs on lines of one operator |
| `unassigned_jobs_cost` | `UnassignedJobsCost` | medium | 1 | global: production minutes of the jobs on no line |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per line (then the unassigned jobs): jobs the reference plan put there that are now on another line or unassigned, plus `predecessor_weight` per job whose predecessor changed; pinned jobs never count ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Any of them can take any of the three levels, and none is a reward. Medium lies between hard and soft: one medium unit counts as 10^10 soft units. A weight is in units of its level, so `UnassignedJobsCost(level="soft")` costs one soft unit per minute.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each line (an empty one too, never the unassigned jobs), and the one total of a global one:

```python
from optimaru.food_packaging.constraints import MaxEndTimeCost, get_constraints

fp.solve(solution, constraints=[
    *get_constraints(),                       # 1 hard per minute late
    MaxEndTimeCost(exponent=2, offset=30),    # + (minutes beyond 30)^2 per line
])
```

## How it searches

- **Start**: each job goes where it costs least, in the order given (cheapest insertion).
- **Moves**: move a job (`moves.relocate_weight`, 0.55), swap two (`list_swap_weight`, 0.25), reverse a stretch (`two_opt_weight`, 0.08), move a short run (`or_opt_weight`, 0.07), swap the ends of two lists (`tail_swap_weight`, 0.05), and ruin and recreate (from 4 unpinned jobs). There is no move of its own.
- **Nearby jobs**: with `selection.nearby_probability` (0.8) a move looks among the `selection.nearby_size` (10) jobs with the shortest cleaning between them, then the closest ideal end times.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 8 x the number of unpinned jobs, between 400 and 3,200. The search runs [in stages](../../solving.md#late-acceptance-in-stages).
- **Operators** are not part of these moves. After the search, a line gets another operator where that cuts the cleaning conflicts. This is exact with at least as many operators as lines, and a heuristic with fewer.
- **`run.operator_rounds`** splits the time limit into that many searches, with the operators improved after each. 0 is automatic: five when the solve starts from a plan whose lines share operators, else one. A step limit counts for each search, and all parallel starts go on from the best plan of the search before.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). It replaces every line's `job_ids` and `operator_id`; a line the solution leaves out starts empty. Only jobs on no line are placed by the start.

```python
from optimaru.food_packaging.models import PackagingScheduleModel

problem = PackagingScheduleModel.from_core(fp.generate_demo_data())
solved = fp.solve(problem, time_limit_seconds=2.0)
again = fp.solve(fp.with_initial_solution(problem, solved), time_limit_seconds=2.0)
```

- Pinned jobs stay as the problem has them. A line of the solution must start with its pinned jobs, else `ValueError`.
- Two neighbouring jobs without a cleaning time between their products raise `ValueError`.
- The operators you give can change, even with a time limit of 0: a line gets another one when that cuts the cleaning conflicts (with `constraints=`, when the schedule then scores better on your picks).

`recommend_placements` and `explain_placements` say what putting a job at each position of each line does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/food_packaging/cpp/fp/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem, its `optimaru::SolutionTraits` (**sequence** shape; the pinned jobs at the head of a line are hidden from the engine) and the medium level (`kMediumFold`) |
| `model/demo_data.cpp` | the demo plant, drawn with seed 37; Monday 00:00 is minute 0 |
| `score/constraint/` | one component per constraint; `common.hpp` has the shared bases |
| `score/constraint/line_times.hpp` | `detail::LineTimes`, the walk of a line that the constraints share |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the input checks (`prepare`), the derived job times, and the score of a finished schedule built from nothing |
| `move/custom/` | the place for a move of your own, one per file ([Adding a move](../../adding-a-move.md)). The build registers it and gives it a switch in `custom_moves` |
| `solver.cpp` | the engine setup, where you register a ruin of your own (`engineConfig.construction.difficulty` orders the jobs for the start), and the operators: `assignMissingOperators` before the search, `improveOperatorAssignment` after it |

- `operatorCleaningConflictCost` counts pairs on different lines only: the cleaning windows of one line never overlap.
- A score treats lines without an operator (`operator_index == -1`) as if they shared one. A solve gives every line an operator first.
- `prepare` checks that the pinned jobs of a line are its first ones. Pinning the jobs that have already started always fits.

Build and test:

```sh
OPTIMARU_USE_CASES=food_packaging uv sync && uv run pytest -q tests/food_packaging
cmake -B build -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/food_packaging/fp_demo 10      # the demo plant, 10 seconds
```

## Benchmark

[`benchmarks/food-packaging`](../../../benchmarks/food-packaging/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 19 and CP-SAT on 1.
