# optimaru.flight_crew_scheduling (Python)

How to call the flight crew scheduling solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from datetime import datetime

from optimaru import flight_crew_scheduling as fc
from optimaru.flight_crew_scheduling.models import (
    AirportModel, EmployeeModel, FlightAssignmentModel,
    FlightCrewScheduleModel, FlightModel,
)

problem = FlightCrewScheduleModel(
    airports=[AirportModel(code="ICN"), AirportModel(code="NRT")],
    employees=[
        EmployeeModel(id="P1", home_airport="ICN", skills=["Pilot"]),
        EmployeeModel(id="C1", home_airport="ICN", skills=["Flight attendant"]),
    ],
    flights=[
        FlightModel(
            flight_number="OZ102",
            departure_airport="ICN",
            departure_utc_date_time=datetime(2026, 8, 10, 8, 0),
            arrival_airport="NRT",
            arrival_utc_date_time=datetime(2026, 8, 10, 10, 0),
        ),
    ],
    flight_assignments=[
        FlightAssignmentModel(id="A1", flight="OZ102", required_skill="Pilot"),
        FlightAssignmentModel(id="A2", flight="OZ102", required_skill="Flight attendant"),
    ],
)

result = fc.solve(problem, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_soft)
for a in result.flight_assignments:
    print(a.id, a.flight, a.employee)
```

- **hard** = `-(100 x missing skills + 10 x overlapping flights + broken transfers + 10 x unavailable days)` at the default weights. 0 means every hard constraint holds.
- **soft** = `-1000` for each first flight that does not leave from home and each last flight that does not land there.
- `solve` also takes the problem as a dict of the same shape, and returns a model.

## Choose and weigh constraints

```python
from optimaru.flight_crew_scheduling.constraints import (
    FlightConflictCost, LastAssignmentNotArrivingAtHomeCost, RequiredSkillCost, get_constraints,
)

fc.solve(problem, constraints=get_constraints())  # the defaults
fc.solve(problem, constraints=[RequiredSkillCost(weight=500), FlightConflictCost(level="soft"),
                               LastAssignmentNotArrivingAtHomeCost()])
fc.solve(problem, constraints=[*get_constraints(),  # + 10 x (conflicts beyond the first)^2
                               FlightConflictCost(weight=10, exponent=2, offset=1)])
```

```python
from optimaru.flight_crew_scheduling.constraints import score

fc.constraint_info()                                # every constraint with its default level and weight
raw = fc.constraint_costs(result.to_core())         # raw costs per employee; takes the engine object
score(raw)                                          # the score of those costs, without solving
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.

## Solver settings

`fc.SolverConfig` holds every setting of the engine. `models.SolveConfig` is the same as a pydantic model, for JSON:

```python
from optimaru.flight_crew_scheduling.models import SolveConfig

config = fc.SolverConfig()
config.stop.step_limit = 2_000_000      # repeatable with a seed; 0 = no step limit
fc.solve(problem, config=config)
fc.solve(problem, config=SolveConfig(time_limit_seconds=10, parallel_solver_count=4))
```

The default time limit is 30 seconds. It also ends a solve that has a step limit.

## The engine object

`to_core()` gives the compiled `fc.FlightCrewSchedule`, which `solve` solves in place. References there are indexes into its lists, times are minutes and dates are days since 1970-01-01 (UTC):

```python
schedule = problem.to_core()
fc.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(schedule.score)
FlightCrewScheduleModel.from_core(schedule)     # back to a model
```

You can also build it directly from `fc.Airport`, `fc.Employee`, `fc.Flight` and `fc.FlightAssignment`; [`_core.pyi`](../../../optimaru/flight_crew_scheduling/_core.pyi) lists their fields.

## JSON in, JSON out

```python
from optimaru.flight_crew_scheduling import solve_request
from optimaru.flight_crew_scheduling.models import FlightCrewScheduleRequest

request = FlightCrewScheduleRequest.model_validate_json(text)  # or FlightCrewScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request.

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.flight_crew_scheduling.constraints import DisruptionCost, get_constraints

again = fc.solve(problem, constraints=[*get_constraints(), DisruptionCost(reference=result, weight=100)])
fc.disruption(again, result)        # DisruptionReport(changed=..., by_unit={employee id: ...}, reordered=...)
```

## Parameters and their costs

A seat's `required_skill` and an employee's `unavailable_days` act only through a cost. Setting one while your `constraints=` leave that cost out raises `ValueError`: [Parameters and their costs](../README.md#parameters-and-their-costs).
