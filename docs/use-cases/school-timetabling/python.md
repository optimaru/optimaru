# optimaru.school_timetabling (Python)

The Python package wrapping the school-timetabling C++ core (`optimaru/school_timetabling/cpp`, built on
the engine in `core/optimaru/`) with pybind11. Its top-level classes (`Timetable`, `Lesson`,
`Solver`, `SolverConfig`, ...) are the canonical C++ domain (`st::canon`): `convert_problem`
moves API_SPEC.md's canonical `TimetableProblem` JSON into a `Timetable`, `solve` solves it
in place, and `convert_solution` returns the canonical `Timetable` JSON. `solve_request`
does all three for a pydantic request.

`st::canon` has **full parity** with the CP-SAT reference package
(`teacher_scheduling` in `../../../benchmarks/school-timetabling/cpsat`): it
implements every hard and soft constraint with `validate.py`'s semantics,
under **one name per constraint** in every layer (the C++ component, the spec,
`list_constraints()`, `constraint_info()`, `constraint_costs()`, the CP-SAT
plugin, the `Timetable.penalties` keys and the request's `weights` keys), and for the
same solution both backends report exactly the same hard-violation count and
weighted soft penalty — [`benchmarks/school-timetabling/cpsat/tests/test_engine_parity.py`](../../../benchmarks/school-timetabling/cpsat/tests/test_engine_parity.py) injects cpsat solutions
into the engine and gates on that parity.

## Install and test

```bash
OPTIMARU_USE_CASES=school_timetabling uv sync   # builds only this use case's C++ extension; pytest + pydantic
uv run pytest -q tests/school_timetabling
```

## Usage

```python
from optimaru import school_timetabling as st

converted = st.convert_problem(problem_dict)  # converted.table is the compiled problem, a st.Timetable
st.solve(converted.table, time_limit_seconds=10.0, random_seed=42)  # in place; also returns the table
print(converted.table.score)  # hard/soft of the engine
result = st.convert_solution(converted)  # the canonical Timetable JSON
print(result["status"])  # FEASIBLE (hard 0) | INFEASIBLE (hard violations left)
print(result["penalties"])  # raw soft counts, keyed by the soft constraint names (same keys as cpsat)
print(result["objective_value"])  # weighted penalty sum (same unit as cpsat)
for lesson in result["lessons"]:
    print(lesson["course_id"], lesson["slot"], lesson["room_id"])
```

`solve` takes the keywords every use case's `solve` takes: `time_limit_seconds`,
`random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`,
`on_new_best`, `config` (a `SolverConfig`, or `models.SolveConfig(...).to_core()`) and
`constraints` (below). `config.cost.weights` (a `st.ObjectiveWeights` keyed by the soft
constraint names; the model itself carries no weights) changes the soft weights of a
solve without `constraints=`; pass the same `weights=` to `convert_solution` so that `objective_value`
uses them. A table whose lessons already hold slots is a warm start: `inject_solution`
writes an earlier result (or another backend's) onto `converted.table`, and `solve` starts
from it. The pydantic models live in `optimaru.school_timetabling.models`.

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.TimetableRequest`: the problem as a
`models.TimetableProblemModel` (the same fields as the `TimetableProblem` dict) in
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, `solver_parameters`) and this use case's three more: `mode` (`"canonical"`, the
default, or `"quickstart"`, which solves the [quickstart model](#quickstart-mode-modequickstart)),
`weights` (the soft weights by constraint name for a solve without `constraints=`, canonical model only) and
`initial_solution` (an earlier `TimetableResultModel`, or any `{"lessons": [...]}` whose lessons
carry a `course_id` and a `slot`). It converts the problem, writes the starting solution onto it
(`inject_solution`), solves with `solve`, and returns a `models.TimetableResultModel`, the same
fields as the `convert_solution` dict; the request is not changed.
`with_initial_solution(request, result)` returns a copy of the request that starts from `result`,
as in the other use cases whose pydantic layer is a whole request.
`solve` takes the `models.TimetableProblemModel` as well as the compiled `Timetable`:
`solve(problem_model, time_limit_seconds=10)` is `solve_request` of the request those keywords
describe (canonical mode) and returns the same `TimetableResultModel`; `on_new_best` is refused
there (a request has no callback).
`disruption(request, solution, reference)` reports how far `solution` moved from `reference`
(see [Replanning](../README.md#replanning-with-minimal-disruption)). The solve's `DisruptionCost`
compares lesson by lesson, and a course's lessons take its slots in order, so start the solve from
the reference too (`with_initial_solution(request, reference)`): the lessons then line up, and a
course whose periods stay put costs nothing. The report compares course by course.

```python
from optimaru.school_timetabling import solve_request, with_initial_solution
from optimaru.school_timetabling.models import TimetableRequest

request = TimetableRequest(model_input=problem_dict, time_limit_seconds=10.0)
result = solve_request(request)
print(result.status, result.penalties)
resumed = solve_request(with_initial_solution(request, result))  # never worse than where it started
```

A starting solution's lessons are matched by course id. Periods it leaves out are placed by
construction, and one holding every period is the exact starting point. `fixed_slots` are
problem facts: they are kept, and a course's other slots must fit its free periods, so a complete
solution that moves a fixed lesson is refused. `room_id` is ignored, as it is recomputed. An
unknown course, a slot outside the calendar, a course given twice at one time, more slots than a
course has free periods or parallel sections at different times raise `ValueError`; a time a
course may not use is accepted and scores as a hard violation, so an INFEASIBLE result can be
resumed.

With an API key set (`optimaru.use_api`, `OPTIMARU_API_KEY`), `solve_request`, and `solve` with
the problem model, send the request to the optimaru API
(`POST /api/use-cases/school-timetabling/solve/jobs`) and return the `TimetableResultModel` they
read back; a `constraints=` selection travels beside it as its picks.
`solve(table)` solves a compiled problem in place, which the API cannot do: with a key set it is
refused with `TypeError`, naming `solve_request`.
See [Solving on the optimaru API](../README.md#solving-on-the-optimaru-api).

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `unassigned_lessons_cost` | `UnassignedLessonsCost` | hard | 1 | weekly periods without a slot (soft weight to use in partial timetabling: `UNASSIGNED_LESSONS_SOFT_WEIGHT` = 10000) |
| `class_conflict_cost` | `ClassConflictCost` | hard | 1 | pairs of one class's lessons in one period, C(n,2) per (class, period) |
| `teacher_conflict_cost` | `TeacherConflictCost` | hard | 1 | pairs of lessons in one period sharing a teacher, once per shared teacher; a parallel group whose sections share a teacher also clashes with itself |
| `disallowed_slot_cost` | `DisallowedSlotCost` | hard | 1 | lessons on a forbidden / unavailable time (engine-only; CP-SAT never creates such a variable) |
| `room_capacity_cost` | `RoomCapacityCost` | hard | 1 | per (special-room type, period): `max(0, demand - rooms)` |
| `course_max_periods_per_day_cost` | `CourseMaxPeriodsPerDayCost` | hard | 1 | per (course, day): lessons over `max_periods_per_day` |
| `block_adjacency_cost` | `BlockAdjacencyCost` | hard | 1 | missing same-day adjacencies of a block, plus one per member left out while the rest is placed |
| `teacher_max_periods_cost` | `TeacherMaxPeriodsCost` | hard | 1 | periods over `max_periods_per_day` per day plus over `max_periods_per_week` per week |
| `teacher_max_consecutive_periods_cost` | `TeacherMaxConsecutivePeriodsCost` | hard | 1 | per (teacher, day): periods of each run beyond `max_consecutive_periods` |
| `teacher_gap_cost` | `TeacherGapCost` | soft | 20 | idle periods inside a teacher's day |
| `teacher_workday_cost` | `TeacherWorkdayCost` | soft | 3 | (teacher, day) pairs with any lesson |
| `teacher_free_day_cost` | `TeacherFreeDayCost` | soft | 30 | worked requested free days (a lesson on a `preferred_free_days` day) |
| `class_gap_cost` | `ClassGapCost` | soft | 10 | idle periods inside a class's day |
| `avoided_period_cost` | `AvoidedPeriodCost` | soft | 5 | lessons in an `avoided_periods` period (once per member course of a parallel group) |
| `non_preferred_period_cost` | `NonPreferredPeriodCost` | soft | 1 | lessons outside a non-empty `preferred_periods` |
| `fixed_slots_cost` | `FixedSlotsCost` | hard, not flippable | 1 | lessons off their fixed slot — always 0: fixed lessons are pinned |
| `parallel_groups_cost` | `ParallelGroupsCost` | hard, not flippable | 1 | sections of a parallel group apart — always 0: a group is one merged lesson |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per (day, period): weekly periods the reference plan put there that are now at another time or unassigned (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

`st.constraint_info()` reports the same defaults (read off the C++
components' `kDefaultWeight` / `kDefaultLevel`), `st.constraint_costs(table)`
the raw costs of a `st.Timetable`, and
`optimaru.school_timetabling.constraints.score(costs, selection)` the engine score of any
selection, in pure Python.

The quickstart model (`mode="quickstart"`, `optimaru.school_timetabling.quickstart`) has no constraint registry; its
seven terms are named `room_conflict_cost`, `teacher_conflict_cost`,
`class_conflict_cost`, `teacher_unavailability_cost` (hard),
`teacher_room_change_cost`, `teacher_time_efficiency_cost` (a reward) and
`class_subject_repeat_cost` (soft) in its docs and in the benchmark's
`school_timetabling_cpsat/evaluate.py`.

## Plugin constraint assembly (`constraints=`)

A solve scores every constraint above at its default weight. `constraints=`
changes that: pick constraints per component, change their weights, move them
between hard and soft and drop some. Both score on the same components at the
same speed, and a seeded solve with `get_constraints()` ends on the timetable
of the default solve of the same length.

```python
from optimaru import school_timetabling as st
from optimaru.school_timetabling.constraints import TeacherGapCost, get_constraints
from optimaru.school_timetabling.models import TimetableRequest

print(st.list_constraints())  # the 17 constraint names, in catalog order

# Start from the defaults: teacher_gap_cost weight 20 -> 40, teacher_workday_cost dropped.
picks = [
    TeacherGapCost(weight=40) if spec.name == "teacher_gap_cost" else spec
    for spec in get_constraints()
    if spec.name != "teacher_workday_cost"
]
converted = st.convert_problem(problem_dict)
st.solve(converted.table, time_limit_seconds=10.0, constraints=picks)
result = st.convert_solution(converted, constraints=picks)  # objective_value at the picks' weights

# The same through a request:
result = st.solve_request(TimetableRequest(model_input=problem_dict, time_limit_seconds=10.0), constraints=picks)
# None = the defaults, a list replaces them; a constraint may be picked several times:
# the defaults plus the teacher gaps beyond 3, squared.
picks = [*get_constraints(), TeacherGapCost(weight=1, exponent=2, offset=3)]
```

The low-level `st.DecomposedCalculator` can score and explain directly:

```python
from optimaru import school_timetabling as st
from optimaru.school_timetabling.constraints import ClassConflictCost, TeacherConflictCost, TeacherGapCost

calc = st.DecomposedCalculator([ClassConflictCost(), TeacherConflictCost(), TeacherGapCost(weight=40)])
calc.add("teacher_max_periods_cost", level="soft", weight=5)  # demote it to a soft penalty
score = calc.score(converted.table)  # score a fixed assignment (stored in table.score)
print(calc.constraint_totals())  # weighted cost per constraint: {name, label, cost, level, is_hard}
```

Rules:

- Every spec and `add` take the five knobs: `weight` (None = the component
  default: 1 for hard, 20/3/30/10/5/1 for the soft ones — never
  `config.cost.weights` or a request's `weights`, which belong to a solve
  without `constraints=` and must stay at the defaults next to it),
  `level` (None keeps the default level, otherwise "hard" or "soft", or a
  `Level`; this use case has no medium level, so "medium" raises `ValueError`),
  `exponent` (sign-preserving power shaping) and the keyword-only `offset`
  (`0.0`) / `clip` (`True`): with an offset, `clip=True` counts only what lies
  beyond it (`max(0, c - offset) ** exponent`), `clip=False` shapes `c - offset`
  as it is (every slot of a per-slot constraint is charged). `clip=False` with
  an offset is refused on hard (the pick's level, or the default, the
  structural `fixed_slots_cost` / `parallel_groups_cost` included), because
  hard 0 must mean no violation: `ValueError: constraint 'teacher_conflict_cost':
  clip=False with a non-zero offset cannot be hard, because hard 0 must mean no
  violation; use clip=True (a threshold) or another level`. Bad names raise `ValueError`, a wrong knob type `TypeError`, in the
  same words on the Python and the C++ path. `fixed_slots_cost` /
  `parallel_groups_cost` refuse `level="soft"`.
- A name picked several times in the list is one instance per pick, each with
  its own knobs (`st.constraint_costs(table, picks)` keys the second
  `"<name>#2"`); `st.DecomposedCalculator.add` adds another instance too. Every pick also takes `offset` / `clip`; `offset=0` is the plain
  shaping. Each repeated pick carries its own level: `[TeacherGapCost(), TeacherGapCost(level="hard",
  offset=2)]` charges every gap on soft and the gaps beyond two on hard.
- The default assembly matches the full recompute **bit for bit** (gated by
  `tests/school_timetabling/test_constraints.py` and the C++ `st_canonical_plugin_test`).
- `penalties` in the result (`convert_solution`, `solve_request`) are always the canonical rescore (raw
  soft counts, independent of the assembly); `objective_value` uses the
  assembly's effective soft weights (a picked soft constraint its weight, the
  sum of the instances' weights for one picked several times, one left out 0;
  any non-negative number). Like the exponent, `offset` / `clip` shape the
  search score only; `constraints.score(st.constraint_costs(table, picks),
  picks)` is the selection's exact score. `status` follows the canonical hard
  rescore too, so an assembly that demotes a hard constraint to soft and ends
  violating it is INFEASIBLE.
- **`unassigned_lessons_cost` is the exception**: demoted to soft, unassigned
  lessons become a **result** instead of a violation (the same contract as
  cpsat's `UnassignedLessonsCost(level="soft")` = `solve_partial`). The search
  gains unassign moves, so "leave it out" becomes an option; unfilled periods
  are reported as `penalties["unassigned_lessons_cost"]`, and `status` comes
  from the hard constraints without that term.

  ```python
  # Leave unfillable periods unassigned instead of INFEASIBLE (partial timetabling).
  relaxed = st.UnassignedLessonsCost(level="soft", weight=st.UNASSIGNED_LESSONS_SOFT_WEIGHT)
  picks = [relaxed if spec.name == "unassigned_lessons_cost" else spec for spec in get_constraints()]
  st.solve(converted.table, constraints=picks)
  result = st.convert_solution(converted, constraints=picks)  # unassigned periods reported, not INFEASIBLE
  ```

  One unassigned period costs exactly that `weight`. `UNASSIGNED_LESSONS_SOFT_WEIGHT`
  (10000, C++ `UnassignedLessonsCost::kSoftWeight`) is the documented soft
  weight — above the sum of the other soft terms; `weight=None` would keep the
  component default 1, cheap enough to drop a lesson to save one gap. Do not
  use `stop_at_first_feasible` with this assembly: a solution that drops
  everything is hard 0 too and the search would stop there.

## Names and weights

- Every constraint has one public name, `<subject>_cost`, in every layer.
- `fixed_slots_cost` and `parallel_groups_cost` are real components (always 0,
  hard, not flippable), so `list_constraints()` holds 17 names.
- The C++ registry names are the struct names (`teacherGapCost`).
- The canonical model carries no weights; `weight=None` is the component
  default everywhere. `st.ObjectiveWeights` /
  `st.SolverConfig.cost.weights` / a request's `weights` / `models.ObjectiveWeightsModel`
  are keyed by the soft constraint names (`teacher_gap_cost`, ...) and take
  any finite number >= 0 (a bool, NaN, infinity or a negative weight raises,
  as for a constraint pick's weight). A soft constraint added to the catalog
  gets its `ObjectiveWeights` field when it is turned on by default
  ([extending.md](extending.md), step 5). Until then it solves with
  `constraints=` at its pick's weight and without at its component default,
  and a request's `weights` and `models.ObjectiveWeightsModel` refuse another
  value for it.
- `Timetable.penalties` keys are the soft constraint names; partial
  timetabling reports `unassigned_lessons_cost`.
- `st.constraint_costs(table)` is the per-constraint surface;
  `st.default_calculator()` takes no weights.

## Canonical conversion

- Each course becomes `periods_per_week` engine Lessons (id `"{course}#k"`).
- Every lesson has an id of its own: `recommend_placements` and
  `explain_placements` name a lesson by its id, so a `Timetable` with two
  lessons of one id is refused with `ValueError` by every solve and score, in
  both modes.
- A parallel group (`parallel_group`) folds into **one merged lesson** per
  weekly period: teacher union, summed special-room demand, class occupancy 1
  (the same as cpsat's `occupancy_key`). The sections running together
  (`parallel_groups_cost`) holds by the merge itself, and each member
  subject's preferred/avoided periods count separately through
  `preference_units`, so `avoided_period_cost` / `non_preferred_period_cost`
  match exactly too. The reverse conversion unfolds it into one canonical lesson per member
  course.
- `block_periods` >= 2 gives that many of the course's lessons a blockGroup,
  enforcing consecutive periods on one day (`block_adjacency_cost`, hard).
- `fixed_slots` -> pinned lessons (`fixed_slots_cost`: the engine never moves
  them); `forbidden_slots` + class/teacher `unavailable` -> a per-lesson
  allowed_slot table (`disallowed_slot_cost`, hard).
- A course with `fixed_slots` and a block: the conversion decides which fixed
  slots are pinned to the block's lessons, and the search keeps to it. A run of
  fixed slots as long as the block is the block, wherever it is in the week (the
  last run, if there are several). Without one they stay out of the block, as long
  as the other lessons can hold them and the block has a place left. Otherwise the
  block takes the window with the most fixed slots that the free lessons can
  complete. If the fixed slots leave no window at all, the result is INFEASIBLE and
  `notes` names the course.
- With team teaching every teacher goes into `teachers`, so clashes, caps and
  gaps are checked for each.
- `required_room_type` is a hard constraint (`room_capacity_cost`) that
  demand <= rooms per (type, time); concrete rooms are assigned afterwards by a greedy pass, as in
  cpsat — it always succeeds on a hard-0 solution.
- Per-teacher period caps (`teacher_max_periods_cost`,
  `teacher_max_consecutive_periods_cost`), `preferred_free_days`
  (`teacher_free_day_cost`) and the per-course daily cap
  (`course_max_periods_per_day_cost`) are passed through.

## Remaining limits

With full parity, what remains are properties of the search and the design, not of expressiveness:

- Local search **cannot prove** optimality or infeasibility: status is only
  FEASIBLE (hard 0) or INFEASIBLE (hard violations left at the time limit —
  not a proof), and `best_objective_bound` is always null (use the cpsat
  backend when you need a proof).
- Bitmask design limits: periods <= 16, weekday index < 8 (a larger calendar
  is rejected with ValueError).
- A solution with hard violations left (INFEASIBLE) may report unassigned lessons,
  missing special rooms or a course whose fixed slots leave no block in `notes`. On a
  hard-0 solution notes are always empty.

## Quickstart mode (`mode="quickstart"`)

The approximate 7-term quickstart domain (slotRoom composite encoding) lives in
`optimaru.school_timetabling.quickstart`: its own classes (`quickstart.Timetable`,
`quickstart.Solver`, `quickstart.SolverConfig`, ..., and the pydantic mirror
`quickstart.TimetableModel`), its own `quickstart.solve(table, ...)` with the same keywords
(it has no constraint selection), and the conversion (`quickstart.convert_problem` /
`inject_solution` / `convert_solution`). A request reaches it with `mode="quickstart"`. It cannot express
blocks, parallel sections, forbidden times, period caps, preferred periods and
the like, and its soft objective is replaced by the engine's built-in
constraints — every limit is stated in the response `notes`. See the
quickstart module docstring for details.

## Parameters and their costs

Some fields affect the score only through specific constraints. If you set one of these
fields and omit all corresponding constraints, the solver raises `ValueError` and lists
the field and the missing constraints. A constraint with weight 0 counts as present.

This check applies to `solve_request` and to `solve` with a problem model and explicit
`constraints=`. Without an explicit selection, the solver scores every cost. Compiled
problems skip this check. Use `models.parameter_uses(model)` to list the fields set in a
request. See [Parameters and their costs](../README.md#parameters-and-their-costs) for the mapping.
