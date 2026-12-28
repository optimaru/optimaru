# Recommend and explain placements

Two questions about a solution, solved or partial, answered without solving again:

```python
from optimaru import vehicle_routing as vrp

vrp.solve(plan)                                     # or any plan you hold
rows = vrp.recommend_placements(plan, "C7", top=3)  # where could visit C7 go?
rows[0]   # {"list": "V2", "positions": [4], "score": <Score ...>,
          #  "score_change": (0, 0, -312),
          #  "constraints": [{"name": "travel_time_cost", "label": "", "level": "soft",
          #                   "before": 8471, "after": 8783, "change": 312}]}
report = vrp.explain_placements(plan)               # what does each visit cost?
```

**`recommend_placements(solution, target, top=5, constraints=None)`** scores every place for one element, named by its id, and returns the best `top`, best first. Its own place is among them, at a change of zero. An unknown id raises `ValueError`.

**`explain_placements(solution, constraints=None)`** returns `{"score", "change", "placed", "unplaced", "skipped"}`:

| Key | What a row is |
| --- | --- |
| `"placed"` | the score with that element taken out (`"change": "unassign"`, routes and sequences) or moved to its best other value (`"change": "reassign"`, assignments; the value is `"alternative"`). The elements that cost most come first |
| `"unplaced"` | an unassigned element: its best place (`"best"`) and the constraints that get worse there (`"blocked_by"`, hard first), which is why it is unassigned |
| `"skipped"` | ids not analysed alone (pinned, or in a group), with the reason |

Every row has `"score"`, `"score_change"` (level by level, hard first) and `"constraints"`: each constraint whose total changes, with `"before"`, `"after"` and `"change"` (positive = worse).

- Both run on this machine and are never sent to the API. They leave the solution as it was, but edit it while they run: do not use the object from another thread meanwhile.
- On 200 visits and 16 vehicles a recommendation took 0.2 ms and explaining the plan 4 ms; on 1,000 visits and 83 vehicles, 2.9 ms and 38 ms (Apple M4 Max, one thread on an efficiency core, 0.14.0).

What is placed, and where, in each use case:

| Use case | What is placed (`target`) | Where (`"list"` / `"value"`) |
|---|---|---|
| assembly line balancing | task id | station index |
| bed allocation | stay id | bed id, or `None` (no bed); a stay with no bed is listed as unplaced |
| bin packing | item id | bin number |
| box sizing | parcel id | box id |
| conference scheduling | talk code | (timeslot id, room id) |
| container loading | item id | container id; a position in its loading order, which the decoder turns into the item's place, as in a solve |
| employee scheduling | shift id | employee name (a worker id in the request) |
| facility location | consumer id | facility id |
| flight crew scheduling | flight assignment id | employee id |
| food packaging | job id | line id; positions count after the line's pinned jobs; the unassigned jobs are the pool |
| knapsack | item id | `True` (selected) or `False`; an unselected item is listed as unplaced |
| maintenance scheduling | job id | (crew id, start date) |
| max-cut | vertex id | side, 0 or 1 |
| meeting scheduling | meeting assignment id | (time grain id, room id) |
| order picking | pick task id | trolley id |
| pickup and delivery | request id | vehicle id; `"positions"` holds the pickup's and the dropoff's, which go into one vehicle together, the pickup first, and are taken out together |
| project job scheduling | allocation id | (execution mode id, delay), each pair once; the decoder schedules from it, as in a solve |
| quadratic assignment | facility id | location id |
| school timetabling | lesson id | (day, period) |
| semiconductor scheduling | (refused) | its decision values are decode priorities, not places, and its score reads the assignments as given: both functions raise `NotImplementedError` |
| sports league scheduling | match id | round index |
| task assigning | task id | employee id; a task in no list is unassigned |
| tournament scheduling | team assignment id | team name |
| vehicle routing | visit id | vehicle id; the unassigned visits are the pool; reload stops are skipped |

- **Groups.** `recommend_placements` refuses a visit or a request that is in a group of several with `ValueError`, since the group moves together. A reload stop is refused too.
- **Pinned entities** are skipped by `explain_placements`. `recommend_placements` still answers for them: it says what each value would score, not what a solve may do.
- **What to pass.** A compiled problem works everywhere. Assembly line balancing, knapsack, max-cut, quadratic assignment and semiconductor scheduling also take their pydantic model. Pickup and delivery makes a compiled problem with `models.to_plan()`, order picking with `models.to_solution()`, school timetabling with `convert_problem(...).table`.

Vehicle routing and employee scheduling also answer on a request, in JSON values:

```python
from optimaru.vehicle_routing.models import recommend_request, explain_request, with_initial_solution

seeded = with_initial_solution(request, solution)
recommend_request(seeded, "C7", top=3)    # employee_scheduling: recommend_request(seeded, "Shift 3")
explain_request(seeded)
```
