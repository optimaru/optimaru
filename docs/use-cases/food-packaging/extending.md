# Food packaging: adding a constraint, step by step

Add a constraint to food packaging in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, one field of the shared walk |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `beforeIdealEndTimeCost`: the minutes a job is done before its ideal end time, the mirror of `afterIdealEndTimeCost`. What is packaged early has to be stored until it is due.

## How a schedule is scored

- The score is kept per **unit**. A unit is one list, a line or the unassigned pool; its **members** are its jobs in production order. A move changes one or two lists, and only those are scored again, each as a whole.
- Every solve searches on an **assembly**, one component per constraint (`cpp/fp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- They read one shared context, `LineTimes` ([`line_times.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/line_times.hpp)): one walk of a changed line gives each what it needs, from the first job that is not where it was.
- Before a move is made, the engine asks what the changed lines would cost (a **move preview**). A rejected move is never written.
- `calculate_score` builds the same default assembly from nothing. The tests compare the score kept move by move with such a fresh one.
- `tests/food_packaging/cpp/fp_reference.hpp` counts the default score a second way, without the components. `fp_plugin_test` compares the default assembly with it on random plans.

## 1. Change a constraint that exists

```python
import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import AfterIdealEndTimeCost, UnassignedJobsCost, get_constraints

schedule = fp.generate_demo_data()
changed = {"after_ideal_end_time_cost", "unassigned_jobs_cost", "operator_cleaning_conflict_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    AfterIdealEndTimeCost(weight=3),                                    # heavier (default 1)
    UnassignedJobsCost(level="hard"),                                   # medium by default
]                                                                       # operator_cleaning_conflict_cost: dropped
fp.solve(schedule, time_limit_seconds=10, constraints=picks)            # solves the schedule in place
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.food_packaging.constraints import score

raw = fp.constraint_costs(schedule, picks)  # raw cost of every constraint, per line
print(score(raw, picks))                    # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick what to build on, in [`score/constraint/common.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/common.hpp):

