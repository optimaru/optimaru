# School timetabling

Put every lesson of a school week into a period, so that no class or teacher is in two places at once, the special rooms are enough, and teachers and classes have few idle periods.

Derived from the Timefold Quickstarts `school-timetabling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import school_timetabling as st
from optimaru.school_timetabling.models import TimetableRequest

problem = {
    "calendar": {"periods_per_day": {"0": 4, "1": 4}},              # Monday and Tuesday, 4 periods each
    "subjects": [{"id": "MATH", "name": "Math"}, {"id": "PE", "name": "PE", "required_room_type": "gym"}],
    "teachers": [{"id": "T1", "name": "Teacher 1"}, {"id": "T2", "name": "Teacher 2"}],
    "class_groups": [{"id": "1A", "name": "Class 1A", "grade": 1}],
    "rooms": [{"id": "GYM", "name": "Gym", "room_type": "gym"}],
    "courses": [
        {"id": "1A-MATH", "class_group_id": "1A", "subject_id": "MATH", "teacher_ids": ["T1"], "periods_per_week": 2},
        {"id": "1A-PE", "class_group_id": "1A", "subject_id": "PE", "teacher_ids": ["T2"], "periods_per_week": 1},
    ],
}
request = TimetableRequest(model_input=problem, time_limit_seconds=1.0, random_seed=42)
timetable = st.solve_request(request)
print(timetable.status, timetable.objective_value)                   # FEASIBLE 9.0
for lesson in timetable.lessons:
    print(lesson.course_id, lesson.slot.day, lesson.slot.period, lesson.room_id)
```

The settings of a request are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API, and [json.md](json.md) the JSON of the problem and the result.

## Model

The solver decides one thing per weekly period of a course: its slot, a (day, period) of the calendar.

| Field | Meaning |
|---|---|
| calendar `periods_per_day` | how many periods each weekday has (0 = Monday); periods count from 1 |
| subject `required_room_type` | the special room it needs, such as a gym; none = the class's own room |
| subject `preferred_periods`, `avoided_periods` | periods of the day it likes or should not have |
| teacher `unavailable`, class `unavailable` | slots they cannot have |
| teacher `max_periods_per_day` (6), `max_periods_per_week` (no limit), `max_consecutive_periods` (4) | limits on a teacher's work |
| teacher `preferred_free_days` | weekdays the teacher would like free |
| room `room_type` | the special rooms only |
| course `class_group_id`, `subject_id`, `teacher_ids` | who is taught what, by whom; several teachers teach together |
| course `periods_per_week`, `max_periods_per_day` (1) | how often it meets |
| course `block_periods` (0) | from 2: that many of its periods come in a row, on one day |
| course `fixed_slots`, `forbidden_slots` | slots it must have, or may not have |
| course `parallel_group` | courses with the same name run at the same times: one class split into sections |

- **Fixed slots** are pinned: the search never moves them. A run of fixed slots as long as the block is the block. If the fixed slots leave no room for the block, the result is `INFEASIBLE` and `notes` names the course.
- **A parallel group** is one lesson for the solver, with all its teachers and rooms. Its courses must have the same class, `periods_per_week` and `block_periods`.
- **Rooms** are given out after the solve. The solver only makes sure that there are enough special rooms in every period.
- **Limits**: at most 16 periods a day, and weekdays 0 to 7.
- `ValueError` for: a repeated id, an unknown class, subject or teacher, a needed room type without a room, a fixed slot that is also forbidden or unavailable, more fixed slots than weekly periods.

## Constraints

