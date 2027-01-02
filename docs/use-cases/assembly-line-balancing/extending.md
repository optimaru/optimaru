# Assembly-line balancing: adding a constraint, step by step

Add a constraint to assembly-line balancing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | nothing for the example |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `lateWorkCost`: each task's duration times the index of its station. It pulls work towards the first stations, and closes the empty stations a default solve leaves inside the line.

## How a line is scored

- The score is kept per **unit**. A unit is one station; its **members** are the tasks assigned to it. A move changes one or two tasks (`CloseStationMove`: the tasks of one station), so only the stations they leave and join are scored again.
- Every solve searches on an **assembly**, one component per constraint (`cpp/alb/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in `cpp/alb/score/calculation/score_calculator.cpp`, scores a finished line with the same components, built from nothing. The tests compare the incremental score with it.

## 1. Change a constraint that exists

```python
import json
from pathlib import Path

import optimaru.assembly_line_balancing as alb
from optimaru.assembly_line_balancing.constraints import FixedTaskStationsCost, UsedStationsCost, get_constraints
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingProblemModel

demo = json.loads(Path("tests/assembly_line_balancing/fixtures/web_demo.json").read_text())
line = AssemblyLineBalancingProblemModel.model_validate(demo)  # 12 tasks, cycle time 12
changed = {"used_stations_cost", "fixed_task_stations_cost", "forbidden_task_stations_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    UsedStationsCost(weight=10),                                       # heavier (default 1)
    FixedTaskStationsCost(level="soft"),                               # hard by default
]                                                                      # forbidden_task_stations_cost: dropped, no task has any
result = alb.solve(line, time_limit_seconds=2, constraints=picks)      # a new, solved model
```

To try weights without solving again, score a finished line with other picks:

```python
from optimaru.assembly_line_balancing.constraints import score

raw = alb.constraint_costs(result, picks)  # raw cost of every constraint, per station
print(score(raw, picks))                   # the score those picks give this line
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/common.hpp) by what the constraint is:

| The constraint is | Base | You write |
| --- | --- | --- |
| a sum of one term per task, read off the task and its station | `PerTaskConstraint` | `taskCost(problem, station, task)` |
| a cost per station that is no such sum (a cap on the load, pairs of tasks) | `AlbUnitConstraint` | `cost(problem, station, members)` |
| one number across stations (precedences, groups, a count, a range) | `MemberChangeGlobalConstraint` | `reset()`, `on_member_changed()`, `cost()` |

The exponent, offset and clip of a pick shape each station's cost for the first two kinds, and the one total for the third.

**1. The component**, `optimaru/assembly_line_balancing/cpp/alb/score/constraint/late_work_cost.hpp`:

```cpp
#ifndef ALB_SCORE_CONSTRAINT_LATE_WORK_COST_HPP
#define ALB_SCORE_CONSTRAINT_LATE_WORK_COST_HPP

#include "alb/score/constraint/common.hpp"

namespace alb {

// Off by default (weight 0). Work done late on the line. Per station: its index, counted from 0,
// times the summed duration of its tasks. A weight moves work towards the first stations, so the
// idle time ends up at the end of the line.
struct LateWorkCost final : PerTaskConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LateWorkCost(double weight = kDefaultWeight)
        : PerTaskConstraint("lateWorkCost", weight, kDefaultLevel) {}
    double taskCost(const AssemblyLineBalancingProblem& problem, int station,
                    int task) const override {
        return static_cast<double>(problem.tasks[task].duration * station);
    }
};

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_LATE_WORK_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `late_work_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`: this use case has no medium level.
- A hard constraint returns whole numbers: hard contributions are rounded per station.

**2. The Python spec**, `optimaru/assembly_line_balancing/_constraints/late_work_cost.py`. A test looks for the word `Default:` in the docstring:

```python
from ..._constraint import Constraint


