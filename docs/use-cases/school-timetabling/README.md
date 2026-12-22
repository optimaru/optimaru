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

`solve(table, ...)` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config` (`optimaru.school_timetabling.SolverConfig`) and `constraints` (see below), like every use case's `solve`. A request also carries `mode` (`"canonical"`, the default, or `"quickstart"`, the approximate model of `optimaru.school_timetabling.quickstart`), `weights` (the soft weights of a solve without `constraints=`) and `initial_solution` (below). The C++ side builds and tests with:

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

These 30 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.school_timetabling.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Teachers, classes, subjects and courses in their parameters are the problem's ids, and periods are counted from 1. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `course_day_spread_cost` | soft | none | For every course, how many days short its lessons fall of the most they could spread over (one day per lesson, up to the days of the week), so that a subject is met regularly rather than in a block. One unit of cost is one missing day; 0 means every course is spread as widely as it can be. |
| `late_subject_cost` | soft | `subjects`, `latest_period` | Lessons of the listed subjects (subject ids) placed after latest_period of the day, so that demanding subjects such as mathematics come while students are fresh. One unit of cost is one such lesson; 0 means every listed subject is taught by latest_period. |
| `teacher_room_change_cost` | soft | none | Times a teacher moves to another room between two lessons in consecutive periods of a day. One unit of cost is one move; 0 means no teacher changes rooms between back-to-back lessons. |
| `teacher_max_days_cost` | hard | `teachers`, `value` | Days with at least one lesson beyond value for each listed teacher (teacher ids; empty = every teacher), for part-time staff. One unit of cost is one day too many; 0 means every listed teacher comes in on at most value days. |
| `class_last_period_cost` | hard | `classes`, `last_period` | Lessons of the listed class groups (class ids; empty = every class) placed after last_period, such as younger grades that finish early. One unit of cost is one such lesson; 0 means every listed class is done by last_period. |
| `teacher_daily_load_balance_cost` | soft | none | Per teacher, the gap between their fullest and their lightest teaching day (days without lessons left out), so that no day is overloaded. One unit of cost is one period; 0 means every teacher teaches as many periods on each of their days. |
| `class_daily_periods_cost` | soft | `classes`, `min_per_day`, `max_per_day` | For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, the periods with a lesson above max_per_day (None = no cap) plus the periods short of min_per_day. One unit of cost is one period; 0 means every listed class has between min_per_day and max_per_day periods on each of its days. |
| `teacher_min_daily_periods_cost` | soft | `teachers`, `min_periods` | For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, the periods short of min_periods, so that nobody comes in for a single lesson. One unit of cost is one missing period; 0 means every listed teacher teaches at least min_periods periods on each of their days. |
| `class_late_start_cost` | soft | `classes`, `first_period`, `max_late_starts` | For each of the listed class groups (class ids; empty = every class), the days whose first lesson is after first_period, beyond max_late_starts a week. One unit of cost is one late start too many; 0 means every listed class starts by first_period on all but max_late_starts of its days. |
| `teacher_interval_max_days_cost` | hard | `teachers`, `first_period`, `last_period`, `max_days` | For each of the listed teachers (teacher ids; empty = every teacher), the days with a lesson in the periods first_period to last_period (None = the end of the day) beyond max_days, such as at most two afternoons a week. One unit of cost is one day too many; 0 means every listed teacher teaches in that range on at most max_days days. |
| `class_interval_max_days_cost` | hard | `classes`, `first_period`, `last_period`, `max_days` | For each of the listed class groups (class ids; empty = every class), the days with a lesson in the periods first_period to last_period (None = the end of the day) beyond max_days, such as a seventh period on one day only. One unit of cost is one day too many; 0 means every listed class has lessons in that range on at most max_days days. |
| `teacher_max_span_cost` | soft | `teachers`, `max_span` | For each of the listed teachers (teacher ids; empty = every teacher) and each day, the periods from the first lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one period; 0 means no listed teacher's day stretches over more than max_span periods. |
| `class_max_span_cost` | soft | `classes`, `max_span` | For each of the listed class groups (class ids; empty = every class) and each day, the periods from the first lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one period; 0 means no listed class's day stretches over more than max_span periods. |
| `teacher_max_gaps_cost` | soft | `teachers`, `max_per_day`, `max_per_week` | For each of the listed teachers (teacher ids; empty = every teacher), the idle periods between lessons of a day beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no weekly allowance). One unit of cost is one idle period too many; 0 means every listed teacher stays within both allowances. |
| `class_max_gaps_cost` | soft | `classes`, `max_per_day`, `max_per_week` | For each of the listed class groups (class ids; empty = every class), the idle periods between lessons of a day beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no weekly allowance). One unit of cost is one idle period too many; 0 means every listed class stays within both allowances. |
| `teacher_lunch_break_cost` | hard | `teachers`, `first_period`, `last_period`, `min_free` | For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, 1 when fewer than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day without a lunch break; 0 means every listed teacher has min_free free periods in the window on each of their days. |
| `class_lunch_break_cost` | hard | `classes`, `first_period`, `last_period`, `min_free` | For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, 1 when fewer than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day without a lunch break; 0 means every listed class has min_free free periods in the window on each of its days. |
| `teacher_gap_length_cost` | soft | `teachers`, `max_length` | For each of the listed teachers (teacher ids; empty = every teacher) and each stretch of idle periods between two lessons of a day, the periods beyond max_length. One unit of cost is one period; 0 means no listed teacher waits more than max_length periods in a row between lessons. |
| `teacher_split_days_cost` | soft | `teachers` | For each of the listed teachers (teacher ids; empty = every teacher), the days without a lesson between their first and their last teaching day of the week, so that a part-time teacher's days come in a row. One unit of cost is one such day; 0 means every listed teacher's teaching days are consecutive. |
| `teacher_period_balance_cost` | soft | `teachers`, `period` | The gap, among the listed teachers (teacher ids; empty = every teacher), between the teacher with the most days teaching in period and the one with the fewest, such as an even share of first periods. One unit of cost is one day; 0 means every listed teacher teaches in that period on as many days. |
| `course_min_days_between_cost` | soft | `min_days`, `wrap` | For every course, the pairs of days with a lesson that are fewer than min_days apart (2 = not on consecutive days); with wrap, the last and the first day of the week count as neighbours. One unit of cost is one such pair of days; 0 means every course's days are at least min_days apart. |
| `course_same_period_cost` | soft | none | For every course, the lessons (block lessons left out) that are not in the period the course uses most often across the week. One unit of cost is one such lesson; 0 means every course always meets in the same period. |
| `course_period_variety_cost` | soft | none | For every course and every period, the days it meets in that period beyond the first (block lessons left out), so that a subject is not always in the same period. One unit of cost is one repeat; 0 means no course meets in the same period on two days. |
| `unintended_double_cost` | soft | none | For every course, the pairs of its lessons in consecutive periods of a day that are not part of a block. One unit of cost is one such pair; 0 means a course meets twice in a row only where a block asks for it. |
| `course_pair_relation_cost` | hard | `pairs`, `relation` | For every listed pair of courses (course ids), the days that break relation: not_overlapping counts the periods both meet in; same_day the days only one of them meets; different_day the days both meet; adjacent the days both meet without a lesson of one right next to a lesson of the other; consecutive the days both meet without a lesson of the second right after one of the first; ordered the days a lesson of the first comes after the first lesson of the second. A course id the timetable does not hold names nothing. 0 means every pair keeps the relation. |
| `subject_daily_load_cost` | soft | `subjects`, `classes`, `max_per_day`, `max_consecutive` | For each of the listed class groups (class ids; empty = every class) and each day, the periods of the listed subjects (subject ids; empty = every subject) above max_per_day (None = no cap), plus the periods beyond max_consecutive in each unbroken run of them (None = no cap). One unit of cost is one period; 0 means no class has more of those subjects on a day, or in a row, than allowed. |
| `subject_succession_cost` | soft | `first_subjects`, `then_subjects`, `min_gap` | For every class and day, the pairs of a lesson of first_subjects and a later lesson of then_subjects (subject ids) with fewer than min_gap periods from the one to the other (1 = not in the very next period), such as mathematics right after physical education. One unit of cost is one such pair; 0 means no listed subject follows the other that closely. With either list empty the cost is 0. |
| `standby_teacher_cost` | soft | `teachers`, `min_free` | For every period of the week, how many of the listed teachers (teacher ids; empty = every teacher) without a lesson then fall short of min_free, so that someone can stand in for an absent colleague. One unit of cost is one missing free teacher in one period; 0 means min_free listed teachers are free in every period. |
| `class_teacher_daily_cost` | soft | `pairs` | For every listed pair of a class and a teacher (class id, teacher id), the days the class has lessons but none with that teacher (several pairs of one class: none with any of them). One unit of cost is one such day; 0 means every listed class meets its homeroom teacher on each of its days. |
| `block_across_break_cost` | hard | `after_periods` | For every course and day, the breaks listed in after_periods (a break falls right after each of those periods, such as lunch after period 4) with a block lesson of the course in the period before and in the period after. One unit of cost is one block split by a break; 0 means no block runs across a listed break. |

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
(weights in `Solver::Config`). `SmartClassSwapMove`, `ReassignMove` and `UnassignMove` live in `optimaru/school_timetabling/cpp/st/move/custom/` and are registered in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp` — add a new move as another file there. All three only give lessons new slots, so they are an `optimaru::BatchMove<Timetable>`: `propose()` lists the changes, `candidates()` says how many proposals a step compares, and the engine prices them before anything is written. A move that does more is a
`optimaru::MoveOperator<…>`. Either is registered with `engine.add_move_operator(...)` next
to the engine construction in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp`; a ruin for LNS is a
`RuinOperator` registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** `difficulty` is already set in `optimaru/school_timetabling/cpp/st/canonical_solver.cpp`. Set
`engineConfig.construction.difficulty` for First Fit
Decreasing ordering, or pre-assign part of the solution in the domain
solver's `solve` before the engine runs — the engine only fills what is still unassigned.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, turned on by default and measured.

## Benchmark

[`benchmarks/school-timetabling`](../../../benchmarks/school-timetabling) compares this use case with
OR-Tools CP-SAT on the same instances, rescored by the same evaluator.