All are on by default except `disruption_cost`:

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `unassigned_lessons_cost` | `UnassignedLessonsCost` | hard | 1 | weekly periods without a slot |
| `class_conflict_cost` | `ClassConflictCost` | hard | 1 | pairs of one class's lessons in one period, C(n,2) per (class, period) |
| `teacher_conflict_cost` | `TeacherConflictCost` | hard | 1 | pairs of lessons in one period sharing a teacher, once per shared teacher; a parallel group whose sections share a teacher also clashes with itself |
| `disallowed_slot_cost` | `DisallowedSlotCost` | hard | 1 | lessons on a forbidden / unavailable time |
| `room_capacity_cost` | `RoomCapacityCost` | hard | 1 | per (special-room type, period): `max(0, demand - rooms)` |
| `course_max_periods_per_day_cost` | `CourseMaxPeriodsPerDayCost` | hard | 1 | per (course, day): lessons over `max_periods_per_day`, or over the block when that is longer |
| `block_adjacency_cost` | `BlockAdjacencyCost` | hard | 1 | missing same-day adjacencies of a block, plus one per member left out while the rest is placed |
| `teacher_max_periods_cost` | `TeacherMaxPeriodsCost` | hard | 1 | periods over `max_periods_per_day` per day plus over `max_periods_per_week` per week |
| `teacher_max_consecutive_periods_cost` | `TeacherMaxConsecutivePeriodsCost` | hard | 1 | per (teacher, day): periods of each run beyond `max_consecutive_periods` |
| `teacher_gap_cost` | `TeacherGapCost` | soft | 20 | idle periods inside a teacher's day |
| `teacher_workday_cost` | `TeacherWorkdayCost` | soft | 3 | (teacher, day) pairs with any lesson |
| `teacher_free_day_cost` | `TeacherFreeDayCost` | soft | 30 | worked requested free days (a lesson on a `preferred_free_days` day) |
| `class_gap_cost` | `ClassGapCost` | soft | 10 | idle periods inside a class's day |
| `avoided_period_cost` | `AvoidedPeriodCost` | soft | 5 | lessons in an `avoided_periods` period (once per member course of a parallel group) |
| `non_preferred_period_cost` | `NonPreferredPeriodCost` | soft | 1 | lessons outside a non-empty `preferred_periods` |
| `fixed_slots_cost` | `FixedSlotsCost` | hard, not flippable | 1 | lessons off their fixed slot (always 0: fixed lessons are pinned) |
| `parallel_groups_cost` | `ParallelGroupsCost` | hard, not flippable | 1 | sections of a parallel group apart (always 0: a group is one merged lesson) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per (day, period): weekly periods the reference plan put there that are now at another time or unassigned (see [Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- **Levels**: hard and soft; there is no medium level. The two constraints marked "not flippable" stay hard.
- **Soft weights without a list**: `weights={"teacher_gap_cost": 40}` in a request changes soft weights. With `constraints=`, set the weight on each pick; giving both raises `ValueError`.

```python
from optimaru.school_timetabling.constraints import TeacherGapCost, get_constraints

picks = [*get_constraints(), TeacherGapCost(weight=1, exponent=2, offset=3)]   # + (gaps beyond 3) squared
timetable = st.solve_request(request, constraints=picks)
```

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md).

### Partial timetabling

When there are more lessons than slots, make `unassigned_lessons_cost` soft. The solver may then leave periods out:

```python
relaxed = st.UnassignedLessonsCost(level="soft", weight=st.UNASSIGNED_LESSONS_SOFT_WEIGHT)
picks = [relaxed if spec.name == "unassigned_lessons_cost" else spec for spec in get_constraints()]
timetable = st.solve_request(request, constraints=picks)
print(timetable.status, timetable.penalties["unassigned_lessons_cost"])   # FEASIBLE 0
```

- `penalties["unassigned_lessons_cost"]` counts the periods left out. They no longer make the result `INFEASIBLE`.
- Give the weight. `UNASSIGNED_LESSONS_SOFT_WEIGHT` is 10,000, above the sum of the other soft terms. With `weight=None` it is 1, and the solver may drop a lesson to save one gap.
- Do not use `stop_at_first_feasible` here: an empty timetable also has hard 0.

## Enterprise constraints

These 30 constraints belong to the optimaru Enterprise edition. `enterprise_constraints()` in `optimaru.school_timetabling.constraints` lists them. You can name them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. They take the same five knobs as every constraint. Teachers, classes, subjects and courses in their parameters are the problem's ids, and periods count from 1. See [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `block_across_break_cost` | hard | `after_periods` | For every course and day, the breaks listed in after_periods (a break falls right after each of those periods, such as lunch after period 4) with a block lesson of the course in the period before and in the period after. One unit of cost is one block split by a break; 0 means no block runs across a listed break. |
| `class_daily_periods_cost` | soft | `classes`, `min_per_day`, `max_per_day` | For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, the periods with a lesson above max_per_day (None = no cap) plus the periods short of min_per_day. One unit of cost is one period; 0 means every listed class has between min_per_day and max_per_day periods on each of its days. |
| `class_interval_max_days_cost` | hard | `classes`, `first_period`, `last_period`, `max_days` | For each of the listed class groups (class ids; empty = every class), the days with a lesson in the periods first_period to last_period (None = the end of the day) beyond max_days, such as a seventh period on one day only. One unit of cost is one day too many; 0 means every listed class has lessons in that range on at most max_days days. |
| `class_last_period_cost` | hard | `classes`, `last_period` | Lessons of the listed class groups (class ids; empty = every class) placed after last_period, such as younger grades that finish early. One unit of cost is one such lesson; 0 means every listed class is done by last_period. |
| `class_late_start_cost` | soft | `classes`, `first_period`, `max_late_starts` | For each of the listed class groups (class ids; empty = every class), the days whose first lesson is after first_period, beyond max_late_starts a week. One unit of cost is one late start too many; 0 means every listed class starts by first_period on all but max_late_starts of its days. |
| `class_lunch_break_cost` | hard | `classes`, `first_period`, `last_period`, `min_free` | For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, 1 when fewer than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day without a lunch break; 0 means every listed class has min_free free periods in the window on each of its days. |
| `class_max_gaps_cost` | soft | `classes`, `max_per_day`, `max_per_week` | For each of the listed class groups (class ids; empty = every class), the idle periods between lessons of a day beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no weekly allowance). One unit of cost is one idle period too many; 0 means every listed class stays within both allowances. |
| `class_max_span_cost` | soft | `classes`, `max_span` | For each of the listed class groups (class ids; empty = every class) and each day, the periods from the first lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one period; 0 means no listed class's day stretches over more than max_span periods. |
| `class_teacher_daily_cost` | soft | `pairs` | For every listed pair of a class and a teacher (class id, teacher id), the days the class has lessons but none with that teacher (several pairs of one class: none with any of them). One unit of cost is one such day; 0 means every listed class meets its homeroom teacher on each of its days. |
| `course_day_spread_cost` | soft | none | For every course, how many days short its lessons fall of the most they could spread over (one day per lesson, up to the days of the week), so that a subject is met regularly rather than in a block. One unit of cost is one missing day; 0 means every course is spread as widely as it can be. |
| `course_min_days_between_cost` | soft | `min_days`, `wrap` | For every course, the pairs of days with a lesson that are fewer than min_days apart (2 = not on consecutive days); with wrap, the last and the first day of the week count as neighbours. One unit of cost is one such pair of days; 0 means every course's days are at least min_days apart. |
| `course_pair_relation_cost` | hard | `pairs`, `relation` | For every listed pair of courses (course ids), the days that break relation: not_overlapping counts the periods both meet in; same_day the days only one of them meets; different_day the days both meet; adjacent the days both meet without a lesson of one right next to a lesson of the other; consecutive the days both meet without a lesson of the second right after one of the first; ordered the days a lesson of the first comes after the first lesson of the second. A course id the timetable does not hold names nothing. 0 means every pair keeps the relation. |
| `course_period_variety_cost` | soft | none | For every course and every period, the days it meets in that period beyond the first (block lessons left out), so that a subject is not always in the same period. One unit of cost is one repeat; 0 means no course meets in the same period on two days. |
| `course_same_period_cost` | soft | none | For every course, the lessons (block lessons left out) that are not in the period the course uses most often across the week. One unit of cost is one such lesson; 0 means every course always meets in the same period. |
| `late_subject_cost` | soft | `subjects`, `latest_period` | Lessons of the listed subjects (subject ids) placed after latest_period of the day, so that demanding subjects such as mathematics come while students are fresh. One unit of cost is one such lesson; 0 means every listed subject is taught by latest_period. |
| `standby_teacher_cost` | soft | `teachers`, `min_free` | For every period of the week, how many of the listed teachers (teacher ids; empty = every teacher) without a lesson then fall short of min_free, so that someone can stand in for an absent colleague. One unit of cost is one missing free teacher in one period; 0 means min_free listed teachers are free in every period. |
| `subject_daily_load_cost` | soft | `subjects`, `classes`, `max_per_day`, `max_consecutive` | For each of the listed class groups (class ids; empty = every class) and each day, the periods of the listed subjects (subject ids; empty = every subject) above max_per_day (None = no cap), plus the periods beyond max_consecutive in each unbroken run of them (None = no cap). One unit of cost is one period; 0 means no class has more of those subjects on a day, or in a row, than allowed. |
| `subject_succession_cost` | soft | `first_subjects`, `then_subjects`, `min_gap` | For every class and day, the pairs of a lesson of first_subjects and a later lesson of then_subjects (subject ids) with fewer than min_gap periods from the one to the other (1 = not in the very next period), such as mathematics right after physical education. One unit of cost is one such pair; 0 means no listed subject follows the other that closely. With either list empty the cost is 0. |
| `teacher_daily_load_balance_cost` | soft | none | Per teacher, the gap between their fullest and their lightest teaching day (days without lessons left out), so that no day is overloaded. One unit of cost is one period; 0 means every teacher teaches as many periods on each of their days. |
| `teacher_gap_length_cost` | soft | `teachers`, `max_length` | For each of the listed teachers (teacher ids; empty = every teacher) and each stretch of idle periods between two lessons of a day, the periods beyond max_length. One unit of cost is one period; 0 means no listed teacher waits more than max_length periods in a row between lessons. |
| `teacher_interval_max_days_cost` | hard | `teachers`, `first_period`, `last_period`, `max_days` | For each of the listed teachers (teacher ids; empty = every teacher), the days with a lesson in the periods first_period to last_period (None = the end of the day) beyond max_days, such as at most two afternoons a week. One unit of cost is one day too many; 0 means every listed teacher teaches in that range on at most max_days days. |
| `teacher_lunch_break_cost` | hard | `teachers`, `first_period`, `last_period`, `min_free` | For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, 1 when fewer than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day without a lunch break; 0 means every listed teacher has min_free free periods in the window on each of their days. |
| `teacher_max_days_cost` | hard | `teachers`, `value` | Days with at least one lesson beyond value for each listed teacher (teacher ids; empty = every teacher), for part-time staff. One unit of cost is one day too many; 0 means every listed teacher comes in on at most value days. |
| `teacher_max_gaps_cost` | soft | `teachers`, `max_per_day`, `max_per_week` | For each of the listed teachers (teacher ids; empty = every teacher), the idle periods between lessons of a day beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no weekly allowance). One unit of cost is one idle period too many; 0 means every listed teacher stays within both allowances. |
| `teacher_max_span_cost` | soft | `teachers`, `max_span` | For each of the listed teachers (teacher ids; empty = every teacher) and each day, the periods from the first lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one period; 0 means no listed teacher's day stretches over more than max_span periods. |
| `teacher_min_daily_periods_cost` | soft | `teachers`, `min_periods` | For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, the periods short of min_periods, so that nobody comes in for a single lesson. One unit of cost is one missing period; 0 means every listed teacher teaches at least min_periods periods on each of their days. |
| `teacher_period_balance_cost` | soft | `teachers`, `period` | The gap, among the listed teachers (teacher ids; empty = every teacher), between the teacher with the most days teaching in period and the one with the fewest, such as an even share of first periods. One unit of cost is one day; 0 means every listed teacher teaches in that period on as many days. |
| `teacher_room_change_cost` | soft | none | Times a teacher moves to another room between two lessons in consecutive periods of a day. One unit of cost is one move; 0 means no teacher changes rooms between back-to-back lessons. |
| `teacher_split_days_cost` | soft | `teachers` | For each of the listed teachers (teacher ids; empty = every teacher), the days without a lesson between their first and their last teaching day of the week, so that a part-time teacher's days come in a row. One unit of cost is one such day; 0 means every listed teacher's teaching days are consecutive. |
| `unintended_double_cost` | soft | none | For every course, the pairs of its lessons in consecutive periods of a day that are not part of a block. One unit of cost is one such pair; 0 means a course meets twice in a row only where a block asks for it. |

