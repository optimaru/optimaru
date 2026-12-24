# Food packaging

Derived from the Timefold Quickstarts `food-packaging` example model
(Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.
Assigns packaging jobs (Job) to production lines (Line) **in order** — every product change
inserts a cleanup time that depends on the previous product, and the cleaning windows of
lines run by the same operator must not overlap.

- `optimaru/food_packaging/cpp/` — domain + constraints + solver wrapper + demo/tests.
  Uses the engine in `core/optimaru/` (header-only) as-is. `optimaru/food_packaging/cpp/fp/score/constraint/` holds
  one component per constraint (`max_end_time_cost.hpp`, `after_ideal_end_time_cost.hpp`,
  `squared_makespan_cost.hpp`, `operator_cleaning_conflict_cost.hpp`,
  `unassigned_jobs_cost.hpp`, plus `common.hpp`); `optimaru/food_packaging/cpp/fp/constraints.hpp`
  assembles the default set (`defaultConstraints()`).
- `optimaru/food_packaging/` — pybind11 bindings (`optimaru.food_packaging._core`) and the pydantic v2 mirror.

## Usage

```sh
OPTIMARU_USE_CASES=food_packaging uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/food_packaging
```

```python
from optimaru import food_packaging as fp

solution = fp.generate_demo_data()
result = fp.solve(solution, time_limit_seconds=5.0, random_seed=42)
print(result.score)
```

`solve` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`food_packaging.SolverConfig`) and `constraints` (see below). The C++ side builds and tests with:

```sh
cmake -B build -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j
ctest --test-dir build
```

## Model summary

Python names are those of the pydantic mirror, `optimaru.food_packaging.models`.

| Part of the model | How it works |
|---|---|
| Job order: `LineModel.job_ids` (decision) | an ordered list of jobs per line, the engine's sequence shape. Jobs in no list are unassigned; the engine sees them as one more list, the unassigned pool |
| Operator: `LineModel.operator_id` (decision) | reassigned by the solver wrapper with hill climbing after the search of the job lists |
| Job times: `JobModel.start_cleaning_date_time` / `start_production_date_time` / `end_date_time`, and `line_id` (derived output) | derived from list positions; a changed line is walked once for all constraints |
| Pinning: `JobModel.pinned` | a pinned job keeps its line and position; the pinned jobs of a line must be its prefix, which is hidden from the engine view |
| Score: `score_hard` / `score_medium` / `score_soft` | three levels, hard / medium / soft; internally `engine.soft = medium * 10^10 + soft`, the domain's medium fold (see the domain header comments) |

## Constraints

The score has three levels, hard / medium / soft, folded into the engine's `Score`.

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `max_end_time_cost` | `MaxEndTimeCost` | hard | 1 | per line: minutes its jobs end after `max_end_time` |
| `after_ideal_end_time_cost` | `AfterIdealEndTimeCost` | medium | 1 | per line: minutes its jobs end after `ideal_end_time` |
| `squared_makespan_cost` | `SquaredMakespanCost` | soft | 1 | per line: (end of its last job - line start)^2, 0 for an empty line |
| `operator_cleaning_conflict_cost` | `OperatorCleaningConflictCost` | hard | 1 | global: overlapping cleaning minutes of job pairs on lines of one operator |
| `unassigned_jobs_cost` | `UnassignedJobsCost` | medium | 1 | global: production minutes of the jobs on no line |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per line (then the unassigned pool): jobs the reference plan put there that are now on another line or unassigned, plus `predecessor_weight` per job whose predecessor changed; pinned jobs never count (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

`list_constraints()` and `constraint_info()` report them in this order (the unit
constraints, then the two globals); `food_packaging.constraint_info()` reports exactly
this table from the C++ components (`kDefaultLevel` / `kDefaultWeight`). Every
constraint is flippable onto any of the three levels (`level="hard"`, `"medium"` or
`"soft"`, or a `Level`), none is a reward and all five are scored by default
(`default_enabled`).

The medium weights are in **medium units**: the domain folds the medium level into the
engine's soft level as `engine.soft = medium * 10^10 + soft` (`kMediumFold` in
`optimaru/food_packaging/cpp/fp/model/domain.hpp`, reported as `medium_fold: {"kind": "into_soft", "unit": 1e10}`
on every `constraint_costs()` entry). `level="hard"` makes a
medium constraint 1 hard unit per minute, `level="soft"` 1 soft unit per minute (outside the
fold), and a `weight` is in units of the level in effect — in the
engine and in the CP-SAT reference alike. Any other constraint may move onto medium the
same way (`SquaredMakespanCost(level="medium")` charges its squared line spans in medium
units), and a repeated pick carries its own level. A solve with `constraints=` reports
`schedule.score` and every `on_new_best` score from the calculator's three levels
(`levelScores()`), not by decoding the folded soft, so a soft total of 10^10 or more stays
on soft in both.

