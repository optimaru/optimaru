# optimaru.school_timetabling (Python)

How to call the timetabling solver from Python. The model, its fields and the constraints are in the [guide](README.md), the JSON shapes in [json.md](json.md); what is the same in every use case is in [Use cases](../README.md).

There are two ways in: a request (`TimetableRequest`), or the problem as an engine object (`Timetable`). In the examples, `problem_dict` is a problem in the shape of [json.md](json.md#timetableproblem).

## Solve a request

```python
from optimaru.school_timetabling import solve_request, with_initial_solution
from optimaru.school_timetabling.models import TimetableRequest

request = TimetableRequest(model_input=problem_dict, time_limit_seconds=10.0)
result = solve_request(request)
print(result.status, result.penalties)
resumed = solve_request(with_initial_solution(request, result))  # never worse than where it started
```

- Besides the [shared fields](../../solving.md), a `TimetableRequest` has `mode` (`"canonical"`, the default, or `"quickstart"`), `weights` (soft weights by constraint name) and `initial_solution`.
- `solve(TimetableProblemModel(...), time_limit_seconds=10)` does the same and returns the same `TimetableResultModel`.
- With an API key set, a request is solved on the [optimaru API](../../api.md). A `Timetable` is then refused with `TypeError`, because the API cannot solve in place.

## Read the result

| Field | Meaning |
|---|---|
| `status` | `FEASIBLE`: no hard rule is broken; `INFEASIBLE`: some still were at the end |
| `lessons` | one per course and period, with `slot` and `room_id` (null = the class's own room) |
| `penalties` | the raw count of every soft constraint, by name |
| `objective_value` | the counts times their weights, added up; lower is better |
| `notes` | what is wrong or missing: lessons without a slot or a room, a block that does not fit, periods left out on purpose |

`status` and `penalties` always use the default constraints, whatever you picked. `objective_value` uses the weights of your picks: a soft constraint you left out counts 0. It does not see `exponent`, `offset` and `clip`; `constraints.score(st.constraint_costs(table, picks), picks)` is the exact score of a list. A hard constraint that you made soft still makes the result `INFEASIBLE` when it is broken, except `unassigned_lessons_cost` ([Partial timetabling](README.md#partial-timetabling)).

## Solve an engine object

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

| Function | What it does |
|---|---|
| `convert_problem(problem)` | problem to `ConvertedProblem`; its `table` is the `Timetable` to solve |
| `request.to_core()` | the `Timetable` of a `TimetableRequest` in canonical mode, with its `initial_solution` on it |
| `solve(table, ...)` | solves in place and returns the table |
| `convert_solution(converted, constraints=None, weights=None)` | the result as a dict. Pass the `constraints=` or the weights you solved with |
| `inject_solution(converted, lessons)` | writes an earlier result onto the table, so that `solve` starts from it |
| `constraint_costs(table, constraints=None)` | the raw cost of every constraint |
| `calculate_score(table)` | the score, without solving |
| `constraint_info()`, `list_constraints()` | the constraints with their default levels and weights; the 17 names without `disruption_cost` |

A course becomes `periods_per_week` lessons with the ids `"C11-MATH#1"`, `"C11-MATH#2"`, ...; a parallel group uses its own name. `recommend_placements` and `explain_placements` name lessons by these ids. Two lessons with one id raise `ValueError`.

## Choose and weigh constraints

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

A `DecomposedCalculator` scores a table and explains the score:

```python
from optimaru import school_timetabling as st
from optimaru.school_timetabling.constraints import ClassConflictCost, TeacherConflictCost, TeacherGapCost

calc = st.DecomposedCalculator([ClassConflictCost(), TeacherConflictCost(), TeacherGapCost(weight=40)])
calc.add("teacher_max_periods_cost", level="soft", weight=5)  # demote it to a soft penalty
score = calc.score(converted.table)  # score a fixed assignment (stored in table.score)
print(calc.constraint_totals())  # weighted cost per constraint: {name, label, cost, level, is_hard}
```

- An empty list raises `ValueError`, and so does an unknown name.
- A constraint picked twice counts twice, each pick with its own settings. `constraint_costs()` names the second one `teacher_gap_cost#2`.
- `[TeacherGapCost(), TeacherGapCost(level="hard", offset=2)]` charges every gap on soft and the gaps beyond two on hard.
- A field that acts only through a cost (`preferred_free_days`, `avoided_periods`, ...) is refused with `ValueError` when the `constraints=` of a request leave that cost out: [Parameters and their costs](../../input-fields.md). Engine objects are not checked.

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## Solver settings

`st.SolverConfig` holds every setting of the engine; `models.SolveConfig(...).to_core()` builds one from JSON. Pass it as `config=`; the keywords of `solve` win over it.

```python
config = st.SolverConfig()
config.stop.step_limit = 100_000             # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
config.cost.weights.teacher_gap_cost = 40    # the soft weights of a solve without constraints=
converted = st.convert_problem(problem_dict)
st.solve(converted.table, config=config)
result = st.convert_solution(converted, weights=config.cost.weights)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. A weight is any number from 0. The [guide](README.md#how-it-searches) lists the settings of this use case.

## Quickstart model

`st.quickstart` has classes, `solve`, `convert_problem`, `inject_solution` and `convert_solution` of its own for the [approximate model](README.md#quickstart-mode). Its seven terms are `room_conflict_cost`, `teacher_conflict_cost`, `class_conflict_cost` and `teacher_unavailability_cost` (hard), `teacher_room_change_cost` and `class_subject_repeat_cost` (soft), and `teacher_time_efficiency_cost` (soft, a reward).
