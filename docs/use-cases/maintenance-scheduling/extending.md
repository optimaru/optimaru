# Maintenance scheduling: adding a constraint, step by step

Add a constraint to maintenance scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `weekendSpanCost`: the Saturdays and Sundays between the first and the last working day of a job.

## How a schedule is scored

- The score is kept per **unit**: one `crewDate`, that is, one start date of one crew ([Model](README.md#model)). Its **members** are the jobs placed there. An unassigned job is in no unit and scores nothing.
- A move changes one or two jobs, so only the units they leave and join are scored again.
- Every solve searches on an assembly of the components in `cpp/mnt/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/calculation/score_calculator.cpp), scores a finished schedule with the same components, built from nothing. The tests compare the incremental score with it.
- A solve with `constraints=` runs without the [guided moves](README.md#how-it-searches), so it takes another path than a default solve.

## 1. Change a constraint that exists

```python
import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import AfterIdealEndDateCost, TagConflictCost, get_constraints

schedule = mnt.generate_demo_data("LARGE")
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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

[`score/constraint/common.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp) has two bases:

| The constraint | Base | You write | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per job, from the job and its days | `PerJobConstraint` | `jobCost(job, days)` | [`before_ideal_end_date_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/before_ideal_end_date_cost.hpp) |
| jobs that share an owner (a crew, a tag) on the same day | `DayOverlapConstraint<Days>` | the constructor, for crews (`CrewDays`) and tags (`TagDays`); for another owner, a context like them | [`tag_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/tag_conflict_cost.hpp) |

Anything else is the engine's `UnitConstraint` or `GlobalConstraint` directly ([The component](../../adding-a-cost.md#2-the-component)). `days` is the `[start, end)` run of calendar days the job covers.

**1. The component**, `optimaru/maintenance_scheduling/cpp/mnt/score/constraint/weekend_span_cost.hpp`:

```cpp
#ifndef MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP
#define MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Off by default (weight 0). Weekend days the jobs of a (start date, crew) cell stay open across:
//
//   cost(cell) = sum over its jobs of (calendar days - working days)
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

**2. The Python spec**, `optimaru/maintenance_scheduling/_constraints/weekend_span_cost.py`:

```python
from ..._constraint import Constraint


class WeekendSpanCost(Constraint):
    """Weekend days a job stays open across. Default: soft, weight 0 (off)."""

    name = "weekend_span_cost"
    label_en = "Jobs open over a weekend"
    label_ko = "주말에 걸친 작업"
    description_en = (
        "Weekend days between the first and the last working day of an assigned job, summed over the "
        "jobs. One unit of cost is one Saturday or Sunday a job stays open across; 0 means every job "
        "starts and ends within one working week."
    )
    description_ko = (
        "배정된 작업마다 첫 작업일과 마지막 작업일 사이에 있는 토요일과 일요일의 수를 더합니다. "
        "하루가 비용 1이며, 0이면 모든 작업이 한 주의 평일 안에서 시작하고 끝납니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it:

```sh
export OPTIMARU_USE_CASES=maintenance_scheduling
uv sync                                    # rebuilds optimaru.maintenance_scheduling._core
```

The build also rewrites `optimaru/maintenance_scheduling/_catalog.py`, which imports the class and makes its instance `weekend_span_cost`. Commit that file with yours.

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

**A test file of its own**, `tests/maintenance_scheduling/test_weekend_span_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""weekend_span_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import WeekendSpanCost, get_constraints, score

OTHERS = [spec for spec in get_constraints() if spec.name != "weekend_span_cost"]
MONDAY = 20458  # 2026-01-05


def schedule_of(*jobs):
    """One crew over four weeks; every job is (working days, its start as a number of weekdays from Monday)."""
    schedule = mnt.MaintenanceSchedule(
        MONDAY,
        MONDAY + 28,
        [mnt.Crew("1", "Alpha crew")],
        [mnt.Job(str(i), f"Job {i}", duration) for i, (duration, _) in enumerate(jobs)],
    )
    schedule.set_assignment([-1 if start is None else schedule.crew_date_of(start, 0) for _, start in jobs])
    return schedule


@pytest.mark.parametrize(
    ("duration", "start", "days"),
    [
        (5, 0, 0),  # Monday to Friday
        (3, 3, 2),  # Thursday, Friday, Monday
        (6, 2, 2),  # Wednesday to the next Wednesday
        (11, 0, 4),  # two weekends
        (11, None, 0),  # not placed
    ],
)
def test_the_cost_by_hand(duration, start, days):
    costs = mnt.constraint_costs(schedule_of((duration, start)))["weekend_span_cost"]["costs"]
    assert sum(costs) == days


def test_it_counts_once_it_has_a_weight():
    raw = mnt.constraint_costs(schedule_of((3, 3)))
    assert score(raw) == (0, 0)
    assert score(raw, [*OTHERS, WeekendSpanCost(weight=10)]) == (0, -20)


def test_a_solve_keeps_the_score_right():
    config = mnt.SolverConfig()
    config.stop.step_limit = 2_000
    schedule = schedule_of((3, None), (2, None), (4, None))
    mnt.solve(schedule, config=config, constraints=[*OTHERS, WeekendSpanCost(weight=10)], full_assert=True)
    assert (schedule.score.hard, schedule.score.soft) == (0, 0)  # no job has to stay open over a weekend
```

```sh
uv run pytest -q tests/maintenance_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=maintenance_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure        # mnt_test and mnt_plugin_test
```

The other tests find the new constraint by themselves. `mnt_plugin_test` walks at random with every constraint at a weight and compares the score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `mnt.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/maintenance_scheduling/reference_maintenance_scheduling.py`, after your pull request.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
mnt.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does: at weight 0 a wrong value scores the same. Run it once more with the constraint picked twice (`WeekendSpanCost(weight=10), WeekendSpanCost(weight=1, exponent=2)`).

## 4. Make it cheaper per move

The assembly prices a change of one job before it is made, and writes only what the search keeps.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-job terms | `PerJobConstraint` | one `jobCost` call for each of the two units | step 2 |
| a pair count over jobs that share a crew or a tag on a day | `DayOverlapConstraint` | the days of the job, times its tags | [`crew_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/crew_conflict_cost.hpp) |
| any other statistic across units | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | [The component](../../adding-a-cost.md#2-the-component) |

- **Answer previews.** One constraint with a weight that cannot price a change before it is made sends every move back to being written and undone. The two bases here answer. A global of your own needs `supports_change_preview()` and `change_preview_cost(schedule, job, from_unit, to_unit)`, its total after the change; `overlapAfter()` in `common.hpp` is the example.
- **Compare jobs with a global, not with a unit's `cost()`.** Two jobs of one crew that start on different dates are in different units, so a unit constraint never sees their overlap.
- **Compute once per solve.** A term that walks a job's days or tags can be a table: build it in `on_reset()` and read it in `jobCost`.
- **Weight 0 is not free here.** The per-job constraints are priced as one group, a weight of 0 included. The cost is small: see [step 6](#6-measure).

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 10.0;`. What states a score at the defaults changes with it:

- Expected scores in `mnt_test.cpp`, `mnt_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off.
- The independent scorer, `tests/maintenance_scheduling/reference_maintenance_scheduling.py`, which the tests compare the default score with.
- The tables and the score formula in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/maintenance-scheduling`](../../../benchmarks/maintenance-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Against CP-SAT, after step 5: `uv run maintenance-scheduling-compare --seconds 10 --workers 8` in `benchmarks/maintenance-scheduling/cpsat` ([README](../../../benchmarks/maintenance-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/mnt/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/maintenance_scheduling/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/maintenance-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/maintenance_scheduling/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/maintenance-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
