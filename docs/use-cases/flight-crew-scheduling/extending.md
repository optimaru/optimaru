# Flight crew scheduling: adding a constraint, step by step

Add a constraint to flight crew scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its six constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | C++ test cases, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Know what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | one weight, one term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `unavailabilityBufferCost`: the seats whose flight lands on the day before a day the crew member is unavailable, or leaves on the day after one. It keeps a free day on both sides of time off. Paths that start with `cpp/` are under `optimaru/flight_crew_scheduling/`.

## How a schedule is scored

- The score is kept per **unit**. A unit is one employee; its **members** are the seats (`FlightAssignment`) that employee holds. A seat nobody holds costs nothing.
- A change or a swap moves one or two seats, so only the employees they leave and join are scored again.
- Every solve searches on an assembly of components (`cpp/fcs/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in `cpp/fcs/score/calculation/score_calculator.cpp`: the six written out by hand. Tests check that both give the same score.
- Four constraints read an employee's whole itinerary. They share one context, `Itineraries` in `common.hpp`, which walks a changed itinerary once for all four.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): unavailabilityBufferCost — an assignment
// whose flight lands on the day before a day its employee is unavailable, or
// leaves on the day after one, so the time off starts or ends with a flight.
// Raw cost per employee = the number of such assignments, so 0 = every
// unavailable day has a free day on both sides. A flight that touches the
// unavailable day itself is employeeUnavailabilityCost's, not this constraint's.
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

**2. The assembly**, `cpp/fcs/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<UnavailabilityBufferCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/flight_crew_scheduling/_constraints/unavailability_buffer_cost.py`:

```python
from ..._constraint import Constraint


class UnavailabilityBufferCost(Constraint):
    """Assignments that land the day before, or leave the day after, a day off. Opt-in: soft, weight 0."""

    name = "unavailability_buffer_cost"
    label_en = "Flight next to an unavailable day"
    label_ko = "근무 불가일 전후 비행"
    description_en = (
        "Assignments whose flight lands on the day before a day the crew member is unavailable, or departs "
        "on the day after one. One unit of cost is one such assignment; 0 means every unavailable day has "
        "a free day on both sides."
    )
    description_ko = (
        "승무원이 근무할 수 없는 날의 전날에 도착하거나 다음 날에 출발하는 항공편 배정을 셉니다. "
        "그런 배정 하나가 비용 1이며, 0이면 근무 불가일 앞뒤로 하루씩 비행이 없습니다."
    )
```

**4. Its default instance**, in `optimaru/flight_crew_scheduling/constraints.py`: the import `from ._constraints.unavailability_buffer_cost import UnavailabilityBufferCost`, `unavailability_buffer_cost = UnavailabilityBufferCost()` with the other instances, that instance at the end of `_DEFAULTS` (the order of `defaultConstraints()`), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=flight_crew_scheduling
uv sync                                    # rebuilds optimaru.flight_crew_scheduling._core
```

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

**A case worked out by hand**, in `verifyPartialAssemblies()` of `tests/flight_crew_scheduling/cpp/fcs_plugin_test.cpp`. Add a positive and a zero case to `verifyRawCostsByHand()` too.

```cpp
    {  // unavailabilityBufferCost alone: the employee is off on day 2; one
        // flight lands on day 1, one leaves on day 3, one flies on day 5.
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].unavailableDays = {2};
        const Minutes day = MINUTES_PER_DAY;
        addAssignment(s, addFlight(s, 0, 1 * day, 0, 1 * day + 60), 0);
        addAssignment(s, addFlight(s, 0, 3 * day, 0, 3 * day + 60), 0);
        addAssignment(s, addFlight(s, 0, 5 * day, 0, 5 * day + 60), 0);
        DecomposedCalculator calculator;
        calculator.emplace<UnavailabilityBufferCost>(1.0);
        checkScore("unavailabilityBufferCost alone", scoreWith(calculator, s), 0, -2.0);
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=flight_crew_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # fcs_test, fcs_plugin_test
uv run pytest -q tests/flight_crew_scheduling tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the seventh:

| File | What to add |
| --- | --- |
| `tests/flight_crew_scheduling/cpp/fcs_plugin_test.cpp` | the two counts of 6, in `verifyConstraintTotals()` and `verifyCatalog()`; the new row in `verifyCatalog()`, checked field by field (`!rows[6].default_enabled`), because `rowIs()` expects a constraint that is on by default |
| `tests/flight_crew_scheduling/test_constraint_specs.py` | the name, the instance, and the `constraint_info()` row `("soft", 0.0, True, False, False)` |
| [README.md](README.md) | the row in the constraint table, equal to `fc.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
fc.solve(generate_schedule(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine leaves it out of every move, so a wrong delta would not show; the random walk in `fcs_plugin_test` does not show it either.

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
- **`delta_cost()`** must equal `cost(with the seat) - cost(without it)` exactly. `full_assert` checks it. With `cost()` alone the engine recomputes the whole employee on every change.
- **A constraint on another base** builds its tables in `on_reset()`, which runs before the first score.
- **Raw costs are whole numbers.** The delta group tells the engine so (`has_integral_raw_deltas()`).
- **`scoped_units()`** could name the employees a constraint can charge, so the engine skips the others. None of the six does, and the example does not: `clip=False` with an offset would then charge only those employees.

What a base is worth, at 2 million steps on the generated instance:

| Picked | Steps per second |
| --- | --- |
| the six | 4.05 million |
| the six and the example on `PerAssignmentConstraint`, weight 100 | 3.97 million |
| the six and the example on `FcsUnitConstraint` with `cost()` alone, weight 100 | 3.34 million |

## 5. Put it on the default path

Do this when every solve should use the constraint. `fcs_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 100.0;`. A soft weight may be any number. A hard weight must be whole, because the full recompute adds the hard level in `int64`.

**2. One definition of the test.** Declare `nextToUnavailableDay(schedule, assignmentIndex, employeeIndex)` in `cpp/fcs/score/calculation/score_calculator.hpp` next to `unavailableEmployee()`, move the body of `violated()` to `score_calculator.cpp`, and let `violated()` call it.

**3. The term**, in `score_calculator.cpp`. Add the level to the second `static_assert` and read the weight off the component:

```cpp
constexpr double kUnavailabilityBufferWeight = UnavailabilityBufferCost::kDefaultWeight;
```

In `ScoreCalculator::score()`, count it in the loop over the seats and add the count times the weight to `score.soft`:

```cpp
        if (nextToUnavailableDay(schedule, i, employee)) ++nextToUnavailable;
```

An itinerary constraint has its count in `ItineraryStats` already; `score()` adds one more total.

**4. What states the default set or a score**, and changes with it

- `fcs_plugin_test.cpp`: the set listed in `verifyAssemblyBuilder()`, and the catalog row, now `rowIs<UnavailabilityBufferCost>(rows[6], "unavailabilityBufferCost", Level::Soft, 100.0)`.
- `test_constraint_info_reports_the_cpp_defaults`: the row `("soft", 100.0, True, False, True)`.
- `fcs_test.cpp`: the case "employeeUnavailabilityCost available (zero)" flies the day after a day off and now gets `0hard/-100soft`. Add a positive and a zero case for the new constraint.
- The table and counts in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.flight_crew_scheduling` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/flight-crew-scheduling`](../../../benchmarks/flight-crew-scheduling) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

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
| `cpp/fcs/score/constraint/<subject>_cost.hpp` | new | | | weight, shared test |
| `cpp/fcs/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unavailability_buffer_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/flight_crew_scheduling/cpp/fcs_plugin_test.cpp` | | cases, counts | | the default set |
| `tests/flight_crew_scheduling/test_constraint_specs.py` | | lists | | the row |
| `docs/use-cases/flight-crew-scheduling/README.md`, `python.md` | | table row | | defaults |
| `cpp/fcs/score/calculation/score_calculator.hpp`, `.cpp` | | | | the test, the weight, the term |
| `tests/flight_crew_scheduling/cpp/fcs_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/flight-crew-scheduling` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
