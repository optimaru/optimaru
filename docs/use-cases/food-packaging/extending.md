# Food packaging: adding a constraint, step by step

Add a constraint to food packaging in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its five constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, one field of the shared walk |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `beforeIdealEndTimeCost`: the minutes a job is done before its ideal end time, the mirror of `afterIdealEndTimeCost`. What is packaged early has to be stored until it is due.

## How a schedule is scored

- The score is kept per **unit**. A unit is one list, a line or the unassigned pool; its **members** are its jobs in production order. A move changes one or two lists, and only those are scored again, each as a whole.
- Every solve searches on an **assembly**, one component per constraint (`cpp/fp/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The five read one shared context, `LineTimes` ([`line_times.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/line_times.hpp)): one walk of a changed line gives all five what they need, from the first job that is not where it was.
- Before a move is made, the engine asks what the changed lines would cost (a **move preview**). A rejected move is never written.
- A default solve and `calculate_score` report the score of the full recompute, `ScoreCalculator` in `cpp/fp/score/calculation/score_calculator.cpp`: the five written out by hand. Tests check that both give the same score.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): beforeIdealEndTimeCost — the minutes a job
// is done before the time it should ideally be done by (Job::idealEndTime),
// the mirror of afterIdealEndTimeCost. Raw cost per line = the sum over its
// jobs of max(0, idealEndTime - end), so 0 = no job on the line ends early.
// What is packaged early has to be stored until it is due.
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
- The name is the struct name with a lower-case first letter. Python derives `before_ideal_end_time_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level: a medium weight does not carry the 10^10 (`kMediumFold` in `domain.hpp` does).
- A hard constraint returns whole numbers: hard contributions are rounded per line.

**2. The assembly**, `cpp/fp/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<BeforeIdealEndTimeCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score and is asked on no move.

**3. The Python spec**, `optimaru/food_packaging/_constraints/before_ideal_end_time_cost.py`:

```python
from ..._constraint import Constraint


class BeforeIdealEndTimeCost(Constraint):
    """Minutes by which a job is done before its ideal end time. Opt-in: soft, weight 0.

    The mirror of `after_ideal_end_time_cost`: what is packaged early has to be stored."""

    name = "before_ideal_end_time_cost"
    label_en = "Job done before its ideal end time"
    label_ko = "이상적 종료 시각보다 이른 종료"
    description_en = (
        "Minutes by which an assigned job ends before its ideal end time (ideal_end_time), summed "
        "over the jobs of every line. One unit of cost is one minute early; 0 means no assigned job "
        "ends before its ideal time."
    )
    description_ko = (
        "라인에 배정된 작업이 이상적인 종료 시각(ideal_end_time)보다 일찍 끝난 시간(분)을 모든 라인에 걸쳐 "
        "더합니다. 1분 일찍 끝날 때마다 비용 1이며, 0이면 이상적인 종료 시각보다 일찍 끝나는 작업이 없습니다."
    )
```

**4. Its default instance**, in `optimaru/food_packaging/constraints.py`: the import `from ._constraints.before_ideal_end_time_cost import BeforeIdealEndTimeCost`, `before_ideal_end_time_cost = BeforeIdealEndTimeCost()` with the other instances, that instance in `_DEFAULTS` after `squared_makespan_cost` (the per-line constraints come first, the two globals last), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=food_packaging
uv sync                                    # rebuilds optimaru.food_packaging._core
```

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

**Cases worked out by hand**, one violating and one clean, in `verifyRawCostsByHand()` of `tests/food_packaging/cpp/fp_plugin_test.cpp`. `rawCosts()` returns one cost per list, the lines and then the pool:

```cpp
    {
        // Line 0: J0 ends 200 (ideal 500) -> 300 early, J1 ends 350 (ideal
        // 400) -> 50 early. Line 1's job ends at 100, exactly when it is due.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 500, BIG}, {PA_S, 150, 400, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "beforeIdealEndTimeCost") == Costs{350.0, 0.0, 0.0},
              "beforeIdealEndTimeCost: [300 + 50, 0, pool 0]");
    }
    {
        // The same chain with each job due no later than it ends.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 250, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "beforeIdealEndTimeCost") == Costs{0.0, 0.0, 0.0},
              "beforeIdealEndTimeCost: [0, 0, 0] no job ends before its ideal time");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the sixth:

| File | What to add |
| --- | --- |
| `tests/food_packaging/cpp/fp_plugin_test.cpp` | the counts of 5 in `verifyConstraintTotals()` and `verifyCatalog()`; the new row in `verifyCatalog()`, before `operatorCleaningConflictCost`, checked field by field (`!rows[3].default_enabled`), because `rowIs()` expects a constraint that is on by default |
| `tests/food_packaging/test_constraint_specs.py` | the name in `test_list_constraints_matches_the_spec_names`; the row in `EXPECTED_INFO`, and the assertion in `test_constraint_info_reports_the_cpp_defaults` that every row is on by default |
| [README.md](README.md) | the row in the constraint table, equal to `fp.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
schedule = fp.generate_demo_data()
fp.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here: at weight 0 a wrong score would not show. Run it once more with the constraint picked twice (`BeforeIdealEndTimeCost(weight=1000), BeforeIdealEndTimeCost(weight=1, exponent=2)`), which checks that a repeated pick shares its raw cost correctly.

## 4. Make it cheaper per move

The component of step 2 walks each candidate line itself, after `LineTimes` has walked it for the other five. Sum the term in that one walk instead.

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

The base answers both `cost()` and the preview from it. The walk now adds the term in every solve, also where the constraint is not picked. That is fine for one subtraction per job; keep a costlier term in a component of its own.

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

## 5. Turn it on by default

Do this when every solve should use the constraint. `fp_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1000.0;`. It must be a whole number, because the full recompute adds in `int64`, and must keep the soft total below 10^10, where the medium level starts.

**2. The full recompute**, `cpp/fp/score/calculation/score_calculator.cpp` and its header:

- include the component, and read its weight next to the others (`kBeforeIdealEndWeight`);
- add the weight and the level to the two `static_assert`s;
- give `ConstraintBreakdown` a member named after the constraint;
- add `kBeforeIdealEndWeight * beforeIdealEndTimeCost` to the soft level in `toScore()`;
- add the term to the loop over the jobs in `ScoreCalculator::analyze()`:

```cpp
        // beforeIdealEndTimeCost (soft): the mirror image.
        if (job.endDateTime < job.idealEndTime)
            breakdown.beforeIdealEndTimeCost += job.idealEndTime - job.endDateTime;
```

Add the new member's check to `verifyConstraintTotals()` of `fp_plugin_test`.

**3. What states a score at the defaults**, and changes with it

- The catalog row of step 3 and `test_constraint_info_reports_the_cpp_defaults`.
- Expected scores in `tests/food_packaging/cpp/fp_test.cpp`, `test_constraints.py`, `test_models.py` and `test_initial_solution.py`: their jobs end before their ideal end times.
- The table and counts in [README.md](README.md), [python.md](python.md) and [cpp.md](cpp.md), the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.food_packaging` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/food-packaging`](../../../benchmarks/food-packaging) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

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

Both lines must end on the same score. Compare two rates only when the solves end on the same score: then they made the same moves, and the difference is the scoring.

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
| `cpp/fp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/before_ideal_end_time_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/food_packaging/cpp/fp_plugin_test.cpp` | | cases, counts | | breakdown check, catalog row |
| `tests/food_packaging/test_constraint_specs.py` | | lists | | defaults |
| `docs/use-cases/food-packaging/README.md`, `python.md`, `cpp.md` | | table row | | defaults |
| `cpp/fp/score/calculation/score_calculator.hpp`, `.cpp` | | | | the term |
| `tests/food_packaging/cpp/fp_test.cpp`, `test_constraints.py`, `test_models.py`, `test_initial_solution.py` | | | | expected scores |
| external-solver, `benchmarks/food-packaging` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