class LateWorkCost(Constraint):
    """Work done late on the line: task duration * station index. Default: soft, weight 0 (off)."""

    name = "late_work_cost"
    label_en = "Late work"
    label_ko = "뒤쪽 작업장 작업량"
    description_en = (
        "For each task: its duration times the index of its station, counted from 0. "
        "0 means every task is on the first station; a lower value means more of the work is done early on the line."
    )
    description_ko = (
        "작업마다 작업 시간에 배정된 작업장 번호(0부터 시작)를 곱해 더합니다. "
        "0이면 모든 작업이 첫 작업장에 있고, 값이 작을수록 라인 앞쪽에서 처리하는 작업이 많습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it, on the 100-task line of the benchmark:

```sh
export OPTIMARU_USE_CASES=assembly_line_balancing
uv sync                                    # rebuilds optimaru.assembly_line_balancing._core
```

The build also rewrites `optimaru/assembly_line_balancing/_catalog.py`, which imports the class and makes its instance `late_work_cost`. Commit that file with yours.

```python
import random

from optimaru.assembly_line_balancing.constraints import LateWorkCost


def generated_line(task_count=100, cycle_time=120, seed=2):
    """The "large" line of benchmarks/assembly-line-balancing: a layered precedence graph, no zoning."""
    rng = random.Random(seed)
    tasks = [
        alb.Task(f"T{index + 1:04d}", rng.randint(20, 60) if rng.random() < 0.2 else rng.randint(1, 30))
        for index in range(task_count)
    ]
    arcs = [
        alb.Precedence(rng.randrange(max(0, task - 12), task), task)
        for task in range(1, task_count)
        for _ in range(rng.choice([0, 1, 1, 2, 3]))
    ]
    return alb.AssemblyLineBalancingProblem(cycle_time, tasks, arcs)


others = [spec for spec in get_constraints() if spec.name != "late_work_cost"]
picks = [*others, LateWorkCost(weight=0.01)]  # a hundredth of a station per unit of late work
config = alb.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
line = generated_line()
alb.solve(line, config=config, constraints=picks)  # a compiled problem is solved in place
late = sum(alb.constraint_costs(line, picks)["late_work_cost"]["costs"])
print(late, line.stations_used(), len(line.station_loads()))
```

This prints 15,161 units of late work on 17 stations, none of them empty. A default solve of the same length ends at 24,049, also on 17 stations, but spread over the first 63 (0.22.0). At a higher weight the late work can outweigh a station.

## 3. Check it

**A test file of its own**, `tests/assembly_line_balancing/test_late_work_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""late_work_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.assembly_line_balancing as alb
from optimaru.assembly_line_balancing.constraints import LateWorkCost, get_constraints

from .._settings import step_limited


def line(durations):
    tasks = [alb.Task(f"t{index}", duration) for index, duration in enumerate(durations)]
    arcs = [alb.Precedence(index, index + 1) for index in range(len(tasks) - 1)]
    return alb.AssemblyLineBalancingProblem(8, tasks, arcs)


@pytest.mark.parametrize(
    ("stations", "costs"),
    [
        ([1, 1, 3], [0, 5, 0, 18]),  # (3 + 2) * 1 and 6 * 3
        ([0, 0, 0], [0, 0, 0]),
        ([-1, -1, -1], [0, 0, 0]),
    ],
)
def test_the_cost_by_hand(stations, costs):
    problem = line([3, 2, 6])
    problem.set_assignment(stations)
    assert alb.constraint_costs(problem, [LateWorkCost(weight=5)])["late_work_cost"]["costs"] == costs


@pytest.mark.parametrize("exponent", [1, 2])
def test_a_solve_keeps_the_score_right(exponent):
    others = [spec for spec in get_constraints() if spec.name != "late_work_cost"]
    picks = [*others, LateWorkCost(weight=1, exponent=exponent)]
    problem = line([3, 2, 6, 4, 1, 5, 2, 7, 3, 4])
    alb.solve(problem, config=step_limited(alb, 5_000), constraints=picks, full_assert=True)
    assert problem.score.hard == 0
```

The exponent of 2 matters: an error that is the same on the station a task leaves and on the one it joins cancels in the total at exponent 1.

```sh
uv run pytest -q tests/assembly_line_balancing tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=assembly_line_balancing && cmake --build build -j
ctest --test-dir build --output-on-failure        # alb_test, alb_plugin_test, the engine tests
```

The other tests find the new constraint by themselves. `alb_plugin_test` walks at random with every constraint at a weight and compares each total with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `alb.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/assembly_line_balancing/reference_assembly_line_balancing.py`, after your pull request.

**On a line of your own**, solve with every score checked the same way. A difference raises `RuntimeError` ("Score corruption: ..."):

```python
alb.solve(generated_line(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

For every constraint, a move costs one call for the station a task leaves and one for the station it joins. What that call costs depends on the base:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-task terms | `PerTaskConstraint` | one `taskCost` call | step 2 |
| a sum over pairs of tasks on one station | `AlbUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | the pairs of the moved task | [`different_station_pairs_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/different_station_pairs_cost.hpp) |
| read off the whole station (a cap on the load) | `AlbUnitConstraint` with `cost()` | one pass over the tasks of the station | [`station_capacity_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/station_capacity_cost.hpp) |
| anything that spans stations | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | [`used_stations_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/used_stations_cost.hpp), [`workload_imbalance_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/workload_imbalance_cost.hpp) |

The example is in the first row and has nothing left to cut.

- **Write the delta.** With `cost()` alone the engine recomputes the whole station on every change. `delta_cost()` returns what one task adds given the others: exactly `cost(with the task) - cost(without it)`.
- **Check a delta with `exponent=2` too**, as the test of step 3 does.
- **Weight 0 costs nothing** for a unit constraint. A global is still sent every change, unless it declares `idle_at_weight_zero()`:

```cpp
    bool idle_at_weight_zero() const override { return true; }
```

- **Say which stations it can charge.** `scoped_units()` returns them, and the engine skips the others. [`max_stations_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/max_stations_cost.hpp) builds the list in `on_reset()`. `clip=False` then charges those stations only, and `constraint_costs()` lists them as `units`.
- **Prepare lookups once.** `ScoreCalculator::prepare()` derives what several constraints read (`arcsOut`, `pairsOf`, `forbiddenSorted`, ...) before the search. Search a list of facts there or in `on_reset()`, not per move.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `tests/assembly_line_balancing/cpp/` and in the Python tests.
- The independent scorer of step 3: the tests fail until it has the constraint.
- The score formula and the defaults in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings.
- The published results of [`benchmarks/assembly-line-balancing`](../../../benchmarks/assembly-line-balancing) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

At weight 1 a unit of late work counts as much as a station. A default that must never cost a station needs a higher weight on `usedStationsCost`.

## 6. Measure

**Steps per second**: the same number of steps and one seed, on the line of step 2.

```python
import time

catalog = {row.name: row for row in alb.constraint_info()}
enabled = [spec for spec in get_constraints() if catalog[spec.name].default_enabled]
steps = 2_000_000
for label, picked in (("default path", None), ("assembly", enabled), ("get_constraints()", get_constraints())):
    line = generated_line()
    config = alb.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.process_time()  # CPU time: one thread, so other work on the machine counts less
    alb.solve(line, config=config, constraints=picked)
    seconds = time.process_time() - start
    print(f"{label:18s} {steps / seconds / 1e6:5.2f} M steps/s  {line.score}")
```

All three lines must end on the same score. If they differ after a change, the default assembly and the picks no longer agree.

Measured on the 100-task line (optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of five runs). A constraint with a weight changes which moves are taken, so compare those rows loosely.

| Assembly | Million steps per second |
| --- | --- |
| default solve | 2.10 |
| picks, the defaults with a weight | 2.12 |
| picks, `get_constraints()` (`workload_imbalance_cost` at weight 0) | 2.11 |
| picks, the defaults and the example at weight 0.01 | 2.00 |
| picks, the defaults and `workload_imbalance_cost` at weight 0.01 | 1.07 |
| the example on by default (step 5) | 1.98 |

`workload_imbalance_cost` updates an ordered set on every change, which about halves the rate.

**What it buys**: compare the results at the same budget over several seeds, before and after.

```sh
cd benchmarks/assembly-line-balancing/cpsat
export OPTIMARU_USE_CASES=assembly_line_balancing   # without it, uv run rebuilds every use case
uv sync
uv run python -m assembly_line_balancing_cpsat.benchmark --solver engine --seconds 10 --seed 1
uv run python -m assembly_line_balancing_cpsat.benchmark --seconds 10      # against CP-SAT
```

Both commands use the default constraints, so they measure a constraint after step 5. To compare stations, read `stations_used()` as in step 2. For the public archive see the benchmark's [README](../../../benchmarks/assembly-line-balancing/README.md).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/alb/score/constraint/<subject>_cost.hpp` | new | | | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/assembly_line_balancing/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/assembly-line-balancing/README.md`, `CHANGELOG.md` | | a row, a line | | defaults, score formula |
| the other tests in `tests/assembly_line_balancing/` | | | | expected scores, the reference |
| `benchmarks/assembly-line-balancing` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