## How it searches

- **Start**: lessons are placed one by one, the hardest first: blocks, lessons with many teachers or a special room, and lessons with few allowed slots.
- **Moves**: give a lesson another allowed slot, swap two lessons, and ruin and recreate. A smart swap tries several lessons of one class and takes the best. A [Kempe chain](../../adding-a-move.md#a-kempe-chain-move) lets two slots trade the lessons that share a class or a teacher.
- **Guided**: while a hard rule is broken, most moves start from a lesson behind it.
- **Partial timetabling** adds two moves: take a lesson out, and put one back.

| Setting | Default | What it does |
|---|---|---|
| `acceptance.late_acceptance_size` | 0 (automatic) | 4 per lesson, between 400 and 3200 |
| `selection.hot_lesson_probability` | 0.7 | how often a move starts from a lesson that breaks a hard rule |
| `selection.same_class_nearby_probability` | 0.5 | how often a swap partner is of the same class |
| `custom_moves.smart_class_swap`, `custom_moves.smart_class_swap_candidates` | `True`, 8 | the smart swap, and how many partners it tries |
| `custom_moves.kempe_chain` | `True` | the trade between two slots |
| `custom_moves.unassign`, `custom_moves.reassign` | `True` | take a lesson out, put one back: only with partial timetabling |
| `custom_moves.reassign_candidates` | 32 | how many slots the "put back" move tries |

The search cannot prove anything: `FEASIBLE` means that no hard rule is broken, `INFEASIBLE` that some still were at the end. `best_objective_bound` is always null.

## Starting from an existing solution

`with_initial_solution(request, solution)` returns a new request that starts from a result or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). A `{"lessons": [...]}` with a `course_id` and a `slot` per lesson is enough.

