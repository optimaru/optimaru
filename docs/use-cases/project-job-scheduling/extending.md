# Project job scheduling: adding a constraint, step by step

Add a constraint to project job scheduling in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its four constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, two raw-cost checks, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `nonRenewableResourceUsageCost`: what the chosen execution modes take from the non-renewable resources in total, within capacity or not. It makes the solver prefer modes that spend less stock. Paths that start with `cpp/` are under `optimaru/project_job_scheduling/`.

## How a schedule is scored

- An allocation (one job) is assigned one number, `modeDelay = delay * maxModeCount + modeSlot`. The dates are derived from it, so one change can shift every job downstream.
- A **unit** is one value of that number, and its **members** are the allocations that hold it. No constraint here is a sum over units: all four are **global**, with one raw total for the schedule.
- Every solve searches on an **assembly**, one component per constraint (`cpp/pjs/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The four read one shared context, `ScheduleDates` ([`schedule_dates.hpp`](../../../optimaru/project_job_scheduling/cpp/pjs/score/constraint/schedule_dates.hpp)). It keeps the dates and one total per constraint, and after a move it recomputes only the jobs that really shift.
- A default solve and `calculate_score` report the score of the full recompute, `ScoreCalculator` in `cpp/pjs/score/calculation/score_calculator.cpp`. Tests check that both give the same score.

## 1. Change a constraint that exists

```python
import optimaru.project_job_scheduling as pj
from optimaru.project_job_scheduling.constraints import (
    ProjectDelayCost,
    RenewableResourceCapacityCost,
    get_constraints,
)
from optimaru.project_job_scheduling.demo import generate_demo_data

schedule = generate_demo_data()
changed = {"renewable_resource_capacity_cost", "project_delay_cost", "makespan_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    RenewableResourceCapacityCost(weight=10),                           # heavier (default 1)
    ProjectDelayCost(level="soft"),                                     # medium by default
]                                                                       # makespan_cost: dropped
result = pj.solve(schedule, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.project_job_scheduling.constraints import score

raw = pj.constraint_costs(result.to_core(), picks)  # the raw total of every constraint
print(score(raw, picks))                            # (hard, medium * 10**9 + soft) under those picks
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`. A solve reports whole numbers on every level, so a fractional weight is rounded there; `score()` gives the exact value.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Start from the base in [`score/constraint/common.hpp`](../../../optimaru/project_job_scheduling/cpp/pjs/score/constraint/common.hpp):

| The constraint reads | Base | You write |
| --- | --- | --- |
| the modes and delays of the whole schedule, and the dates they give | `ScheduleAggregateConstraint` | `evaluate(schedule, startDate, endDate)`, the raw total |

**1. The component**, `optimaru/project_job_scheduling/cpp/pjs/score/constraint/non_renewable_resource_usage_cost.hpp`:

```cpp
#ifndef PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_USAGE_COST_HPP
#define PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_USAGE_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Soft, off by default (weight 0): nonRenewableResourceUsageCost — how much
// of the non-renewable resources the assigned execution modes consume, within
// capacity or not. Raw cost (one global total) = sum over the assigned
// allocations of their mode's requirements on non-renewable resources, in
// resource units, so 0 = no stock is consumed. The capacity constraint charges only
// what exceeds a stock; this one prices every unit taken from it.
struct NonRenewableResourceUsageCost final : ScheduleAggregateConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit NonRenewableResourceUsageCost(double weight = kDefaultWeight)
        : ScheduleAggregateConstraint("nonRenewableResourceUsageCost", weight, kDefaultLevel) {}
    double evaluate(const ProjectJobSchedule& schedule, const std::vector<int>& /*startDate*/,
                    const std::vector<int>& /*endDate*/) const override {
        std::int64_t usage = 0;
        for (int a = 0; a < schedule.allocationCount(); ++a) {
            const int value = schedule.allocations[a].modeDelay;
            if (value < 0) continue;  // unassigned: no resource usage
            for (const ResourceRequirement& requirement :
                 schedule.executionModeOf(a, value).resourceRequirements) {
                if (!schedule.resources[requirement.resource].renewable)
                    usage += requirement.requirement;
            }
        }
        return static_cast<double>(usage);
    }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_USAGE_COST_HPP
```

Rules for the component:

- Read the dates `evaluate()` receives, not the `startDate` and `endDate` fields of the allocations: nothing refreshes the fields during a search.
- An unassigned allocation (`modeDelay == -1`) uses no resource, and has delay 0 and duration 0.
- The name is the struct name with a lower-case first letter. Python derives `non_renewable_resource_usage_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level: a medium weight does not carry the 10^9 (`kMediumFold` in `domain.hpp` does). A soft total has to stay below 10^9.
- A hard constraint returns whole numbers: a hard contribution is rounded.

**2. The assembly**, `cpp/pjs/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<NonRenewableResourceUsageCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/project_job_scheduling/_constraints/non_renewable_resource_usage_cost.py`:

```python
from ..._constraint import Constraint


class NonRenewableResourceUsageCost(Constraint):
    """Total use of the non-renewable resources, within capacity or not. Opt-in: soft, weight 0."""

    name = "non_renewable_resource_usage_cost"
    label_en = "Non-renewable resource usage"
    label_ko = "비재생 자원 사용량"
    description_en = (
        "How much of the non-renewable resources (stocks that are used up, such as a budget) the execution "
        "modes chosen for all jobs consume in total, whether or not a capacity is exceeded. One unit of cost "
        "is one resource unit; 0 means no stock is consumed."
    )
    description_ko = (
        "각 작업에 선택된 실행 모드가 비재생 자원(예산처럼 한 번 쓰면 없어지는 자원)을 쓰는 양을, 용량을 "
        "넘는지와 관계없이 모두 더합니다. 자원 1단위가 비용 1이며, 0이면 비재생 자원을 전혀 쓰지 않습니다."
    )
```

**4. Its default instance**, in `optimaru/project_job_scheduling/constraints.py`: the import `from ._constraints.non_renewable_resource_usage_cost import NonRenewableResourceUsageCost`, `non_renewable_resource_usage_cost = NonRenewableResourceUsageCost()` with the other instances, that instance at the end of `_DEFAULTS` (the order of `defaultConstraints()`), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=project_job_scheduling
uv sync                                    # rebuilds optimaru.project_job_scheduling._core
```

```python
from optimaru.project_job_scheduling.constraints import NonRenewableResourceUsageCost

others = [spec for spec in get_constraints() if spec.name != "non_renewable_resource_usage_cost"]
picks = [*others, NonRenewableResourceUsageCost(weight=1)]
config = pj.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = pj.solve(schedule, config=config, constraints=picks)
print(pj.constraint_costs(result.to_core(), picks)["non_renewable_resource_usage_cost"]["costs"])
```

On the demo instance this prints 17, with a makespan of 10 days. A default solve of the same length ends at 48 and 7 days (0.20.0): the constraint gives three days for 31 units of stock.

The base runs `evaluate()` over the whole schedule once per score. It does so at weight 0 too, so leave this constraint out of the picks, as `others` does, instead of passing it at weight 0. Step 4 removes both costs.

## 3. Check it

**A case worked out by hand**, in `verifyPartialAssemblies()` of `tests/project_job_scheduling/cpp/pjs_plugin_test.cpp`:

```cpp
    {  // nonRenewableResourceUsageCost alone: two jobs take 7 + 6 from a
        // stock of 100, far within its capacity.
        ProjectJobSchedule s = makeBase(100, /*renewable*/ false, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 1, 7, {0}, 0);
        addJob(s, JobType::STANDARD, 1, 6, {0}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<NonRenewableResourceUsageCost>(1.0);
        checkScore("nonRenewableResourceUsageCost alone", scoreWith(calculator, s), 0, 0, -13);
    }
```

Add the zero case too (the same jobs on a renewable resource), and a positive and a zero raw cost in `verifyRawCostsByHand()`.

```sh
cmake -B build -DOPTIMARU_USE_CASES=project_job_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # pjs_test, pjs_plugin_test
uv run pytest -q tests/project_job_scheduling tests/test_constraints_contract.py
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the fifth:

| File | What to add |
| --- | --- |
| `tests/project_job_scheduling/cpp/pjs_plugin_test.cpp` | the two counts of 4, `constraint_totals().size()` in `verifyConstraintTotals()` and `rows.size()` in `verifyCatalog()`; the new row there, checked field by field (`!rows[4].default_enabled`), because `rowIs()` expects a constraint that is on by default |
| `tests/project_job_scheduling/test_constraint_specs.py` | the name in `test_list_constraints_matches_the_spec_names`; the row in `EXPECTED_INFO`, and the assertion beside it that every row is on by default; the raw cost in `test_the_medium_level_folds_into_soft` |
| `tests/project_job_scheduling/test_constraints.py` | the raw cost in `test_project_delay_cost_and_makespan_cost` |
| [README.md](README.md) | the row in the constraint table, equal to `pj.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
pj.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a wrong score shows in no test, and this solve is the only check of what the constraint keeps between moves.

## 4. Make it cheaper per move

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| any total of the schedule and its dates | `ScheduleAggregateConstraint` | `evaluate()` over the whole schedule | step 2 |
| a total that follows the dates (a resource profile, a project end) | a total kept in `ScheduleDates`, and `ScheduleDatesConstraint` with `cost()` reading it | one update for each job the move shifts | [`renewable_resource_capacity_cost.hpp`](../../../optimaru/project_job_scheduling/cpp/pjs/score/constraint/renewable_resource_capacity_cost.hpp), kept by `use()` in the context |
| a sum of one term per allocation, each from its own mode and delay | `optimaru::MemberChangeGlobalConstraint`: keep the total in `on_member_changed()` | two updates | below |

For the second row, add the total to `ScheduleDates::recompute()`, the one place where an allocation gets new dates, and start it over in `resetOnce()`.

The example reads no date, so it is in the third row. The engine tells a member-change global which allocation left which value and which it joined. Change the base, in the struct and in the constructor, to `optimaru::MemberChangeGlobalConstraint<ProjectJobSchedule>`, and replace `evaluate()` with:

```cpp
    // A unit is one value of the composite variable (delay x mode slot), its
    // members the allocations that hold it. The table has what each allocation
    // consumes in each mode slot; the total starts from the members as they are.
    void reset(const ProjectJobSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(schedule);
        slotCount_ = schedule.maxModeCount;
        usage_.assign(static_cast<std::size_t>(schedule.allocationCount()) * slotCount_, 0);
        for (int a = 0; a < schedule.allocationCount(); ++a) {
            for (int slot = 0; slot < slotCount_; ++slot) {
                for (const ResourceRequirement& requirement :
                     schedule.executionModeOf(a, slot).resourceRequirements) {
                    if (!schedule.resources[requirement.resource].renewable)
                        usage_[cell(a, slot)] += requirement.requirement;
                }
            }
        }
        total_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int a : members_per_unit[unit]) total_ += usage_[cell(a, static_cast<int>(unit))];
        }
    }
    void on_member_changed(const ProjectJobSchedule& /*schedule*/, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        total_ += joined ? usage_[cell(entity, unit)] : -usage_[cell(entity, unit)];
    }
    double cost() const override { return static_cast<double>(total_); }
    // Nothing but cost() reads the table and the total, and reset() rebuilds both.
    bool idle_at_weight_zero() const override { return true; }

private:
    // (allocation, value) -> the table cell of the value's mode slot.
    std::size_t cell(int allocation, int value) const {
        return static_cast<std::size_t>(allocation) * slotCount_ + value % slotCount_;
    }

    int slotCount_ = 1;
    std::vector<std::int64_t> usage_;  // allocations x mode slots
    std::int64_t total_ = 0;
```

- **Joins and leaves must cancel exactly.** The engine undoes a rejected move through the same calls. An integer total does that, and `full_assert` checks it.
- **`reset()` may be slow.** It runs at the start of a solve and for the final score, not per move.
- **`idle_at_weight_zero()`** lets the engine skip the constraint while its weight is 0. Declare it only when nothing but its own `cost()` reads what it keeps, and `reset()` rebuilds all of it.
- **Keep it a global.** As a unit constraint, `exponent` and `offset` would shape each value's cost instead of the one total.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count.

## 5. Turn it on by default

Do this when every solve should use the constraint. `pjs_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number on every level, because the full recompute adds in `int64`.

**2. The term**, in `cpp/pjs/score/calculation/score_calculator.cpp`. Include the header, read the weight off the component, and add it and the level to the two `static_assert`s. In `ScoreCalculator::score()`, sum the term into a new local `std::int64_t nonRenewableTotal`, in the loop that fills `nonRenewableUsage`, and add it to the soft level:

```cpp
constexpr auto kNonRenewableUsageWeight =
        static_cast<std::int64_t>(NonRenewableResourceUsageCost::kDefaultWeight);
```

```cpp
                nonRenewableUsage[req.resource] += req.requirement;
                nonRenewableTotal += req.requirement;
```

```cpp
                  -(kMakespanWeight * makespan + kNonRenewableUsageWeight * nonRenewableTotal)};
```

**3. What states a score at the defaults**, and changes with it

- The catalog checks of step 3: the row becomes `rowIs<NonRenewableResourceUsageCost>(rows[4], "nonRenewableResourceUsageCost", Level::Soft, 1.0)`, and the weight in `EXPECTED_INFO`.
- Expected scores of every schedule that takes from a stock: in `pjs_plugin_test.cpp`, `tests/project_job_scheduling/cpp/pjs_test.cpp` and `test_constraints.py`. `pjs_test` checks every constraint by hand on the full recompute, so give the new one a positive and a zero case there.
- The table and counts in [README.md](README.md), the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.project_job_scheduling` in [external-solver](https://github.com/optimaru/external-solver), and then the published results of [`benchmarks/project-job-scheduling`](../../../benchmarks/project-job-scheduling) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.project_job_scheduling as pj
from optimaru.project_job_scheduling.constraints import get_constraints
from optimaru.project_job_scheduling.demo import generate_demo_data

schedule = generate_demo_data()
steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    config = pj.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    result = pj.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  medium {result.score_medium} soft {result.score_soft}")
```

Both lines must end on the same score. Compare two rates only when the solves end on the same score: then they made the same moves, and the difference is the scoring. The second line follows the tree it runs on, because `get_constraints()` returns the new constraint from step 2 on.

Measured with optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of at least seven runs, in CPU time. Differences up to a tenth are noise. `medium` is the instance of that name in the CP-SAT comparison (72 jobs, 4 projects, 13 resources).

| Assembly (million steps per second) | demo | `medium` |
| --- | --- | --- |
| default solve, four constraints | 2.8 | 1.2 |
| picks, four constraints | 2.9 | 1.2 |
| picks, four and the example of step 2 at weight 1 | 2.3 | 0.9 |
| picks, four and the example of step 2 at weight 0 | 2.5 | 0.9 |
| picks, four and the example of step 4 at weight 1 | 2.6 | 1.2 |
| picks, four and the example of step 4 at weight 0 | 2.8 | 1.2 |
| default solve, five constraints (step 5) | 2.7 | 1.2 |

**What it buys**: compare the results at the same budget over several seeds, before and after.

```python
for seed in range(1, 6):
    result = pj.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, result.score_hard, result.score_medium, result.score_soft)
```

Against CP-SAT: `uv run project-job-scheduling-compare --seconds 10 --workers 8` in `benchmarks/project-job-scheduling/cpsat` ([README](../../../benchmarks/project-job-scheduling/README.md)); `project-job-scheduling-public-bench` there runs the public RG30 instances. `./build/project_job_scheduling/pjs_demo 10` solves the C++ demo for 10 seconds and prints every new best. All three use the default constraints, so they measure a constraint after step 5.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/pjs/score/constraint/<subject>_cost.hpp` | new | | member-change total, `idle_at_weight_zero()` | weight |
| `cpp/pjs/constraints.hpp` | include, `emplace` | | | |
| `_constraints/non_renewable_resource_usage_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/project_job_scheduling/cpp/pjs_plugin_test.cpp` | | cases, counts | | the row, expected scores |
| `tests/project_job_scheduling/test_constraint_specs.py`, `test_constraints.py` | | lists | | the row, expected scores |
| `docs/use-cases/project-job-scheduling/README.md` | | table row | | defaults |
| `cpp/pjs/score/calculation/score_calculator.cpp`, `cpp/pjs/score/calculation/score_calculator.hpp` | | | | the term, the list in the comment |
| `tests/project_job_scheduling/cpp/pjs_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/project-job-scheduling` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
