# Assembly-line balancing: adding a constraint, step by step

Add a constraint to assembly-line balancing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its ten constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | the raw total in the full recompute, hand cases, the reference scorer, the lists in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | nothing for the example |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `lateWorkCost`: each task's duration times the index of its station. It pulls work towards the first stations, and closes the empty stations a default solve leaves inside the line.

## How a line is scored

- The score is kept per **unit**. A unit is one station; its **members** are the tasks assigned to it. A move changes one or two tasks (`CloseStationMove`: the tasks of one station), so only the stations they leave and join are scored again.
- Every solve searches on an **assembly**, one component per constraint (`cpp/alb/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator` in `cpp/alb/score/calculation/score_calculator.cpp`: the constraints written out by hand. Tests check that both give the same score and the same raw totals.

## 1. Change a constraint that exists

```python
import json
from pathlib import Path

import optimaru.assembly_line_balancing as alb
from optimaru.assembly_line_balancing.constraints import FixedTaskStationsCost, UsedStationsCost, get_constraints
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingProblemModel

demo = json.loads(Path("tests/assembly_line_balancing/fixtures/web_demo.json").read_text())
line = AssemblyLineBalancingProblemModel.model_validate(demo)  # 12 tasks, cycle time 12
changed = {"used_stations_cost", "fixed_task_stations_cost", "different_station_pairs_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    UsedStationsCost(weight=10),                                       # heavier (default 1)
    FixedTaskStationsCost(level="soft"),                               # hard by default
]                                                                      # different_station_pairs_cost: dropped
result = alb.solve(line, time_limit_seconds=2, constraints=picks)      # a new, solved model
```

To try weights without solving again, score a finished line with other picks:

```python
from optimaru.assembly_line_balancing.constraints import score

raw = alb.constraint_costs(result, picks)  # raw cost of every constraint, per station
print(score(raw, picks))                   # the score those picks give this line
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): lateWorkCost — the work a line does late.
// A task on station s costs duration * s (stations count from 0, so work on
// the first station is free). Raw cost per station = s times the processing
// time of its tasks; 0 = every task on station 0. Minimizing it moves work
// towards the first stations, so the idle time ends up at the end of the line.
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

**2. The assembly**, `cpp/alb/constraints.hpp`: include the header and add one line to `forEachDefaultConstraint()`, before `WorkloadImbalanceCost`:

```cpp
    visit(std::make_unique<LateWorkCost>());
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/assembly_line_balancing/_constraints/late_work_cost.py`. A test looks for the word `Default:` in the docstring:

```python
from ..._constraint import Constraint


class LateWorkCost(Constraint):
    """Work placed late on the line: task duration times station index. Default: soft, weight 0 (opt-in)."""

    name = "late_work_cost"
    label_en = "Late work"
    label_ko = "뒤쪽 작업장 작업량"
    description_en = (
        "For each task: its duration times the index of its station, counted from 0. "
        "0 means every task is on the first station; a lower value means more of the work is done early on the line."
    )
    description_ko = (
        "작업마다 작업 시간에 배정된 작업장 번호(0부터 셉니다)를 곱해 더합니다. "
        "0이면 모든 작업이 첫 작업장에 있으며, 값이 작을수록 더 많은 작업이 라인 앞쪽에서 이루어집니다."
    )
```

**4. Its default instance**, in `optimaru/assembly_line_balancing/constraints.py`: the import `from ._constraints.late_work_cost import LateWorkCost`, `late_work_cost = LateWorkCost()` with the other instances, that instance in `_DEFAULTS` before `workload_imbalance_cost` (the order of edit 2), and both names in `__all__`, which stays sorted.

Build and use it, on the 100-task line of the benchmark:

```sh
export OPTIMARU_USE_CASES=assembly_line_balancing
uv sync                                    # rebuilds optimaru.assembly_line_balancing._core
```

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

This prints 15,722 units of late work on 18 stations, none of them empty. A default solve of the same length ends at 24,049 on 17 stations, spread over the first 63 (0.20.0). Even at weight 0.01 the late work can outweigh a station: seeds 2 to 5 kept 17.

## 3. Check it

**The raw total in the full recompute.** Tests compare the raw total of every constraint, on or off, with `RawCosts` (`cpp/alb/score/calculation/score_calculator.hpp`). Add a field `lateWorkCost` there, and one line in the loop over the tasks of `ScoreCalculator::rawCosts()`:

```cpp
        raw.lateWorkCost += task.duration * s;
```

**Cases worked out by hand.** Add the new total to the comments of the two fixtures in `tests/assembly_line_balancing/cpp/alb_fixtures.hpp` (23 on fixture H, 5 on fixture Z). Then, in `alb_plugin_test.cpp`, two cases in `verifyRawCostsByHand()`:

```cpp
    check(unit_costs(fixtureH(), "lateWorkCost") == V({0, 5, 0, 18}),
          "late work per station: [0, (3 + 2) * 1, 0, 6 * 3]");
```

```cpp
    AssemblyLineBalancingProblem front = fixtureZ();
    for (Task& t : front.tasks) t.station = 0;
    check(unit_costs(front, "lateWorkCost") == V({0, 0, 0, 0}),
          "late work zero: every task on station 0");
```

and one in `verifyOverrides()`:

```cpp
    check(sameScore(scoreWith(defaultConstraints().weight("lateWorkCost", 2), fixtureH()),
                    Score{-10, -49.0}),
          "late work weight 2: -3 - 2 * 23 = -49soft");
```

In `alb_test.cpp`, `verifyConstraints()` checks the full recompute: `h.lateWorkCost == 23`, 5 on fixture Z, 0 with no task assigned.

```sh
cmake -B build -DOPTIMARU_USE_CASES=assembly_line_balancing && cmake --build build -j
ctest --test-dir build --output-on-failure        # alb_test, alb_plugin_test, the engine tests
uv run pytest -q tests/assembly_line_balancing tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the eleventh:

| File | What to add |
| --- | --- |
| `tests/assembly_line_balancing/cpp/alb_fixtures.hpp` | the name in `kNames` (same order as the assembly) and in `namedTotals()` |
| `tests/assembly_line_balancing/cpp/alb_plugin_test.cpp` | in `verifyCatalog()`: the count of 10 and the row `rowIs<LateWorkCost>(rows[9], "lateWorkCost", L::Soft, 0, false)`, the workload row becoming `rows[10]`; in `verifyRawCostsByHand()`: 5 for late work in the loop over fixture Z |
| `tests/assembly_line_balancing/test_constraint_specs.py` | `NAMES`, `INSTANCES`, the row of `test_constraint_info_reports_the_cpp_defaults`, the weight in `test_weight_none_means_the_component_default`, the costs in `test_constraint_costs_match_every_constraint_by_hand` |
| `tests/assembly_line_balancing/test_assembly_line_balancing.py` | the total in `test_zoning_and_station_domain_costs_match_manual_values` |
| [README.md](README.md) | the row in the constraint table, equal to `alb.constraint_info()` |

**The reference scorer.** `reference_assembly_line_balancing.py`, beside the tests, is a second implementation in plain Python, and `test_reference_parity.py` compares every total with it. Write the constraint there independently: its name in `REFERENCE_NAMES` and `ENGINE_NAME`, `(False, 0.0)` in `REFERENCE_DEFAULTS`, its list in `constraint_costs()`, and its total in `test_fixture_h_matches_the_hand_calculation`. The reference also scores unassigned tasks, so use `duration * max(0, station)`.

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
alb.solve(generated_line(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

**The texts.** The constraints are also listed in `_core.pyi`, the docstring of `constraints.py`, the comments of `constraints.hpp` and `score/constraint/common.hpp`, and `benchmarks/assembly-line-balancing/README.md`.

## 4. Make it cheaper per move

For every constraint, a move costs one call for the station a task leaves and one for the station it joins. What that call costs depends on the base:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-task terms | `PerTaskConstraint` | one `taskCost` call | step 2 |
| a sum over pairs of tasks on one station | `AlbUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | the pairs of the moved task | [`different_station_pairs_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/different_station_pairs_cost.hpp) |
| read off the whole station (a cap on the load) | `AlbUnitConstraint` with `cost()` | one pass over the tasks of the station | [`station_capacity_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/station_capacity_cost.hpp) |
| anything that spans stations | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | [`used_stations_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/used_stations_cost.hpp), [`workload_imbalance_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/workload_imbalance_cost.hpp) |

The example is in the first row and has nothing left to cut.

- **Write the delta.** With `cost()` alone the engine recomputes the whole station on every change. `delta_cost()`, announced by `supports_delta()`, returns what one task adds given the others. It must equal `cost(with the task) - cost(without it)` exactly.
- **Check a delta with `exponent=2` too.** An error that is the same on the station left and the station joined cancels in the total, so `full_assert` sees it only with an exponent other than 1.
- **Weight 0 costs nothing** for a unit constraint. A global at weight 0 is still sent every change, unless it declares that only its own `cost()` reads what it keeps, and that `reset()` rebuilds all of it:

```cpp
    bool idle_at_weight_zero() const override { return true; }
```

- **Say which stations it can charge.** `scoped_units()` returns them, and the engine skips the others. [`max_stations_cost.hpp`](../../../optimaru/assembly_line_balancing/cpp/alb/score/constraint/max_stations_cost.hpp) builds the list in `on_reset()`, which runs when a solve starts. `clip=False` then charges those stations only, and `constraint_costs()` lists them as `units`.
- **Prepare lookups once.** `ScoreCalculator::prepare()` derives what several constraints read (`arcsOut`, `pairsOf`, `forbiddenSorted`, ...) before the search. Search a list of facts there or in `on_reset()`, not per move.

## 5. Put it on the default path

Do this when every solve should use the constraint. `alb_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/alb/score/calculation/score_calculator.cpp`. The raw total is there since step 3. Include the header, add the constraint to the two `static_assert`s (a whole weight, the soft level), and add `weightOf<LateWorkCost>() * raw.lateWorkCost` to the soft sum of `ScoreCalculator::score()`.

**3. The reference scorer.** Its default for the constraint becomes `(False, 1.0)`.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `alb_test.cpp`, `alb_plugin_test.cpp` (and its catalog row) and the Python tests (`test_assembly_line_balancing.py`, `test_constraint_specs.py`, `test_reference_parity.py`, `test_solve.py`).
- The score formula and the defaults in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.assembly_line_balancing` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/assembly-line-balancing`](../../../benchmarks/assembly-line-balancing) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives. Its own parity test asks for the constraint from step 2 on.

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

All three lines must end on the same score: they make the same moves. If they differ after a change, the default assembly and the picks no longer agree.

Measured on the 100-task line (optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of five runs). A constraint with a weight changes which moves are taken, so compare those rows loosely.

| Assembly | Million steps per second |
| --- | --- |
| default solve, nine constraints | 2.10 |
| picks, the same nine | 2.12 |
| picks, `get_constraints()` (`workload_imbalance_cost` at weight 0) | 2.11 |
| picks, nine and the example at weight 0.01 | 2.00 |
| picks, nine and `workload_imbalance_cost` at weight 0.01 | 1.07 |
| default solve, ten constraints (step 5) | 1.98 |

`workload_imbalance_cost` updates an ordered set on every change. That is what a global with a costly update does to every move.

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
| `cpp/alb/constraints.hpp` | include, `visit` | the list in its comment | | the default in that list |
| `_constraints/late_work_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | lists in the docstring | | defaults in the docstrings |
| `cpp/alb/score/calculation/score_calculator.hpp`, `cpp/alb/score/calculation/score_calculator.cpp` | | `RawCosts`, the raw total | | the weight in `score()` |
| `tests/assembly_line_balancing/cpp/alb_fixtures.hpp` | | names, totals | | |
| `tests/assembly_line_balancing/cpp/alb_plugin_test.cpp`, `alb_test.cpp` | | cases, counts | | expected scores |
| `tests/assembly_line_balancing/test_constraint_specs.py`, `test_assembly_line_balancing.py` | | lists | | expected scores |
| `tests/assembly_line_balancing/test_solve.py` | | | | expected scores |
| `tests/assembly_line_balancing/reference_assembly_line_balancing.py`, `test_reference_parity.py` | | the constraint, weight 0 | | weight, expected score |
| `cpp/alb/score/constraint/common.hpp`, `_core.pyi` | | counts and lists in the comments | | |
| `__init__.py`, `_core.pyi`, `cpp/alb/model/domain.hpp` | | | | the score formula |
| `docs/use-cases/assembly-line-balancing/README.md`, `python.md` | | table row | | defaults |
| external-solver, `benchmarks/assembly-line-balancing` | | the count in its README | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
