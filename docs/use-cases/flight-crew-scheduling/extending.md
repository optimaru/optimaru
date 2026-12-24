# Flight crew scheduling: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its six
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | three C++ test cases, five checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Know what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | one weight, one term in the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `unavailabilityBufferCost` counts crew assignments that land the day
before an unavailable day or depart the day after one. It keeps a free day on both sides of
time off. Every snippet below was compiled and run, and every figure measured in one session,
on 0.20.0, the first release with a single scoring path. Timing results may vary with the
solver version. Paths that start with `cpp/` are under `optimaru/flight_crew_scheduling/`.

## How a schedule is scored

A seat on a flight (`FlightAssignment`) is assigned a crew member (`employee`). The
score is kept per **unit**: one employee, with the seats assigned to them as its
**members**. A seat nobody holds belongs to no unit and costs nothing. A change or a
swap moves one or two seats, so only the employees they leave and join are scored
again.

Every solve searches on an assembly of components, one per constraint, in
`cpp/fcs/score/constraint/`:

| | `fc.solve(schedule)` | `fc.solve(schedule, constraints=[...])` |
| --- | --- | --- |
| Assembly | the default one, `defaultConstraints()`: the six, at their defaults | the ones you list, with your settings |
| Final score | the full recompute, `ScoreCalculator::score()` in `cpp/fcs/score/calculation/score_calculator.cpp` | your assembly's |
| Steps per second | 4.1 million | 4.2 million with the six defaults (the same assembly; the difference is noise) |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The full recompute is the six written out by hand. `fcs_plugin_test` compares it with the
default assembly on 500 random assignments, and `fcs_test` with the default assembly kept up
move by move over a random walk.

Four of the constraints read an employee's itinerary as a whole. They share one context,
`Itineraries` in `cpp/fcs/score/constraint/common.hpp`: it keeps every employee's flights
sorted by departure and walks a changed itinerary once, for all four, before they are asked. A
move that is undone, as most are, restores the counts instead of walking again.

The speeds are a generated instance (112 seats, 40 crew members, 28 flights), 2 million
steps, one thread of an Apple M4 Max, in CPU time; [step 6](#6-measure) has the script.

## 1. Change a constraint that exists

No build. The package has no demo generator in Python, so this page uses its own
(seeded; the default arguments give the instance above):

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
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/flight_crew_scheduling/constraints.py).
Stop here if the constraint you need is one of the six.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

All six constraints are unit constraints: each is a function of one employee's seats.
[`score/constraint/common.hpp`](../../../optimaru/flight_crew_scheduling/cpp/fcs/score/constraint/common.hpp)
has two bases, and both give the constraint an exact delta. Pick the base by what the constraint
reads:

| The constraint reads | Base | You write |
| --- | --- | --- |
| one seat and its employee, yes or no | `PerAssignmentConstraint` | `violated(schedule, assignmentIndex, employeeIndex)` |
| the employee's itinerary as a whole (order, overlaps, first, last) | `ItineraryConstraint` | nothing but the constructor, which names one count: `&ItineraryStats::conflictPairs` |

`ItineraryStats` is filled by `ScoreCalculator::itineraryStats()`, which the full recompute
calls too. A new itinerary constraint adds its field and its loop there, and the field to
`difference()` in `Itineraries` (`common.hpp`), or derives from `FcsUnitConstraint` and writes
its own `cost()`. The example judges one seat, so it
is one function. Four edits:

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

The name passed to the base, `"unavailabilityBufferCost"`, is the struct name with a
lower-case first letter. Python derives `unavailability_buffer_cost` from it.

The defaults live in these two constants and nowhere else: Python reads them through
`fc.constraint_info()`, the full recompute at the top of
`cpp/fcs/score/calculation/score_calculator.cpp`.
`kDefaultLevel` is `Hard` or `Soft`. This use case has no medium level, and a pick with
`level="medium"` is refused with `ValueError`. A hard constraint returns whole numbers, because
a hard contribution is rounded per employee.