| The constraint | Build on | You write | Example to copy |
| --- | --- | --- | --- |
| reads the jobs of one line and their times | `detail::PerLineConstraint` and `detail::walkChain()` | `cost()` with a callback per job | below |
| spans lines, or counts the jobs on no line | `detail::LineTimesGlobal` | `reset()`, `on_unit_changed()`, `cost()`, and the two preview functions of [step 4](#4-make-it-cheaper-per-move) | [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |

**1. The component**, `optimaru/food_packaging/cpp/fp/score/constraint/before_ideal_end_time_cost.hpp`:

```cpp
#ifndef FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP
#define FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Off by default (weight 0). Minutes before the ideal end time: mirrors afterIdealEndTimeCost.
// Per line: the sum over its jobs of max(0, idealEndTime - end).
struct BeforeIdealEndTimeCost final : detail::PerLineConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BeforeIdealEndTimeCost(double weight = kDefaultWeight)
        : detail::PerLineConstraint("beforeIdealEndTimeCost", weight, kDefaultLevel) {}
    double cost(const PackagingSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(schedule, unit)) return 0.0;
        std::int64_t early = 0;
        detail::walkChain(schedule, unit, members,
                          [&](int jobIndex, Minutes /*startCleaning*/, Minutes /*startProduction*/,
                              Minutes end) {
                              const Job& job = schedule.jobs[jobIndex];
                              if (end < job.idealEndTime) early += job.idealEndTime - end;
                          });
        return static_cast<double>(early);
    }
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP
```

Rules for the component:

- `cost()` reads the line from `members`, not from the schedule: a preview asks for a list the schedule does not hold yet.
- `members` is neither the whole line nor a list of job indexes: the pinned jobs are hidden and the rest is numbered by the engine. `detail::walkChain()` takes it as it comes, walks the pinned jobs first, and hands the callback job indexes with the cleaning start, production start and end.
- Do not read `Job::endDateTime` and the other derived fields: the search does not keep them up to date.
- `PerLineConstraint` never asks for the pool.
- The name given to the base is the struct name with a lower-case first letter. Python derives `before_ideal_end_time_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level: a medium weight does not carry the 10^10 (`kMediumFold` in `domain.hpp` does).
- A hard constraint returns whole numbers: hard contributions are rounded per line.

**2. The Python spec**, `optimaru/food_packaging/_constraints/before_ideal_end_time_cost.py`:

```python
from ..._constraint import Constraint


class BeforeIdealEndTimeCost(Constraint):
    """Minutes by which jobs end before their ideal end time. Default: soft, weight 0 (off)."""

    name = "before_ideal_end_time_cost"
    label_en = "Job done before its ideal end time"
    label_ko = "이상적 종료 시각보다 이른 종료"
    description_en = (
        "Minutes by which an assigned job ends before its ideal end time (ideal_end_time), summed "
        "over the jobs of every line. One unit of cost is one minute early; 0 means no assigned job "
        "ends before its ideal time."
    )
    description_ko = (
        "라인에 배정된 작업이 이상적 종료 시각(ideal_end_time)보다 일찍 끝난 시간(분)을 모두 더합니다. "
        "1분이 비용 1이며, 0이면 이상적 종료 시각보다 일찍 끝나는 작업이 없습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and is asked on no move.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=food_packaging
uv sync                                    # rebuilds optimaru.food_packaging._core
```

The build also rewrites `optimaru/food_packaging/_catalog.py`, which imports the class and makes its instance `before_ideal_end_time_cost`. Commit that file with yours.

```python
from optimaru.food_packaging.constraints import BeforeIdealEndTimeCost

others = [spec for spec in get_constraints() if spec.name != "before_ideal_end_time_cost"]
picks = [*others, BeforeIdealEndTimeCost(weight=1000)]
config = fp.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
schedule = fp.generate_demo_data()
fp.solve(schedule, config=config, constraints=picks)
print(sum(fp.constraint_costs(schedule, picks)["before_ideal_end_time_cost"]["costs"]))
```

On the demo plant this prints 72,795 minutes. A default solve of the same length leaves it at 185,821. The price is on the same soft level: the squared makespans grow from 97 to 150 million (0.20.0).

## 3. Check it

**A test file of its own**, `tests/food_packaging/test_before_ideal_end_time_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""before_ideal_end_time_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import BeforeIdealEndTimeCost, get_constraints, score


def schedule(ideal_ends, lines=((0, 1), ())):
    """Jobs of 200 and 150 minutes of one product, so without cleaning; every line starts at minute 0."""
    jobs = [
        fp.Job(str(i), f"job{i}", 0, duration, 0, ideal, 10_000)
        for i, (duration, ideal) in enumerate(zip((200, 150), ideal_ends))
    ]
    packed = [fp.Line(str(i), f"Line {i}", 0, i, list(line)) for i, line in enumerate(lines)]
    operators = [fp.Operator("A"), fp.Operator("B")]
    return fp.PackagingSchedule(0, 10_000, [fp.Product("1", "Product")], [0], operators, packed, jobs)


def raw(problem):
    return fp.constraint_costs(problem)["before_ideal_end_time_cost"]["costs"]


@pytest.mark.parametrize(
    ("ideal_ends", "cost"),
    [
        ((500, 400), 300 + 50),  # they end at 200 and 350
        ((100, 400), 50),  # late is not early
        ((200, 350), 0),
    ],
)
def test_the_cost_by_hand(ideal_ends, cost):
    assert raw(schedule(ideal_ends)) == [cost, 0, 0]  # the two lines, then the unassigned jobs


def test_it_counts_once_it_has_a_weight():
    costs = fp.constraint_costs(schedule((500, 400)))
    others = [spec for spec in get_constraints() if spec.name != "before_ideal_end_time_cost"]
    picks = [*others, BeforeIdealEndTimeCost(weight=3)]
    assert score(costs, picks).soft == score(costs, others).soft - 3 * 350


def test_a_solve_keeps_the_score_right():
    problem = schedule((200, 350), lines=((), ()))
    config = fp.SolverConfig()
    config.stop.step_limit = 5_000
    others = [spec for spec in get_constraints() if spec.name != "before_ideal_end_time_cost"]
    fp.solve(problem, config=config, constraints=[*others, BeforeIdealEndTimeCost(weight=1000)], full_assert=True)
    # One line, the first job before the second: both end at their ideal time.
    assert sorted(list(line.jobs) for line in problem.lines) == [[], [0, 1]]
```

```sh
uv run pytest -q tests/food_packaging tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j
ctest --test-dir build --output-on-failure
```

The other tests find the new constraint by themselves. `fp_test` walks at random and `fp_plugin_test` solves with every constraint at a weight, and they compare each score, and the previewed one, with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `fp.constraint_info()`, and a line to `CHANGELOG.md`.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
schedule = fp.generate_demo_data()
fp.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same. Run it once more with the constraint picked twice (`BeforeIdealEndTimeCost(weight=1000), BeforeIdealEndTimeCost(weight=1, exponent=2)`), which checks that a repeated pick shares its raw cost correctly.

## 4. Make it cheaper per move

The component of step 2 walks each candidate line itself, after `LineTimes` has walked it for the others. Sum the term in that one walk instead.

In `line_times.hpp`, a field of `LineTimes::State`:

```cpp
        std::int64_t beforeIdealEnd = 0;
```

and its term at the end of `Walker::step()`, where `state.end` is the end of the job:

```cpp
            state.beforeIdealEnd += std::max<Minutes>(0, job.idealEnd - state.end);
```

The component then derives from `detail::LineTimesConstraint<BeforeIdealEndTimeCost>`, in the struct and in the constructor, and replaces `cost()` with:

```cpp
    static std::int64_t of(const Line& /*line*/, const detail::LineTimes::State& times) {
        return times.beforeIdealEnd;
    }
```

The base answers both `cost()` and the preview from it. The walk now adds the term in every solve, also where the constraint is not picked: keep a term that costs more than a subtraction per job in a component of its own.

Measured at weight 1000 (million steps per second; both make the same moves):

| The constraint as | demo | 300 jobs, 10 lines |
| --- | --- | --- |
| step 2: a walk of its own | 2.9 | 2.2 |
| a field of the shared walk | 4.0 | 3.2 |

What each kind of constraint costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a sum over one line's jobs, with work of its own | `PerLineConstraint` and `walkChain()` | the candidate line written out, and one walk of it | step 2 |
| a sum over one line's jobs and their times | `LineTimesConstraint` and a field of `LineTimes::State` | a term in the walk all share | [`after_ideal_end_time_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/after_ideal_end_time_cost.hpp) |
| a total over the lines | `LineTimesGlobal` that keeps one number per line in `on_unit_changed()` | one subtraction per changed line | [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |
| about pairs of jobs on different lines | `LineTimesGlobal` that keeps a number per pair of lines and reprices only the changed lines' pairs | the changed lines' pairs with the lines they meet | [`operator_cleaning_conflict_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/operator_cleaning_conflict_cost.hpp) |

- **A global must answer previews**: `supports_preview()` and `preview_cost()`, or, without writing the candidate lists out, `supports_piecewise_preview()` and `piecewise_preview_cost()`. One that does not makes the whole assembly apply, score and undo every move: the demo plant fell from 3.7 to 1.2 million steps per second.
- **Leave out a constraint that cannot fire.** `operatorCleaningConflictCost` says so with `costs_nothing()` when every line has an operator of its own. The engine looks it up once per solve.
- **Compute once per solve.** A term that reads only facts can be a table built in `on_reset()`. Call the base's `on_reset()` first.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1000.0;`. Keep the soft total below 10^10, where the medium level starts. What states a score at the defaults changes with it:

- `score()` in `tests/food_packaging/cpp/fp_reference.hpp`. Add the cost there, without calling the component. `fp_plugin_test` fails until both agree.
- `test_constraints.py`, `test_models.py` and `test_initial_solution.py` in `tests/food_packaging`: their jobs end before their ideal end times. Add a line for the constraint to `verifyCatalog()` of `fp_plugin_test.cpp`.
- The tables in [README.md](README.md) and [python.md](python.md), and the formula in `__init__.py`.
- The published results of [`benchmarks/food-packaging`](../../../benchmarks/food-packaging) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import get_constraints

steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    schedule = fp.generate_demo_data()  # solve() works in place, so every run gets a fresh plant
    config = fp.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    fp.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  {schedule.score}")
```

Both lines must end on the same score. Compare two rates only when the solves end on the same score: then they made the same moves.

Measured with optimaru 0.20.0 (one thread of an Apple M4 Max, 2 million steps, median of seven runs, CPU time). A few percent is noise.

| Million steps per second | Demo plant: 100 jobs, 5 lines | `generate_demo_data(10, 300)`: 300 jobs, 10 lines |
| --- | --- | --- |
| default solve, five constraints | 3.7 | 2.5 |
| picks, five constraints | 3.7 | 2.6 |
| picks, five + the example of step 2 at weight 0 (`get_constraints()`) | 3.7 | 2.6 |
| picks, five + the example of step 2 at weight 1000 | 2.9 | 2.2 |
| picks, five + the example of step 4 at weight 1000 | 4.0 | 3.2 |
| default solve, six constraints (step 5) | 4.0 | 3.3 |

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    schedule = fp.generate_demo_data()
    fp.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

There is no C++ quality bench. To compare the default before and after step 5, solve with `constraints=None` from two checkouts, each with its own build. Against CP-SAT: `uv run food-packaging-compare --seconds 10 --workers 8` in `benchmarks/food-packaging/cpsat` ([README](../../../benchmarks/food-packaging/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fp/score/constraint/<subject>_cost.hpp` | new | | base, `of()` | weight |
| `cpp/fp/score/constraint/line_times.hpp` | | | the field and its term | |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/food_packaging/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/food-packaging/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/food_packaging/` | | | | expected scores |
| `tests/food_packaging/cpp/fp_reference.hpp` | | | | the same cost |
| `benchmarks/food-packaging` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