```python
better = st.solve_request(st.with_initial_solution(request, timetable))
print(better.status, better.objective_value)
```

- Lessons are matched by course id. Periods the solution leaves out are constructed. `room_id` is ignored.
- `ValueError` for: an unknown course, a slot outside the calendar, a course twice at one time, more slots than free periods (also when a fixed lesson was moved), and parallel sections at different times.
- A slot the course may not use is accepted and costs a hard violation, so an `INFEASIBLE` result can be continued.

To replan with few changes, start from the old timetable **and** pick `DisruptionCost(reference=timetable)`: [Replanning](../../solving.md#replanning-with-minimal-disruption). `st.disruption(request, better, timetable)` counts the periods that moved, by the `(day, period)` they left.

`recommend_placements` ranks the slots for one lesson, and `explain_placements` says what each placement costs: [Recommend and explain placements](../../explaining.md).

## Quickstart mode

`mode="quickstart"` in a request solves a smaller, approximate model, `optimaru.school_timetabling.quickstart`. It has seven fixed terms and no `constraints=` or `weights`. It does not know blocks, parallel groups, forbidden slots, class unavailability, limits on teachers, or preferred and avoided periods, and it checks only the first teacher of a course. `notes` says what it left out. Use the default, `mode="canonical"`, for a real timetable.

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/school_timetabling/cpp/st/`:

| File | What it holds |
|---|---|
| `model/canonical_domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is the slot) |
| `score/constraint/` | one component per constraint, also in `slot/`, `teacher/` and `global/`. The build makes the default set from the files (`scripts/catalog.py`) |
| `score/constraint/occupancy.hpp` | what classes, teachers and rooms are busy with, shared by the constraints |
| `score/calculation/canonical_score_calculator.cpp` | the full recompute: the default constraints, built from nothing |
| `move/custom/` | the moves of this use case, one per file ([Adding a move](../../adding-a-move.md)). The build registers each and gives it a switch in `custom_moves`. `kempe_chain_move.hpp` has who clashes with whom |
| `canonical_solver.cpp` | the engine setup and the order of the start (`construction.difficulty`) |
| `model/domain.hpp`, `solver.hpp`, `constraints.hpp` | the quickstart model |

`optimaru/school_timetabling/convert.py` turns the JSON problem into engine objects and back.

Build and test:

```sh
OPTIMARU_USE_CASES=school_timetabling uv sync && uv run pytest -q tests/school_timetabling
cmake -B build -DOPTIMARU_USE_CASES=school_timetabling && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Benchmark

[`benchmarks/school-timetabling`](../../../benchmarks/school-timetabling/README.md#results) compares this use case with OR-Tools CP-SAT on the same schools, scored by the same validator. In the latest run (2026-12-27, 30 s per solver, 20 schools of 3 to 60 classes) the engine was better on the 17 schools with 12 classes or more, CP-SAT on the 3 smaller ones. CP-SAT found no solution in time for one school.
