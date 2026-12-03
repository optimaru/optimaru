# School timetabling

Derived from the Timefold Quickstarts `school-timetabling` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

Domain model, constraints and API details: [`python.md`](python.md).

## Usage

```sh
OPTIMARU_USE_CASES=school_timetabling uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/school_timetabling
```

```python
import json

problem = json.load(open("problem.json"))   # canonical TimetableProblem, see API_SPEC.md
from optimaru import school_timetabling as st
from optimaru.school_timetabling.models import TimetableRequest

request = TimetableRequest(model_input=problem, time_limit_seconds=5.0, random_seed=42)
timetable = st.solve_request(request)  # a models.TimetableResultModel
print(timetable.status, len(timetable.lessons))

converted = st.convert_problem(problem)  # or the compiled problem, a st.Timetable, solved in place
st.solve(converted.table, time_limit_seconds=5.0, random_seed=42)
print(converted.table.score, st.convert_solution(converted)["status"])
```

`solve(table, ...)` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`optimaru.school_timetabling.SolverConfig`) and `constraints` (see below), like every use case's `solve`. A request also carries `mode` (`"canonical"`, the default, or `"quickstart"`, the approximate model of `optimaru.school_timetabling.quickstart`), `weights` (the fast path's soft weights) and `initial_solution` (below). The C++ side builds and tests with:

```sh
cmake -B build -DOPTIMARU_USE_CASES=school_timetabling && cmake --build build -j
ctest --test-dir build
```

## Constraints

The constraint table (names, default levels and weights) is in
[`python.md`](python.md#constraints); it is not repeated here.

In a `constraints=` list a constraint may be picked several times (each pick its own
instance with its own knobs; the instances add up), and besides `weight`, `level` and
`exponent` every constraint takes the keyword knobs `offset` and `clip`: `TeacherGapCost(exponent=2, offset=3)` charges
`max(0, gaps - 3)**2`, `clip=False` shapes `gaps - 3` as it is (refused with an offset on
hard, the structural `fixed_slots_cost` / `parallel_groups_cost` included, because hard 0
must mean no violation). `offset=0` is the plain shaping.
`level` is `"hard"` / `"soft"` or `Level.HARD` / `Level.SOFT`, each repeated pick with its own, and
`level="medium"` raises `ValueError` (this use case has no medium level).
Details: [`optimaru/school_timetabling/`](python.md#plugin-constraint-assembly-constraints).


## Enterprise constraints

These 6 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.school_timetabling.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `course_day_spread_cost` | soft | none | For every course, how many days short its lessons fall of the most they could spread over (one day per lesson, up to the days of the week), so that a subject is met regularly rather than in a block. One unit of cost is one missing day; 0 means every course is spread as widely as it can be. |
| `late_subject_cost` | soft | `subjects`, `latest_period` | Lessons of the listed subjects (subject ids) placed after latest_period of the day, so that demanding subjects such as mathematics come while students are fresh. One unit of cost is one such lesson; 0 means every listed subject is taught by latest_period. |
| `teacher_room_change_cost` | soft | none | Times a teacher moves to another room between two lessons in consecutive periods of a day. One unit of cost is one move; 0 means no teacher changes rooms between back-to-back lessons. |
| `teacher_max_days_cost` | hard | `teachers`, `value` | Days with at least one lesson beyond value for each listed teacher (teacher ids; empty = every teacher), for part-time staff. One unit of cost is one day too many; 0 means every listed teacher comes in on at most value days. |
| `class_last_period_cost` | hard | `classes`, `last_period` | Lessons of the listed class groups (class ids; empty = every class) placed after last_period, such as younger grades that finish early. One unit of cost is one such lesson; 0 means every listed class is done by last_period. |
| `teacher_daily_load_balance_cost` | soft | none | Per teacher, the gap between their fullest and their lightest teaching day (days without lessons left out), so that no day is overloaded. One unit of cost is one period; 0 means every teacher teaches as many periods on each of their days. |

## Starting from an existing solution

```python
timetable = st.solve_request(request)
better = st.solve_request(st.with_initial_solution(request, timetable))
print(better.status, better.objective_value)
```

`with_initial_solution(request, solution)` returns a copy of the request whose `initial_solution` is `solution` (a result as the model or its JSON dict, or any `{"lessons": [...]}` with a `course_id` and a `slot` per lesson), in both modes. On the compiled problem, `inject_solution(converted, lessons)` writes it onto `converted.table`, and `solve` starts from the slots the table holds. Lessons are matched by course id, and construction places only the periods the solution leaves out, so a partial solution works. With `time_limit_seconds=0` a complete solution comes back as it went in. `room_id` is ignored, since it is recomputed from the result.

To replan with as few changes as possible, pick `DisruptionCost(reference=timetable)` next to the other constraints (canonical model); `st.disruption(request, better, timetable)` reports the weekly periods at another time, by the `(day, period)` they left. A course's periods are interchangeable: one moved counts 1. See [Replanning](../README.md#replanning-with-minimal-disruption).

`fixed_slots` stay pinned, so a course's slots beyond them must fit its free periods. An unknown course, a course given twice at one time, more slots than a course has free periods, or parallel sections at different times raise `ValueError`. A time a course may not use is accepted and scores as a hard violation, so an `INFEASIBLE` result can be resumed.

`recommend_placements` scores a lesson (by id) at each (day, period) and ranks the best; `explain_placements` breaks the solution's score down by placement and by constraint. Both are local and read-only: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **assignment** shape; the domain solver that configures the
engine is `optimaru/school_timetabling/cpp/st/canonical_solver.hpp` + `optimaru/school_timetabling/cpp/st/canonical_solver.cpp` (the default canonical model; `solver.hpp` is the seven-term quickstart model).

**Adding a move.** The engine already mixes change / swap moves
(weights in `Solver::Config`). `SmartClassSwapMove`, `ReassignMove` and `UnassignMove` live in `optimaru/school_timetabling/cpp/st/search/moves/` and are registered in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp` — add a new move as another file there. A new move is a
`optimaru::MoveOperator<…>` registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** `difficulty` is already set in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp`. Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, moved to the default fast path and measured.

## Benchmark

[`benchmarks/school-timetabling`](../../../benchmarks/school-timetabling) compares this use case with
OR-Tools CP-SAT on the same instances, rescored by the same evaluator.
