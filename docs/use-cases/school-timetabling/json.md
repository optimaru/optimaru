# School timetabling: the JSON of the problem and the result

These are the JSON shapes that `convert_problem`, `solve_request` and the CP-SAT benchmark model read and write. The pydantic models are `TimetableProblemModel` and `TimetableResultModel` in `optimaru.school_timetabling.models`, and `TimetableProblem` and `Timetable` in `benchmarks/school-timetabling/cpsat/school_timetabling_cpsat/model/domain/`.

The HTTP API (endpoints, request envelopes) is not described here.

## Common types

- **Weekday**: a whole number, `0` = Monday to `5` = Saturday. The engine also takes 6 and 7; the CP-SAT model does not.
- **TimeSlot**: `{"day": <Weekday>, "period": <whole number from 1>}`
- The order inside a list of slots, periods or weekdays has no meaning.

## TimetableProblem

```json
{
  "calendar": {"periods_per_day": {"0": 7, "1": 7, "2": 7, "3": 7, "4": 6}},
  "subjects": [
    {"id": "MATH", "name": "Math", "required_room_type": null,
     "preferred_periods": [1, 2, 3, 4], "avoided_periods": []},
    {"id": "SCI", "name": "Science", "required_room_type": "science lab",
     "preferred_periods": [], "avoided_periods": []},
    {"id": "PE", "name": "PE", "required_room_type": "gym",
     "preferred_periods": [], "avoided_periods": [1]}
  ],
  "teachers": [
    {"id": "T01", "name": "Kim (Math)", "subject_ids": ["MATH"],
     "unavailable": [{"day": 0, "period": 1}],
     "max_periods_per_week": 20, "max_periods_per_day": 6,
     "max_consecutive_periods": 4, "preferred_free_days": [4],
     "homeroom_class_id": "C11"}
  ],
  "class_groups": [
    {"id": "C11", "name": "Grade 1 Class 1", "grade": 1, "unavailable": []}
  ],
  "rooms": [
    {"id": "R_SCI1", "name": "Science lab 1", "room_type": "science lab"},
    {"id": "R_GYM", "name": "Gym", "room_type": "gym"}
  ],
  "courses": [
    {"id": "C11-MATH", "class_group_id": "C11", "subject_id": "MATH",
     "teacher_ids": ["T01"], "periods_per_week": 4, "block_periods": 0,
     "max_periods_per_day": 1, "fixed_slots": [], "forbidden_slots": [],
     "parallel_group": null}
  ]
}
```

Fields you may leave out, and their defaults:

| In | Field (default) |
|---|---|
| subject | `required_room_type` (null), `preferred_periods` ([] = no preference), `avoided_periods` ([]) |
| teacher | `subject_ids` ([]), `unavailable` ([]), `max_periods_per_week` (null = no limit), `max_periods_per_day` (6), `max_consecutive_periods` (4), `preferred_free_days` ([]), `homeroom_class_id` (null) |
| class group | `unavailable` ([]) |
| course | `block_periods` (0), `max_periods_per_day` (1), `fixed_slots` ([]), `forbidden_slots` ([]), `parallel_group` (null) |
| problem | `rooms` ([]) |

- **Ids** are unique within their list. A course without a `parallel_group` may not have the name of a group as its id. Otherwise `convert_problem` raises `ValueError`.
- **`teacher_ids`**: two or more teach together.
- **`parallel_group`**: courses with the same name run at the same times and count as one lesson of the class.
- **`block_periods`** from 2 joins that many periods into one block a week. `fixed_slots` that form such a run are the block.
- **`calendar`** is for the whole school. When grades have days of different length, give the longest day here and block the rest with the classes' `unavailable`.
- **`rooms`** lists the special rooms only.
- `name`, `grade` and `homeroom_class_id` are for people; the engine does not use them. It does not check `subject_ids` either; the CP-SAT model does.

## Timetable

```json
{
  "status": "FEASIBLE",
  "lessons": [
    {"course_id": "C11-MATH", "class_group_id": "C11", "subject_id": "MATH",
     "teacher_ids": ["T01"], "slot": {"day": 0, "period": 2}, "room_id": null}
  ],
  "objective_value": 42.0,
  "best_objective_bound": null,
  "wall_time_seconds": 9.7,
  "penalties": {"teacher_gap_cost": 1, "teacher_workday_cost": 4, "teacher_free_day_cost": 0,
                "class_gap_cost": 1, "avoided_period_cost": 0, "non_preferred_period_cost": 0},
  "notes": []
}
```

(`lessons` is shortened.)

- **`room_id`** is filled only for lessons that need a special room.
- **`penalties`** holds the raw count of each soft constraint, and `objective_value` the counts times the weights, added up. With partial timetabling, `penalties` also has `unassigned_lessons_cost`: the weekly periods left out.
- There is no field for a hard or a soft score.

| Field | The engine | The CP-SAT model |
|---|---|---|
| `status` | `FEASIBLE` (no hard violation) or `INFEASIBLE` (some left at the end; not a proof) | also `OPTIMAL`, `MODEL_INVALID`, `UNKNOWN`; `INFEASIBLE` is proven |
| `lessons` when `INFEASIBLE` | the best timetable found; `notes` says what is wrong | empty |
| `best_objective_bound` | always null | the proven bound |

Both have the same constraints under the same names, with the same weights. `benchmarks/school-timetabling/cpsat/tests/test_engine_parity.py` checks it.

## Weights (`ObjectiveWeights`)

The weights of the six soft constraints, by name. These are the defaults, which `optimaru.school_timetabling.constraint_info()` also reports. The problem itself carries no weights.

```json
{"teacher_gap_cost": 20, "teacher_workday_cost": 3, "teacher_free_day_cost": 30,
 "class_gap_cost": 10, "avoided_period_cost": 5, "non_preferred_period_cost": 1}
```