`flightDepDay` and `flightArrDay` are filled by `ScoreCalculator::prepare()`, which every
path that scores calls; `PerAssignmentConstraint::on_reset()` throws if it has not run.
The constraint reads `unavailableDays` itself: the table behind `employeeUnavailableOn()` covers
only the days the flights span, and the day after the last flight is outside it.

**2. The assembly**, `cpp/fcs/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<UnavailabilityBufferCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/flight_crew_scheduling/_constraints/unavailability_buffer_cost.py`:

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

**4. Its default instance**, in `optimaru/flight_crew_scheduling/constraints.py`: the import `from ._constraints.unavailability_buffer_cost import UnavailabilityBufferCost`, `unavailability_buffer_cost =
UnavailabilityBufferCost()` with the other instances, that instance at the end of
`_DEFAULTS` (the order of `defaultConstraints()`), and both names in `__all__`.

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

On the generated instance that sum is 0 and the solve ends on `0hard/-6000soft`. A default
solve of the same length (`constraints=None`) leaves it at 1, on `0hard/-4000soft`: the free
days cost two flights that no longer start or end at home.

What the base gave you: `cost()` of an employee is the number of their seats for which
`violated()` is true, and what one seat adds is `violated()` for that seat. So when a seat
changes hands the engine needs that one answer for the employee it leaves and one for the
employee it joins, never the rest of their seats. The constraint is already incremental.

## 3. Check it

**A case worked out by hand**, in `tests/flight_crew_scheduling/cpp/fcs_plugin_test.cpp`,
next to the other single-component cases in `verifyPartialAssemblies()`:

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

`verifyRawCostsByHand()` holds a positive and a zero case per constraint; add the pair there.

```sh
cmake -B build -DOPTIMARU_USE_CASES=flight_crew_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # fcs_test, fcs_plugin_test
uv run pytest -q tests/flight_crew_scheduling tests/test_constraints_contract.py
```

**The counts.** A seventh constraint fails five checks that count or list the catalog.
Update them:

- `fcs_plugin_test.cpp`: `constraint_totals().size() == 6` in `verifyConstraintTotals()`,
  and `rows.size() == 6` in `verifyCatalog()`. Add the new row there. `rowIs()` expects a
  constraint that is on by default, so check the new row's fields directly
  (`!rows[6].default_enabled`);
