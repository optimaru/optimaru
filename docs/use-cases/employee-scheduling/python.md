# optimaru.employee_scheduling (Python)

How to call the shift solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

There are two ways in: engine objects (`EmployeeSchedule`), or a request in JSON (`ScheduleRequest`).

## Solve a schedule

```python
from optimaru import employee_scheduling as es

first = es.Employee("Worker 01", {"Skill A"})
second = es.Employee("Worker 02", {"Skill B"}, undesired_dates={1})  # would rather not work day 1

shifts = [
    es.Shift("Shift 1", es.minutes(0, 9), es.minutes(0, 17), required_skill="Skill A"),
    es.Shift("Shift 2", es.minutes(1, 9), es.minutes(1, 12), required_skill="Skill B"),
]

schedule = es.EmployeeSchedule([first, second], shifts)
es.solve(schedule, time_limit_seconds=1.0, random_seed=42)   # solves in place and returns the schedule

for shift, who in zip(schedule.shifts, schedule.assignment()):
    print(shift.id, "→", schedule.employees[who].name)   # Shift 1 → Worker 01, Shift 2 → Worker 02
print(schedule.score)                    # 0hard/-180soft; 0hard means no must-constraint is broken
```

`solve` changes an `EmployeeSchedule` in place and returns it.

| Function | What it gives |
|---|---|
| `calculate_score(schedule)` | the score of an assignment with the eight defaults, without solving |
| `constraint_costs(schedule, constraints=None)` | the raw cost of every constraint, per employee |
| `constraint_info()`, `list_constraints()` | every constraint with its default level and weight, the eight defaults first; the names without `disruption_cost` |
| `recommend_placements(schedule, shift_id, top=5)`, `explain_placements(schedule)` | the best employees for one shift; what each assignment costs. Pinned shifts are skipped |
| `make_random_roster(...)`, `summary(schedule)`, `to_dataframe(schedule)` | a random problem; a text summary; a pandas table |

## Solve a request

```python
from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost
from optimaru.employee_scheduling.models import (
    ScheduleRequest, SchedulingInput, ShiftModel, WorkerModel, default_constraints, solve_request,
)

request = ScheduleRequest(
    time_limit_seconds=1,
    model_input=SchedulingInput(
        workers=[WorkerModel(id="Worker 01", skills=["Skill A"])],
        shifts=[ShiftModel(id="Shift 1", start=540, end=1020, required_skill="Skill A")],
        constraints=[*default_constraints(), MaxConsecutiveDaysCost(value=6, weight=2)],
    ),
)
solution = solve_request(request)
print(solution.schedule)                 # {"Worker 01": [ShiftAssignmentModel(...)]}
print(solution.model_dump_json())        # ready to send over the wire
```

`request` can come from JSON: `ScheduleRequest.model_validate_json(...)`. `solve(request.model_input, time_limit_seconds=1)` does the same as `solve_request`.

`solve_request` returns a `ScheduleSolution`:

| Field | Meaning |
|---|---|
| `schedule` | worker id to the shifts they work, by start time |
| `unassigned` | ids of the shifts nobody works |
| `score_hard`, `score_soft`, `feasible` | the score; feasible means hard is 0 |
| `constraint_totals` | the weighted cost of each constraint you picked: `name`, `label`, `cost`, `level`, `is_hard` |