The two medium constraints have default weight 1 on the medium level, and the fold belongs
to the domain, so `level="hard"` costs 1 hard per minute and `level="soft"` demotes them to
soft in both solvers. `constraint_costs()` is the one per-constraint surface in Python.

Besides `weight`, `level` and `exponent`, every constraint takes `offset` and `clip`
(keyword-only), and may be picked several times. A raw cost `x` (per line for the three per-line constraints,
on the one total for the two globals) is shaped as `sign(x) * max(0, |x| - offset) **
exponent` (`clip=True`, the default) or `(x - offset) ** exponent`, sign-preserving
(`clip=False`, which charges every unit the constraint evaluates, a raw 0 included, and
acts as a reward below the offset); `offset=0` is the plain shaping. The per-line
constraints evaluate the packaging lines, an empty one included, and never the unassigned
pool list (it is no line; their `constraint_costs()` entries list the lines as `"units"`).
Both apply per line (or on a global's total), not to the total violation. `clip=False` with
an offset is refused on hard (`max_end_time_cost` and `operator_cleaning_conflict_cost` by
default), because hard 0 must mean no violation; medium folds into soft here, so it takes
the literal formula. Each pick is its own instance with its own knobs, and the instances add
up:

```python
fp.solve(schedule, constraints=[
    MaxEndTimeCost(),                         # 1 hard per minute late
    MaxEndTimeCost(exponent=2, offset=30),    # + (minutes beyond 30)^2 per line
    AfterIdealEndTimeCost(),
    SquaredMakespanCost(),
    OperatorCleaningConflictCost(),
    UnassignedJobsCost(),
])
```

`fp.constraint_costs(schedule, picks)` keys the second pick `max_end_time_cost#2`. The
CP-SAT reference takes integral offsets on every constraint (one term per line, or per
global total).

## Build/run

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j4
./build/food_packaging/fp_test          # constraint hand checks + incremental==full + ScoreChecks::Full + demo feasible
./build/food_packaging/fp_plugin_test   # default assembly == full recompute, raw costs by hand, catalog, medium knobs
./build/food_packaging/fp_demo [sec]    # the demo plant (5 lines, 100 jobs), default 10 s

OPTIMARU_USE_CASES=food_packaging uv sync && uv run pytest -q tests/food_packaging
```

## Starting from an existing solution

```python
from optimaru.food_packaging.models import PackagingScheduleModel

problem = PackagingScheduleModel.from_core(fp.generate_demo_data())
solved = PackagingScheduleModel.from_core(fp.solve(problem.to_core(), time_limit_seconds=2.0, random_seed=42))
seeded = fp.with_initial_solution(problem, solved)  # or solved.model_dump(mode="json")
better = fp.solve(seeded.to_core(), time_limit_seconds=2.0, random_seed=42)
```

`with_initial_solution` returns a new problem whose lines carry the solution's `job_ids` and `operator_id`, replacing the ones the problem had. The solve keeps those lists as its starting point and construction places only the jobs in no line, so a partial solution works. Pinned jobs stay as the problem has them: a line in the solution must start with its pinned jobs. An unknown id, a job given twice, a moved pinned job or two neighbouring jobs with no cleaning time between their products raise `ValueError`.

Two things differ from the other use cases:

- Seeded operators can change. `improve_operator_assignment` runs after the search even with no time to search, and reassigns an operator whenever that strictly cuts the cleaning conflict (with `constraints=`, when the solution then scores better on your picks).
- Where lines share operators, a solve that goes on from a plan splits its time limit into five searches and reassigns the operators after each. A step limit counts for each search, and all parallel starts go on from the best plan of the search before. `config.run.operator_rounds` sets the number (0 = automatic: five here, one for a solve from nothing).

`recommend_placements` scores a job (by id) at each position of each line and ranks the best; `explain_placements` breaks the solution's score down by placement and by constraint. Both are local and read-only: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **sequence** shape; the domain solver that configures the
engine is `optimaru/food_packaging/cpp/fp/solver.hpp` + `optimaru/food_packaging/cpp/fp/solver.cpp`.

**Adding a move.** The engine already mixes relocate / swap / 2-opt / Or-opt / 2-opt\* tail swap moves
(weights in `Solver::Config`). This use case relies on the engine's generic moves only; it has no domain move yet. A new move is a
`optimaru::MoveOperator<…>` registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/food_packaging/cpp/fp/solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** Elements are placed by cheapest insertion in index order. Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, turned on by default and measured.

## Benchmark

[`benchmarks/food-packaging`](../../../benchmarks/food-packaging) compares this use case with OR-Tools CP-SAT on the same instances.