- `tests/flight_crew_scheduling/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list),
  `test_module_level_instances_keep_every_default` (the instances) and
  `test_constraint_info_reports_the_cpp_defaults` (the row `("soft", 0.0, True, False, False)`).

**Incremental against full.** Solve with every score checked against a full
recompute. A move that leaves the score stale raises `RuntimeError`, "Score corruption:
incremental score ... != full recompute ..." (the engine's `ScoreMismatchError`):

```python
fc.solve(generate_schedule(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

While the default weight is 0, this solve is the only check of the constraint's incremental
score. `fcs_plugin_test` walks 3,000 random moves on the default assembly, but the engine
leaves a constraint at weight 0 out of the score of every move, so a wrong delta would not show
there.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `fc.constraint_info()`; add the row. The notebook
`examples/flight-crew-scheduling.ipynb` prints `fc.list_constraints()`.

## 4. Make it cheaper per move

A move costs, for every constraint with a weight, one answer for the employee a seat leaves
and one for the employee it joins. What that answer takes depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a yes or no per seat | `PerAssignmentConstraint` | one array read | step 2 |
| about one itinerary (order, overlaps, first, last) | `ItineraryConstraint` with its field of `ItineraryStats` | one walk over the employee's flights, shared by all of them | [`transfer_between_two_flights_cost.hpp`](../../../optimaru/flight_crew_scheduling/cpp/fcs/score/constraint/transfer_between_two_flights_cost.hpp) |
| anything else about one employee | `FcsUnitConstraint` with `cost()`, then `supports_delta()` and `delta_cost()` if it is a sum over seats or pairs | `cost()` over all their seats, or your delta | none here |
| anything that spans employees | `optimaru::MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | none here; bed allocation's [`mixed_gender_room_cost.hpp`](../../../optimaru/bed_allocation/cpp/ba/score/constraint/mixed_gender_room_cost.hpp) |

The first two bases need no work here. Their constraints are priced together, in one call per
join or leave, by a compiled delta group (`FcsDeltaGroup` in `common.hpp`), which a new
constraint on either base joins by itself. The example is of the first kind, as cheap per move
as a constraint gets.

A unit constraint with `cost()` alone is correct too: the engine then recomputes the whole
employee on every change. `delta_cost()` returns what one seat adds given the others,
and must equal `cost(with the seat) - cost(without it)` exactly. `full_assert` (step 3)
checks that it does. To see what the base is worth, the example was also written that way, on
`FcsUnitConstraint` with a `cost()` that loops over the seats:

| Picked, at 2 million steps | Steps per second |
| --- | --- |
| the six | 4.05 million |
| the six and the example on `PerAssignmentConstraint`, weight 100 | 3.97 million |
| the six and the example with `cost()` alone, weight 100 | 3.34 million |
| only skill, conflict and unavailability | 5.41 million |

The example costs about 2%, which is less than two runs of one build differ by; without a delta
it costs 16%. The last row leads the search to other schedules, so read it as a size.

**Compute once per solve.** The facts never change during a solve, so a term that reads only
facts can be a table. For a `PerAssignmentConstraint` the delta group already does that: at each
reset, so when the solve starts, it asks `violated()` once for every seat and employee and keeps the answers. So
`violated()` may walk a list or a set, as the example does, but it must read facts only, never
who holds which seat. The tables that `ScoreCalculator::prepare()` builds (`employeeSkillFlat`,
`employeeUnavailableFlat`) serve the full recompute as well. A constraint on another base
fills its own table in `on_reset()`, which runs before the first score.

**Say which units the constraint can charge.** `scoped_units()` returns the units the constraint is
ever non-zero for, and the engine skips it on the others. None of the six constraints scopes.
This one could name the crew members who have a day off (10 of the 40 here), but that changes a
score: `clip=False` with an offset would charge only those ten, where the six constraints and
their CP-SAT counterparts charge every employee. So the example does not scope.

**Keep raw costs whole numbers.** Every constraint here counts seats or pairs, so sums stay
exact. The delta group says so to the engine (`has_integral_raw_deltas()`), which folds its hard
costs without rounding. Both bases return counts, so a new constraint on them keeps to it.

## 5. Put it on the default path

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The default
assembly takes the weight from the component, so `fc.solve(schedule)` counts it from then on.
What is missing is the term in `ScoreCalculator::score()`, the full recompute that gives the
default solve its final score.

`fcs_plugin_test` compares the two on random assignments, so it fails from the moment the
weight is not 0 until both agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 100.0;`.
A soft weight may be any number; the full recompute keeps soft weights as doubles. A hard
weight must be whole, because it adds the hard level in `int64`.

**2. One definition of the test.** The constraints keep the definition of each raw cost in
`ScoreCalculator`, where the components and the full recompute read it. Do the same:
declare `nextToUnavailableDay(schedule, assignmentIndex, employeeIndex)` in
`cpp/fcs/score/calculation/score_calculator.hpp` next to `unavailableEmployee()`, move the body of
`violated()` to `cpp/fcs/score/calculation/score_calculator.cpp`, and let `violated()` call it.

**3. The term**, in `score_calculator.cpp`. At the top, add the level to the second
`static_assert` and read the weight off the component:

```cpp
constexpr double kUnavailabilityBufferWeight = UnavailabilityBufferCost::kDefaultWeight;
```

In `ScoreCalculator::score()`, count it in the loop over the seats, next to the two per-seat
constraints, and add the count times the weight to `score.soft`:

```cpp
        if (nextToUnavailableDay(schedule, i, employee)) ++nextToUnavailable;
```

That is all. The default solve ran at 4.01 million steps per second with the seventh
constraint in it, against 4.05 without. A constraint about the itinerary has its count in
`ItineraryStats` already; there `score()` carries one more total.

**4. What else moves.** A constraint that is on by default changes the default set and every
default score:

- in `fcs_plugin_test.cpp`, the default set listed by hand in `verifyAssemblyBuilder()`
  (`byHand.emplace<UnavailabilityBufferCost>()`) and the catalog row of step 3, now
  `rowIs<UnavailabilityBufferCost>(rows[6], "unavailabilityBufferCost", Level::Soft, 100.0)`;
- the same row in `test_constraint_info_reports_the_cpp_defaults`:
  `("soft", 100.0, True, False, True)`;
- the hand-computed scores. One case of `tests/flight_crew_scheduling/cpp/fcs_test.cpp`
  fails, "employeeUnavailabilityCost available (zero)": it flies the day after a day off
  and expected `0hard/0soft`, and now gets `0hard/-100soft`. No other C++ or Python
  expectation moved. `fcs_test` checks every default constraint by hand against the full
  recompute, so give the new one a positive and a zero case there;
- the tables and the "six" in [README.md](README.md), [python.md](python.md),
  `constraints.py`, `__init__.py` and `common.hpp`, and the lists of constraints in
  `constraints.hpp`, `score_calculator.hpp` and `_core.pyi`;
- the CP-SAT model the benchmark compares against, `external_solver.flight_crew_scheduling`
  in [external-solver](https://github.com/optimaru/external-solver): one plugin per constraint,
  which subclasses the spec of step 2 and adds `build()`. Without it,
  [`benchmarks/flight-crew-scheduling`](../../../benchmarks/flight-crew-scheduling)
  no longer compares one objective. Then its published results, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** A seeded solve with a step limit, without picks and with the defaults
picked:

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

Both lines end on the same score: same seed, same steps, same scoring. If they differ
after a change, the default assembly and `get_constraints()` no longer agree. A step is what
`stop.step_limit` counts; the moves that polish a ruin-and-recreate kick are not counted.

| Measured on the generated instance, median of five runs | Steps per second |
| --- | --- |
| default solve, six constraints | 4.05 million |
| `get_constraints()`, six constraints | 4.20 million |
| six + the constraint of step 2 at weight 100 | 3.97 million |
| `get_constraints()` with the constraint at its default weight 0 | 3.94 million |
| default solve, seven constraints (step 5) | 4.01 million |

Each state of the tree is its own build of the extension, and the builds took turns so that the
load of the machine fell on all of them alike. Runs of one build differed by up to 8%, so the
differences among these rows are noise. The old incremental calculator, measured in the same
turns, ran the default solve at 4.05 million too, and a solve with the six picked, which it
did not serve, ran at 1.40 million.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    schedule = generate_schedule(days=14, round_trips_per_day=3, teams_per_airport=1)
    fc.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

This use case has no quality bench binary. `./build/flight_crew_scheduling/fcs_demo 10`
solves the C++ demo instance for 10 seconds and prints every new best. Against CP-SAT:
`uv run flight-crew-scheduling-compare --seconds 10 --workers 8` in
`benchmarks/flight-crew-scheduling/cpsat`
([README](../../../benchmarks/flight-crew-scheduling/README.md)). Both run the default
set, so they show a constraint after step 5.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fcs/score/constraint/<subject>_cost.hpp` | new | | | weight, shared test |
| `cpp/fcs/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unavailability_buffer_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/flight_crew_scheduling/cpp/fcs_plugin_test.cpp` | | cases, counts | | the default set |
| `tests/flight_crew_scheduling/test_constraint_specs.py` | | lists | | the row |
| `docs/use-cases/flight-crew-scheduling/README.md`, `python.md` | | table row | | defaults |
| `cpp/fcs/score/calculation/score_calculator.hpp`, `cpp/fcs/score/calculation/score_calculator.cpp` | | | | the test, the weight, the term |
| `tests/flight_crew_scheduling/cpp/fcs_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/flight-crew-scheduling` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