- A request takes its seed as `random_seed` and its search settings in `settings`, by group: `{"custom_moves": {"employee_unassign": true}}`. [One way to solve](../README.md#one-way-to-solve) lists the other fields.
- A field that acts only through a cost (`desired_shifts`, `required_skill`, ...) is refused with `ValueError` when the constraints leave that cost out: [Parameters and their costs](../README.md#parameters-and-their-costs). `desired_shift_cost` is off by default, so `desired_shifts` needs it picked. Engine objects are not checked.
- `recommend_request(request, shift_id)` and `explain_request(request)` in `models` are the two placement functions in JSON values. They read the plan from each shift's `worker`.
- `disruption(request, solution, reference)` counts the shifts that changed worker since an earlier solution.
- With an API key set, a request is solved on the [optimaru API](../README.md#solving-on-the-optimaru-api). An `EmployeeSchedule` is then refused, because the API cannot solve in place.

## Choose and weigh constraints

```python
from optimaru.employee_scheduling import (
    AssignmentCost, DecomposedCalculator, DesiredDayCost, EmployeeUnavailabilityCost,
    MaxConsecutiveDaysCost, MaxOneShiftPerDayCost, MaxWeeklyMinutesCost, MinRestCost,
    RequiredSkillCost, ShiftCountGapCost, ShiftOverlapCost, Solver, SolverConfig,
    UnassignedShiftsCost, UndesiredDayCost, make_random_roster,
)

constraints = [
    RequiredSkillCost(),                       # must: right skill for the shift
    EmployeeUnavailabilityCost(),              # must: never on unavailable days
    ShiftOverlapCost(),                        # must: no two shifts at once
    MaxOneShiftPerDayCost(),                   # must: one shift per day
    MinRestCost(min_gap_minutes=12 * 60),      # must: 12h rest between shifts
    UnassignedShiftsCost(),                    # must: every shift gets someone
    MaxConsecutiveDaysCost(value=6),           # must: at most 6 workdays in a row
    MaxWeeklyMinutesCost(minutes=40 * 60),     # must: at most 40h per week
    UndesiredDayCost(weight=2.0),              # nice: avoid disliked days (2x weight)
    DesiredDayCost(),                          # nice: grant wished days
    ShiftCountGapCost(tolerance=1),            # nice: busiest vs least-busy at most 1 apart
    AssignmentCost(cost_per_hour=10.0),        # nice: keep wage cost down
]

config = SolverConfig()
config.stop.time_limit_seconds = 1.0
schedule = make_random_roster(days=5, shifts_per_day=4, employees=6, seed=1)
calc = DecomposedCalculator(constraints)
Solver(config).solve(schedule, calc)       # search AND final score use these constraints
```

`calc` explains the result:

```python
for total in calc.constraint_totals():
    print(total["name"], total["label"], total["cost"], total["level"])
```

- Usually a list is enough: `es.solve(schedule, constraints=[...])`. A `DecomposedCalculator` holds the state of one search, so with one `parallel_solver_count` is ignored.
- `DecomposedCalculator()` followed by `add("day_pattern_cost", pattern="Location A,OFF,Location B")` builds one by name.
- A constraint may be picked several times. `label` tells the picks apart in `constraint_totals()`; `constraint_costs()` names the second one `day_pattern_cost#2`.
- An empty list raises `ValueError`.
- Name the settings: `MaxConsecutiveDaysCost(value=5)`. The first positional arguments are the scope fields.

In JSON a constraint is its name and its settings: `{"name": "max_consecutive_days_cost", "value": 6, "level": "soft"}`. `SchedulingInput.constraints` takes these and the Python classes alike, also when you assign a new list. Unknown names and keys are refused.

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## Start from part of a solution

`with_initial_solution` ([guide](README.md#starting-from-an-existing-solution)) also takes the JSON of a solution, and it may be partial:

```python
from optimaru.employee_scheduling import with_initial_solution
from optimaru.employee_scheduling.demo import generate_demo_data
from optimaru.employee_scheduling.models import solve_request

request = generate_demo_data()
request.time_limit_seconds = 1.0
first = solve_request(request)

# Keep Worker 01's shifts and let the solve place everything else again.
partial = first.model_dump(mode="json")
partial["schedule"] = {"Worker 01": partial["schedule"]["Worker 01"]}
partial["unassigned"] = []
second = solve_request(with_initial_solution(request, partial))
print(second.score_hard, second.score_soft)
```

`time_limit_seconds=0` returns a complete start unchanged. A start that breaks a constraint is not an error.

## Solver settings

`es.SolverConfig` holds every setting of the engine. Pass it as `config=`; the keywords of `solve` win over it.

```python
from optimaru import employee_scheduling as es

config = es.SolverConfig()
config.stop.step_limit = 100_000                 # repeatable with a seed; 0 = no step limit
config.stop.unimproved_time_limit_seconds = 0.5  # stop after half a second without a better plan
config.run.random_seed = 42
config.custom_moves.employee_window_partners = 4
es.solve(es.make_random_roster(), config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. The [guide](README.md#how-it-searches) lists the settings of this use case. The weights in `config.moves` other than `change_weight` (0.75) and `swap_weight` (0.25) have no effect here.

## Demo data

`optimaru.employee_scheduling.demo.generate_demo_data(seed=7, workers=12, days=14)` builds a made-up request: half as many shifts as workers each day, with skills, days off and wishes. It adds four constraints to the defaults: every shift covered, at most 6 days in a row, at most 40 hours a week, and a Skill A holder at every location each day. It can be solved to hard 0.
