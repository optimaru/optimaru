# Maintenance scheduling: adding a constraint, step by step

Add a constraint to maintenance scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its six constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | C++ test cases, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `weekendSpanCost`: the Saturdays and Sundays between the first and the last working day of a job.

## How a schedule is scored

- The score is kept per **unit**: one `crewDate`, that is, one start date of one crew ([Model](README.md#model)). Its **members** are the jobs placed there. An unassigned job is in no unit and scores nothing.
- A move changes one or two jobs, so only the units they leave and join are scored again.
- Every solve searches on an assembly of the components in `cpp/mnt/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/calculation/score_calculator.cpp): the six defaults written out by hand. `mnt_plugin_test` checks that both give the same score.
- A solve with `constraints=` runs without the [guided moves](README.md#how-it-searches), so it takes another path than a default solve.

## 1. Change a constraint that exists

```python
import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import AfterIdealEndDateCost, TagConflictCost, get_constraints

schedule = mnt.generate_demo_data("LARGE", 20_454)  # a fixed Monday; the default is next Monday
changed = {"after_ideal_end_date_cost", "tag_conflict_cost", "before_ideal_end_date_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    AfterIdealEndDateCost(weight=10_000),                               # lighter (default 1,000,000)
    TagConflictCost(level="hard"),                                      # soft by default
]                                                                       # before_ideal_end_date_cost: dropped
result = mnt.solve(schedule, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.maintenance_scheduling.constraints import score

raw = mnt.constraint_costs(result, picks)  # raw cost of every constraint, per cell or one total
print(score(raw, picks))                   # the score those picks give this schedule
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

[`score/constraint/common.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp) has two bases:

| The constraint | Base | You write | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per job, from the job and its days | `PerJobConstraint` | `jobCost(job, days)` | [`before_ideal_end_date_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/before_ideal_end_date_cost.hpp) |
| jobs that share an owner (a crew, a tag) on the same day | `DayOverlapConstraint<Days>` | the constructor, for crews (`CrewDays`) and tags (`TagDays`); for another owner, a context like them | [`tag_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/tag_conflict_cost.hpp) |

Anything else is the engine's `UnitConstraint` or `GlobalConstraint` directly ([The component](../../extending.md#2-the-component)). `days` is the `[start, end)` run of calendar days the job covers.

**1. The component**, `optimaru/maintenance_scheduling/cpp/mnt/score/constraint/weekend_span_cost.hpp`:

```cpp
#ifndef MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP
#define MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Soft, off by default (weight 0): weekendSpanCost — the weekend days a job
// stays open across. Raw cost per (start date, crew) cell = the summed
// calendar days its jobs span beyond their working days, i.e. the Saturdays
// and Sundays between a job's first and last working day; 0 = every job
// there starts and ends within one working week. A job left open over a
// weekend keeps its site out of service on days nobody works on it.
struct WeekendSpanCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit WeekendSpanCost(double weight = kDefaultWeight)
        : PerJobConstraint("weekendSpanCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return days.length() - job.durationInDays;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `weekend_span_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- `jobCost` returns whole days, so the totals stay exact.
- The soft weights are a ladder: a day early 1, a tag-conflict day 1,000, a day late 1,000,000. Choose the place of a new soft constraint on it.

The base does the rest: the cost of a unit is the sum of `jobCost` over its jobs, and a move is priced by the job that joins or leaves.

**2. The assembly**, `cpp/mnt/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<WeekendSpanCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/maintenance_scheduling/_constraints/weekend_span_cost.py`:

```python
from ..._constraint import Constraint


class WeekendSpanCost(Constraint):
    """Weekend days a job stays open across. Opt-in: soft, weight 0."""

    name = "weekend_span_cost"
    label_en = "Jobs open over a weekend"
    label_ko = "주말에 걸친 작업"
    description_en = (
        "Weekend days between the first and the last working day of an assigned job, summed over the "
        "jobs. One unit of cost is one Saturday or Sunday a job stays open across; 0 means every job "
        "starts and ends within one working week."
    )
    description_ko = (
        "배정된 작업마다 첫 작업일과 마지막 작업일 사이에 낀 주말 날수를 모두 더합니다. 작업이 걸쳐 있는 "
        "토요일이나 일요일 하루가 비용 1이며, 0이면 모든 작업이 한 주의 평일 안에서 시작하고 끝납니다."
    )
```

**4. Its default instance**, in `optimaru/maintenance_scheduling/constraints.py`: the import `from ._constraints.weekend_span_cost import WeekendSpanCost`, `weekend_span_cost = WeekendSpanCost()` with the other instances, that instance in `_DEFAULTS` before `crew_conflict_cost`, and both names in `__all__`. `list_constraints()` reports the per-job constraints first and the two globals last, and `_DEFAULTS` keeps that order.

Build and use it:

```sh
export OPTIMARU_USE_CASES=maintenance_scheduling
uv sync                                    # rebuilds optimaru.maintenance_scheduling._core
```

```python
from optimaru.maintenance_scheduling.constraints import WeekendSpanCost

others = [spec for spec in get_constraints() if spec.name != "weekend_span_cost"]
picks = [*others, WeekendSpanCost(weight=10)]
config = mnt.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = mnt.solve(mnt.generate_demo_data("LARGE", 20_454), config=config, constraints=picks)
print(sum(mnt.constraint_costs(result, picks)["weekend_span_cost"]["costs"]))
```

This prints 56. A default solve of the same length leaves 88, which is 44 weekends (0.20.0). At weight 10 a weekend day costs as much as ten days of finishing early.

## 3. Check it

**Cases worked out by hand**, in `tests/maintenance_scheduling/cpp/mnt_plugin_test.cpp`. One in `verifyPartialAssemblies()`:

```cpp
    {  // weekendSpanCost alone: 3 working days from a Thursday are Thu, Fri
        // and Mon, so the job stays open over one weekend: 2 days, at
        // weight 3.
        MaintenanceSchedule s = makeBase();
        addJob(s, 3);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(3, 0);  // DAY_1 + 3, a Thursday
        DecomposedCalculator calculator;
        calculator.emplace<WeekendSpanCost>(3.0);
        checkScore("weekendSpanCost alone (3 * 2)", scoreWith(calculator, s), 0, -6.0);
    }
```

And two in `verifyRawCostsByHand()`: six working days from a Wednesday cost 2 in their unit, five from a Monday cost 0.

```sh
cmake -B build -DOPTIMARU_USE_CASES=maintenance_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the seventh:

| File | What to add |
| --- | --- |
| `tests/maintenance_scheduling/cpp/mnt_plugin_test.cpp` | the counts of 6 in `verifyConstraintTotals()` and `verifyCatalog()`, and the new row before `crewConflictCost`. `rowIs()` expects a constraint that is on by default, so check the new row's fields directly (`!rows[4].default_enabled`) |
| `tests/maintenance_scheduling/test_constraint_specs.py` | the name, the instance and the `constraint_info()` row |
| `tests/maintenance_scheduling/test_parameter_costs.py` | the length of `get_constraints()` |
| [README.md](README.md) | the row in the constraint table, equal to `mnt.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
mnt.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here: at weight 0 a wrong value scores the same. Run it once more with the constraint picked twice (`WeekendSpanCost(weight=10), WeekendSpanCost(weight=1, exponent=2)`).

## 4. Make it cheaper per move

Most moves change one job, and most are rejected. The assembly prices such a change before it is made, and writes only what the search keeps.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-job terms | `PerJobConstraint` | one `jobCost` call for each of the two units | step 2 |
| a pair count over jobs that share a crew or a tag on a day | `DayOverlapConstraint` | the days of the job, times its tags | [`crew_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/crew_conflict_cost.hpp) |
| any other statistic across units | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | [The component](../../extending.md#2-the-component) |

- **Answer previews.** One constraint with a weight that cannot price a change before it is made sends every move back to being written and undone. The two bases here answer. A global of your own needs `supports_change_preview()` and `change_preview_cost(schedule, job, from_unit, to_unit)`, its total after the change; `overlapAfter()` in `common.hpp` is the example.
- **Compare jobs with a global, not with a unit's `cost()`.** Two jobs of one crew that start on different dates are in different units, so a unit constraint never sees their overlap.
- **Compute once per solve.** A term that walks a job's days or tags can be a table: build it in `on_reset()` and read it in `jobCost`.
- **Name the units it can charge.** `scoped_units()` returns them, and the engine skips the constraint on the others. The default, `nullptr`, means every unit.
- **Weight 0 is not free here.** The per-job constraints are priced as one group, a weight of 0 included. The cost is small: see [step 6](#6-measure).

## 5. Turn it on by default

Do this when every solve should use the constraint. `mnt_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 10.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/mnt/score/calculation/score_calculator.cpp`:

- include the header and add `constexpr auto kWeekendWeight = static_cast<std::int64_t>(WeekendSpanCost::kDefaultWeight);`
- add the weight and the level to the two `static_assert`s
- declare `std::int64_t weekendSpan = 0;` before the loop over the jobs in `score()`, and add this after the ideal-date terms:

```cpp
        // soft 7: the weekend days between the job's first and last working day.
        weekendSpan += endDate - startDate - job.durationInDays;
```

- add `+ kWeekendWeight * weekendSpan` to the sum in `score.soft`.

**3. What states a score at the defaults**, and changes with it

- `mnt_plugin_test.cpp`: the catalog row of step 3, and the assembly listed by hand in `verifyAssemblyBuilder()`.
- `mnt_test.cpp`: two hand-computed scores, "crewConflictCost overlap counts weekend days" and "endDate skips weekend (after)".
- `test_constraint_specs.py`: the `constraint_info()` row, and the weights in `test_weight_none_means_the_component_default`.
- The tables, the score formula and the counts in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model in [external-solver](https://github.com/optimaru/external-solver), `external_solver.maintenance_scheduling`, where the four date constraints share `_DateBoundaryPlugin` and the example is one more. Then the published results of [`benchmarks/maintenance-scheduling`](../../../benchmarks/maintenance-scheduling) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import get_constraints

steps = 2_000_000
for label, picked, guided in (
    ("default", None, True),
    ("default, unguided", None, False),
    ("picks", get_constraints(), True),
):
    config = mnt.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    if not guided:  # a solve with picks has no guided moves
        config.selection.window_value_probability = 0.0
        config.selection.hot_job_probability = 0.0
    schedule = mnt.generate_demo_data("LARGE", 20_454)
    start = time.perf_counter()
    result = mnt.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:18s} {steps / seconds / 1e6:5.2f} M steps/s  {result.score}")
```

The last two lines end on the same score: without the guided moves, the default solve is the solve with the default picks.

Measured on this instance (48 jobs, 5 crews, 80 start dates; optimaru 0.20.0, one thread of an Apple M4 Max, median of five runs):

| Solve | Million steps per second |
| --- | --- |
| default, six constraints | 5.24 |
| default, six constraints, unguided | 5.68 |
| picks, six constraints | 5.70 |
| picks, six + the example at weight 0 | 5.57 |
| picks, six + the example at weight 10 | 5.49 |
| default, seven constraints (step 5) | 5.22 |

**What it buys**: compare the scores at the same budget over several seeds, before and after.

```python
for seed in range(1, 6):
    result = mnt.solve(mnt.generate_demo_data("LARGE", 20_454), time_limit_seconds=5, random_seed=seed)
    print(seed, result.score)
```

Before step 5, pass your picks as `constraints=`; after it, compare two checkouts, each with its own build.

Against CP-SAT, after step 5 and with the constraint in the CP-SAT model: `uv run maintenance-scheduling-compare --seconds 10 --workers 8` in `benchmarks/maintenance-scheduling/cpsat` ([README](../../../benchmarks/maintenance-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/mnt/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `cpp/mnt/constraints.hpp` | include, `emplace` | | | the list in the comment |
| `_constraints/weekend_span_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/maintenance_scheduling/cpp/mnt_plugin_test.cpp` | | cases, counts | | catalog row, builder |
| `tests/maintenance_scheduling/test_constraint_specs.py`, `test_parameter_costs.py` | | lists, count | | defaults |
| `docs/use-cases/maintenance-scheduling/README.md`, `python.md` | | table row | | defaults, score |
| `cpp/mnt/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/maintenance_scheduling/cpp/mnt_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/maintenance-scheduling` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
