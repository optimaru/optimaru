# Flight crew scheduling: adding a constraint, step by step

Add a constraint to flight crew scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Know what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `unavailabilityBufferCost`: the seats whose flight lands on the day before a day the crew member is unavailable, or leaves on the day after one. It keeps a free day on both sides of time off. Paths that start with `cpp/` are under `optimaru/flight_crew_scheduling/`.

## How a schedule is scored

- The score is kept per **unit**. A unit is one employee; its **members** are the seats (`FlightAssignment`) that employee holds. A seat nobody holds costs nothing.
- A change or a swap moves one or two seats, so only the employees they leave and join are scored again.
- Every solve searches on an assembly of components (`cpp/fcs/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in `cpp/fcs/score/calculation/score_calculator.cpp`, scores a finished schedule with the same components, built from nothing. The tests compare the incremental score with it.
- `tests/flight_crew_scheduling/cpp/fcs_reference.hpp` counts the default score a second way, without the components. `fcs_plugin_test` compares the default assembly with it on random plans.
- The itinerary constraints read an employee's whole itinerary. They share one context, `Itineraries` in `common.hpp`, which walks a changed itinerary once for all of them.

## 1. Change a constraint that exists

The package has no demo generator in Python, so this page uses its own (112 seats, 40 crew members, 28 flights):

```python
import random

import optimaru.flight_crew_scheduling as fc


def generate_schedule(days=7, round_trips_per_day=2, teams_per_airport=2, seed=0):
    """Round trips between two hubs and three outstations; two pilots and two attendants a flight."""
    rng = random.Random(seed)
    airports = [fc.Airport(code) for code in ("ICN", "PUS", "NRT", "HKG", "SIN")]
    employees, flights, seats = [], [], []
    for home in range(len(airports)):
        for skill in ["Pilot", "Pilot", "Flight attendant", "Flight attendant"] * teams_per_airport:
            days_off = {rng.randrange(days)} if rng.random() < 0.3 else set()
            employees.append(fc.Employee(f"E{len(employees)}", "", home, [skill], days_off))
    for day in range(days):
        for _ in range(round_trips_per_day):
            hub, outstation, hours = rng.randrange(2), rng.randrange(2, 5), rng.randrange(2, 6)
            out = day * 24 * 60 + rng.randrange(6, 12) * 60
            for origin, destination, departure in ((hub, outstation, out), (outstation, hub, out + (hours + 2) * 60)):
                flights.append(fc.Flight(f"F{len(flights)}", origin, departure, destination, departure + hours * 60))
                for skill in ("Pilot", "Pilot", "Flight attendant", "Flight attendant"):
                    seats.append(fc.FlightAssignment(f"S{len(seats)}", len(flights) - 1, len(seats), skill))
    return fc.FlightCrewSchedule(airports, employees, flights, seats)
```

Pass the constraints with any settings you want to override:

```python
from optimaru.flight_crew_scheduling.constraints import EmployeeUnavailabilityCost, RequiredSkillCost, get_constraints

schedule = generate_schedule()
changed = {"required_skill_cost", "employee_unavailability_cost", "transfer_between_two_flights_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    RequiredSkillCost(weight=500),                                      # heavier (default 100)
    EmployeeUnavailabilityCost(level="soft"),                           # hard by default
]                                                                       # transfer_between_two_flights_cost: dropped
result = fc.solve(schedule, time_limit_seconds=10, constraints=picks)   # solved in place and returned
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.flight_crew_scheduling.constraints import score

raw = fc.constraint_costs(result, picks)  # raw cost of every constraint, per crew member
print(score(raw, picks))                  # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/flight_crew_scheduling/cpp/fcs/score/constraint/common.hpp) by what the constraint reads:

| The constraint reads | Base | You write |
| --- | --- | --- |
| one seat and its employee, yes or no | `PerAssignmentConstraint` | `violated(schedule, assignmentIndex, employeeIndex)` |
| the employee's itinerary as a whole (order, overlaps, first, last) | `ItineraryConstraint` | a constructor that names one count, such as `&ItineraryStats::conflictPairs`. A new count needs its field in `ItineraryStats`, its loop in `ScoreCalculator::itineraryStats()` and a line in `difference()` of `Itineraries` |
| anything else about one employee | `FcsUnitConstraint` | `cost()` |

The example judges one seat, so it is one function.

**1. The component**, `optimaru/flight_crew_scheduling/cpp/fcs/score/constraint/unavailability_buffer_cost.hpp`:

```cpp
#ifndef FCS_SCORE_CONSTRAINT_UNAVAILABILITY_BUFFER_COST_HPP
#define FCS_SCORE_CONSTRAINT_UNAVAILABILITY_BUFFER_COST_HPP

#include <set>

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Off by default (weight 0). Flights right before or after time off. Per employee: the assignments
// that land the day before a day they are unavailable, or leave the day after one. A flight on the
// unavailable day itself is employeeUnavailabilityCost's.
struct UnavailabilityBufferCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UnavailabilityBufferCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("unavailabilityBufferCost", weight, kDefaultLevel) {}
    bool violated(const FlightCrewSchedule& schedule, int assignmentIndex,
                  int employeeIndex) const override {
        const int flight = schedule.flightAssignments[assignmentIndex].flight;
        const std::set<DayIndex>& daysOff = schedule.employees[employeeIndex].unavailableDays;
        return daysOff.count(schedule.flightArrDay[flight] + 1) != 0 ||
               daysOff.count(schedule.flightDepDay[flight] - 1) != 0;
    }
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_UNAVAILABILITY_BUFFER_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `unavailability_buffer_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: hard contributions are rounded per employee.
- `flightDepDay` and `flightArrDay` are filled by `ScoreCalculator::prepare()`. The base throws if it has not run.
- `employeeUnavailableOn()` covers only the days the flights span. The day after the last flight is outside it, so the example reads `unavailableDays` itself.

**2. The Python spec**, `optimaru/flight_crew_scheduling/_constraints/unavailability_buffer_cost.py`:

```python
from ..._constraint import Constraint


class UnavailabilityBufferCost(Constraint):
    """Flights that land the day before a day off or leave the day after. Default: soft, weight 0 (off)."""

    name = "unavailability_buffer_cost"
    label_en = "Flight next to an unavailable day"
    label_ko = "근무 불가일 전후 비행"
    description_en = (
        "Assignments whose flight lands on the day before a day the crew member is unavailable, or departs "
        "on the day after one. One unit of cost is one such assignment; 0 means every unavailable day has "
        "a free day on both sides."
    )
    description_ko = (
        "승무원의 근무 불가일 전날에 도착하거나 다음 날에 출발하는 항공편 배정의 수입니다. "
        "배정 하나가 비용 1이며, 0이면 근무 불가일 전날과 다음 날에 비행이 없습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it:

```sh
export OPTIMARU_USE_CASES=flight_crew_scheduling
uv sync                                    # rebuilds optimaru.flight_crew_scheduling._core
```

The build also rewrites `optimaru/flight_crew_scheduling/_catalog.py`, which imports the class and makes its instance `unavailability_buffer_cost`. Commit that file with yours.

```python
from optimaru.flight_crew_scheduling.constraints import UnavailabilityBufferCost

others = [spec for spec in get_constraints() if spec.name != "unavailability_buffer_cost"]
picks = [*others, UnavailabilityBufferCost(weight=100)]
config = fc.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
schedule = generate_schedule()
fc.solve(schedule, config=config, constraints=picks)
print(sum(fc.constraint_costs(schedule, picks)["unavailability_buffer_cost"]["costs"]))
```

On the generated instance this prints 0, and the solve ends on `0hard/-6000soft`. A default solve of the same length leaves it at 1, on `0hard/-4000soft`: the free days cost two flights that no longer start or end at home (0.20.0).

The constraint is already incremental: the engine asks `violated()` only for the seat that moves, with the employee it leaves and the one it joins.

## 3. Check it

**A test file of its own**, `tests/flight_crew_scheduling/test_unavailability_buffer_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""unavailability_buffer_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.flight_crew_scheduling as fc
from optimaru.flight_crew_scheduling.constraints import UnavailabilityBufferCost, get_constraints, score

DAY = 24 * 60


def schedule(days, crew=()):
    """An hour's round trip on each of `days`, for two people; the first is off on day 2."""
    employees = [fc.Employee("E0", home_airport=0, unavailable_days={2}), fc.Employee("E1", home_airport=0)]
    flights = [fc.Flight(f"F{day}", 0, day * DAY, 0, day * DAY + 60) for day in days]
    seats = [fc.FlightAssignment(f"S{i}", i) for i in range(len(days))]
    made = fc.FlightCrewSchedule([fc.Airport("ICN")], employees, flights, seats)
    made.set_assignment(list(crew) or [-1] * len(days))
    return made


@pytest.mark.parametrize(
    ("days", "crew", "costs"),
    [
        ([1, 3, 5], [0, 0, 0], [2, 0]),  # the day before and the day after
        ([1, 3, 5], [1, 1, 0], [0, 0]),  # E1 has no day off
        ([2], [0], [0, 0]),  # the day off itself is employee_unavailability_cost's
    ],
)
def test_the_cost_by_hand(days, crew, costs):
    assert fc.constraint_costs(schedule(days, crew))["unavailability_buffer_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    others = [spec for spec in get_constraints() if spec.name != "unavailability_buffer_cost"]
    raw = fc.constraint_costs(schedule([1, 3, 5], [0, 0, 0]))
    assert score(raw) == (0, 0)
    assert score(raw, [*others, UnavailabilityBufferCost(weight=100)]) == (0, -200)


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "unavailability_buffer_cost"]
    config = fc.SolverConfig()
    config.stop.step_limit = 5_000
    picks = [*others, UnavailabilityBufferCost(weight=100)]
    # Two flights at once on day 3, so E0 has to take one of them.
    solved = fc.solve(schedule([1, 2, 3, 3, 4]), config=config, constraints=picks, full_assert=True)
    assert (solved.score.hard, solved.score.soft) == (0, -100)
```

```sh
uv run pytest -q tests/flight_crew_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=flight_crew_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # fcs_test, fcs_plugin_test
```

The other tests find the new constraint by themselves. `fcs_plugin_test` walks at random and solves with every constraint at a weight, and compares each score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `fc.constraint_info()`, and a line to `CHANGELOG.md`.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
fc.solve(generate_schedule(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

A move asks each constraint with a weight for the employee a seat leaves and the one it joins. What an answer takes:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a yes or no per seat | `PerAssignmentConstraint` | one array read | step 2 |
| about one itinerary (order, overlaps, first, last) | `ItineraryConstraint` | one walk over the employee's flights, shared by all of them | [`transfer_between_two_flights_cost.hpp`](../../../optimaru/flight_crew_scheduling/cpp/fcs/score/constraint/transfer_between_two_flights_cost.hpp) |
| anything else about one employee | `FcsUnitConstraint` with `cost()`, then `supports_delta()` and `delta_cost()` if it is a sum over seats or pairs | `cost()` over all their seats, or your delta | none here |
| anything that spans employees | `optimaru::MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | bed allocation's [`mixed_gender_room_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/mixed_gender_room_cost.hpp) |

The first two bases need no work here: `FcsDeltaGroup` in `common.hpp` prices all their constraints in one call per join or leave, and a new constraint on either joins it by itself.

- **`violated()` reads facts only**, never who holds which seat. The delta group asks it once for every seat and employee when the solve starts and keeps the answers, so it may walk a list or a set.
- **`delta_cost()`** is exactly `cost(with the seat) - cost(without it)`. `full_assert` checks it. With `cost()` alone the engine recomputes the whole employee on every change.
- **Raw costs are whole numbers.** The delta group tells the engine so (`has_integral_raw_deltas()`).

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each function promises.

What a base is worth, at 2 million steps on the generated instance:

| Picked | Steps per second |
| --- | --- |
| the six | 4.05 million |
| the six and the example on `PerAssignmentConstraint`, weight 100 | 3.97 million |
| the six and the example on `FcsUnitConstraint` with `cost()` alone, weight 100 | 3.34 million |

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 100.0;`. What states the default set or a score changes with it:

- `score()` in `tests/flight_crew_scheduling/cpp/fcs_reference.hpp`. Add the cost there, without calling the component. `fcs_plugin_test` fails until both agree.
- `fcs_plugin_test.cpp`: the set that `verifyAssemblyBuilder()` lists by hand, and a line for the new constraint in `verifyCatalog()`.
- `fcs_test.cpp`: the case "employeeUnavailabilityCost available (zero)" flies the day after a day off and now gets `0hard/-100soft`. Add a positive and a zero case for the new constraint.
- The test file of step 3: the score without picks.
- The tables in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings.
- The published results of [`benchmarks/flight-crew-scheduling`](../../../benchmarks/flight-crew-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, without picks and with the defaults picked.

```python
import time

steps = 2_000_000
for label, picked in (("default", None), ("get_constraints", get_constraints())):
    schedule = generate_schedule()  # step 1
    config = fc.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.process_time()
    fc.solve(schedule, config=config, constraints=picked)
    seconds = time.process_time() - start
    print(f"{label:16s} {steps / seconds / 1e6:5.2f} M steps/s  {schedule.score}")
```

Both lines must end on the same score. If they differ, the default assembly and `get_constraints()` no longer agree.

Measured on the generated instance (optimaru 0.20.0, one thread of an Apple M4 Max, CPU time, median of five runs). Runs of one build differed by up to 8%, so these differences are noise.

| Assembly | Steps per second |
| --- | --- |
| default solve, six constraints | 4.05 million |
| `get_constraints()`, six constraints | 4.20 million |
| six + the example at weight 100 | 3.97 million |
| `get_constraints()` with the example at weight 0 | 3.94 million |
| default solve, seven constraints (step 5) | 4.01 million |

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    schedule = generate_schedule(days=14, round_trips_per_day=3, teams_per_airport=1)
    fc.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

There is no quality bench binary. `./build/flight_crew_scheduling/fcs_demo 10` solves the C++ demo for 10 seconds and prints every new best. Against CP-SAT, after step 5: `uv run flight-crew-scheduling-compare --seconds 10 --workers 8` in `benchmarks/flight-crew-scheduling/cpsat` ([README](../../../benchmarks/flight-crew-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fcs/score/constraint/<subject>_cost.hpp` | new | | | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/flight_crew_scheduling/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/flight-crew-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/flight_crew_scheduling/cpp/fcs_test.cpp`, `fcs_plugin_test.cpp` | | | | expected scores, the default set |
| `tests/flight_crew_scheduling/cpp/fcs_reference.hpp` | | | | the same cost |
| `benchmarks/flight-crew-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
