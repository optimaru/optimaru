# optimaru.flight_crew_scheduling (Python)

The Python package wrapping, with pybind11, the C++ implementation (`optimaru/flight_crew_scheduling/cpp`) of the
flight-crew-scheduling use case. Solves the assignment-shaped problem of picking a crew member for every
crew seat of a flight with late-acceptance local search + ALNS.

## Install and test

```bash
OPTIMARU_USE_CASES=flight_crew_scheduling uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/flight_crew_scheduling
```

## Usage

The high-level API is the single `solve`. It takes a pydantic model (or a dict of the same
shape) and returns the solved model:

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

- Times are UTC: a naive `datetime` is read as UTC, and a tz-aware one is converted to
  UTC. Unavailable days (`unavailable_days`) are a list of `date`.
- Seats with `pinned=True` keep their assignment (counted in the score, never moved).
- There is also a low-level path that builds engine objects (`fc.FlightCrewSchedule`,
  index references) directly and uses `fc.Solver`/`fc.calculate_score` — it needs no
  pydantic. For types/fields see `optimaru/flight_crew_scheduling/_core.pyi`.
- Every employee and every flight assignment has an id of its own: a repeated one raises
  `ValueError`, in the model and on every score and solve of a compiled schedule.
- Fine-grained settings go through `models.SolveConfig` (serializable) or `fc.SolverConfig`:
  `fc.solve(problem, config=SolveConfig(time_limit_seconds=10, parallel_solver_count=4))`.

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.FlightCrewScheduleRequest`: the problem model as
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, and `solver_parameters` for further `SolverConfig` settings by group, such as
`{"perturbation": {"min_ruin_fraction": 0.05}}`). It
returns the solved `FlightCrewScheduleModel`, as `solve(model, ...)` does, and leaves the request
unchanged. `constraints=` is the selection `solve` takes.

```python
from optimaru.flight_crew_scheduling import solve_request
from optimaru.flight_crew_scheduling.models import FlightCrewScheduleRequest

request = FlightCrewScheduleRequest.model_validate_json(text)  # or FlightCrewScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per employee (0 = no violation) |
|---|---|---|---|---|
| `required_skill_cost` | `RequiredSkillCost` | hard | 100 | assignments without the seat's skill (a seat with `required_skill=""`, the default, needs none) |
| `flight_conflict_cost` | `FlightConflictCost` | hard | 10 | time-overlapping assignment pairs |
| `transfer_between_two_flights_cost` | `TransferBetweenTwoFlightsCost` | hard | 1 | consecutive assignment pairs whose airports do not connect |
| `employee_unavailability_cost` | `EmployeeUnavailabilityCost` | hard | 10 | assignments on an unavailable day |
| `first_assignment_not_departing_from_home_cost` | `FirstAssignmentNotDepartingFromHomeCost` | soft | 1000 | earliest assignments not departing from home |
| `last_assignment_not_arriving_at_home_cost` | `LastAssignmentNotArrivingAtHomeCost` | soft | 1000 | latest assignments not arriving at home |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | reference assignments now with another crew member or none (see [Replanning](../README.md#replanning-with-minimal-disruption)) |

The score has a hard and a soft level (no medium level). `fc.constraint_info()`
reports this catalog (`ConstraintInfo(name, default_level, default_weight, level_flippable,
reward, default_enabled)`) straight from the C++ components; every constraint is flippable
between hard and soft (`level="medium"` raises `ValueError`: there is no medium level), none
is a reward, all six are on by default.

Pick, re-weight or flip constraints with the specs in `optimaru.flight_crew_scheduling.constraints`; each takes
`(weight=None, level=None, exponent=1.0)` (`None` = the C++ default) and the keyword-only
`offset=0.0` / `clip=True`, and a constraint may be picked several times, each pick with
its own knobs:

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

`fc.constraint_costs(schedule)` returns the raw per-employee costs of an engine
`FlightCrewSchedule` (`problem.to_core()` for a model) and
`optimaru.flight_crew_scheduling.constraints.score(costs, constraints)` rescores them in pure Python with the
engine's arithmetic.

## Parameters and their costs

Some fields affect the score only through specific constraints. If you set one of these
fields and omit all corresponding constraints, `solve_request` and `solve(model)` raise
`ValueError`. The message names the field and lists the constraints you can add. A
constraint with weight 0 still counts as present. Compiled problems skip this check.

Use `models.parameter_uses(model)` to list the fields set in a request. See
[Parameters and their costs](../README.md#parameters-and-their-costs) for the mapping.
