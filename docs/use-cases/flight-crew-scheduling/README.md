# Flight crew scheduling

Give every crew seat of every flight a crew member who has the skill, is available and can get from one flight to the next, and who starts and ends the schedule at home.

Derived from the Timefold Quickstarts `flight-crew-scheduling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)).

## Usage

```python
from datetime import datetime, timedelta

from optimaru import flight_crew_scheduling as fc
from optimaru.flight_crew_scheduling.models import (
    AirportModel, EmployeeModel, FlightAssignmentModel, FlightCrewScheduleModel, FlightModel,
)

out = datetime(2026, 1, 5, 8)
flights = [
    FlightModel(flight_number="OUT", departure_airport="ICN", departure_utc_date_time=out,
                arrival_airport="NRT", arrival_utc_date_time=out + timedelta(hours=2)),
    FlightModel(flight_number="BACK", departure_airport="NRT",
                departure_utc_date_time=out + timedelta(hours=5),
                arrival_airport="ICN", arrival_utc_date_time=out + timedelta(hours=7)),
]
problem = FlightCrewScheduleModel(
    airports=[AirportModel(code="ICN"), AirportModel(code="NRT")],
    employees=[EmployeeModel(id="P1", name="Pilot 1", home_airport="ICN", skills=["Pilot"])],
    flights=flights,
    flight_assignments=[
        FlightAssignmentModel(id=f"A{i}", flight=f.flight_number, index_in_flight=1, required_skill="Pilot")
        for i, f in enumerate(flights)
    ],
)
result = fc.solve(problem, time_limit_seconds=5.0, random_seed=42)   # also accepts a dict
print(result.score_hard, result.score_soft)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per seat (`flight_assignments`): `employee`, the id of a crew member.

| Field | Meaning |
|---|---|
| airport `code` | the airport's id; `name`, `latitude` and `longitude` are optional and score nothing |
| employee `home_airport` | the airport code the first flight should leave from and the last one arrive at |
| employee `skills`, `unavailable_days` ([]) | what the crew member can do, and the dates they cannot fly |
| flight `departure_airport`, `arrival_airport` | airport codes |
| flight `departure_utc_date_time`, `arrival_utc_date_time` | UTC, read to the minute; a `datetime` without a zone is read as UTC, one with a zone is converted |
| seat `flight` | the `flight_number` it belongs to |
| seat `index_in_flight` (0) | a number of your own; it scores nothing |
| seat `required_skill` ("") | the skill it needs; `""` needs none |
| seat `pinned` (False) | the seat keeps its `employee`: it is scored and never moved. A pinned seat without an employee is refused |

Ids are unique, and a flight arrives no earlier than it departs; anything else raises `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per employee (0 = no violation) |
|---|---|---|---|---|
| `required_skill_cost` | `RequiredSkillCost` | hard | 100 | seats whose skill the employee lacks |
| `flight_conflict_cost` | `FlightConflictCost` | hard | 10 | pairs of the employee's flights that overlap in time |
| `transfer_between_two_flights_cost` | `TransferBetweenTwoFlightsCost` | hard | 1 | consecutive flights where the first does not land at the airport the next leaves from |
| `employee_unavailability_cost` | `EmployeeUnavailabilityCost` | hard | 10 | seats touching an unavailable day (departure date through arrival date) |
| `first_assignment_not_departing_from_home_cost` | `FirstAssignmentNotDepartingFromHomeCost` | soft | 1000 | earliest departures that do not leave from home (ties all count) |
| `last_assignment_not_arriving_at_home_cost` | `LastAssignmentNotArrivingAtHomeCost` | soft | 1000 | latest departures that do not land at home (ties all count) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | seats the reference plan gave the employee that now have another crew member or none ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard or soft; there is no medium level (`level="medium"` raises `ValueError`) and no reward.

**Consecutive** goes by departure time. When two of an employee's flights depart at the same time, neither starts a pair, and both end one.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each employee, not the total:

```python
from optimaru.flight_crew_scheduling.constraints import FlightConflictCost, get_constraints

fc.solve(problem, constraints=[
    *get_constraints(),                                   # the defaults
    FlightConflictCost(weight=10, exponent=2, offset=1),  # + 10 x (conflicts beyond the first)^2
])
```

## How it searches

- **Start**: the seats in their order, each given its best crew member.
- **Moves**: give a seat to another crew member (`moves.change_weight`, 0.75) and swap the crew of two seats (`moves.swap_weight`, 0.25), under late acceptance with ruin and recreate. There is no move of its own.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 4 x the number of seats, between 400 and 3,200.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). A pinned seat keeps the employee `problem` gives it, whatever the solution says.

```python
again = fc.solve(fc.with_initial_solution(problem, result), time_limit_seconds=5.0)
```

`recommend_placements` and `explain_placements` say what giving a seat to each crew member does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/flight_crew_scheduling/cpp/fcs/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: a seat's value is an employee) |
| `score/constraint/` | one component per constraint; `common.hpp` has the bases, and the itineraries some of them share |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished schedule built from nothing |
| `move/custom/` | the place for a move of your own, one per file ([Adding a move](../../adding-a-move.md)). The build registers it and gives it a switch in `custom_moves` |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `engineConfig.construction.difficulty` orders the seats for the start |

Build and test:

```sh
OPTIMARU_USE_CASES=flight_crew_scheduling uv sync && uv run pytest -q tests/flight_crew_scheduling
cmake -B build -DOPTIMARU_USE_CASES=flight_crew_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/flight_crew_scheduling/fcs_demo 10      # the demo: 6 airports, 14 flights over 5 days
```

## Benchmark

[`benchmarks/flight-crew-scheduling`](../../../benchmarks/flight-crew-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 12 and 8 were ties.
