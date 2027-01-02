# Project job scheduling: adding a constraint, step by step

Add a constraint to project job scheduling in six steps, from a change in Python to one that every solve uses by default.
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

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `nonRenewableResourceUsageCost`: what the chosen execution modes take from the non-renewable resources in total, within capacity or not. It makes the solver prefer modes that spend less stock. Paths that start with `cpp/` are under `optimaru/project_job_scheduling/`.

## How a schedule is scored

- An allocation (one job) is assigned one number, `modeDelay = delay * maxModeCount + modeSlot`. The dates are derived from it, so one change can shift every job downstream.
- A **unit** is one value of that number, and its **members** are the allocations that hold it. No constraint here is a sum over units: all are **global**, with one raw total for the schedule.
- Every solve searches on an **assembly**, one component per constraint (`cpp/pjs/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- They read one shared context, `ScheduleDates` ([`schedule_dates.hpp`](../../../optimaru/project_job_scheduling/cpp/pjs/score/constraint/schedule_dates.hpp)). It keeps the dates and the totals of the default constraints, and after a move it recomputes only the jobs that really shift.
- The full recompute, `ScoreCalculator::score()` in `cpp/pjs/score/calculation/score_calculator.cpp`, scores a finished schedule with the same components, built from nothing. The tests compare the incremental score with it, and the default one with an independent scorer, [`pjs_reference.hpp`](../../../tests/project_job_scheduling/cpp/pjs_reference.hpp).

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`. A solve reports whole numbers on every level, so a fractional weight is rounded there; `score()` gives the exact value.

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

// Off by default (weight 0). Use of the non-renewable resources, within capacity or not. One total:
// the sum over the assigned allocations of their mode's requirements on such resources.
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
            if (value < 0) continue;  // unassigned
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

**2. The Python spec**, `optimaru/project_job_scheduling/_constraints/non_renewable_resource_usage_cost.py`:

```python
from ..._constraint import Constraint


class NonRenewableResourceUsageCost(Constraint):
    """Total use of the non-renewable resources, within capacity or not. Default: soft, weight 0 (off)."""

    name = "non_renewable_resource_usage_cost"
    label_en = "Non-renewable resource usage"
    label_ko = "비재생 자원 사용량"
    description_en = (
        "How much of the non-renewable resources (stocks that are used up, such as a budget) the execution "
        "modes chosen for all jobs consume in total, whether or not a capacity is exceeded. One unit of cost "
        "is one resource unit; 0 means no stock is consumed."
    )
    description_ko = (
        "모든 작업의 실행 모드가 사용하는 비재생 자원(예산처럼 쓰면 없어지는 자원)의 양을 더합니다. 용량을 "
        "넘지 않아도 더합니다. 자원 1단위가 비용 1이며, 0이면 비재생 자원을 사용하지 않습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it:

```sh
export OPTIMARU_USE_CASES=project_job_scheduling
uv sync                                    # rebuilds optimaru.project_job_scheduling._core
```

The build also rewrites `optimaru/project_job_scheduling/_catalog.py`, which imports the class and makes its instance `non_renewable_resource_usage_cost`. Commit that file with yours.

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

On the demo instance this prints 17, with a makespan of 10 days. A default solve of the same length ends at 48 and 7 days (0.20.0): 31 fewer units of stock for three more days.

The base runs `evaluate()` over the whole schedule once per score. It does so at weight 0 too, so leave this constraint out of the picks, as `others` does, instead of passing it at weight 0. Step 4 removes both costs.

## 3. Check it

**A test file of its own**, `tests/project_job_scheduling/test_non_renewable_resource_usage_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""non_renewable_resource_usage_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.project_job_scheduling as pj
from optimaru.project_job_scheduling import models as m
from optimaru.project_job_scheduling.constraints import NonRenewableResourceUsageCost, get_constraints
from optimaru.project_job_scheduling.demo import generate_demo_data

from .._settings import step_limited


def schedule(renewable):
    """Two one-day jobs that take 7 and 6 from a resource of 100."""
    jobs = [
        m.JobModel(
            id=job,
            project_id="P",
            execution_modes=[
                m.ExecutionModeModel(
                    id=f"m{job}",
                    duration=1,
                    resource_requirements=[m.ResourceRequirementModel(resource_id="R", requirement=requirement)],
                )
            ],
        )
        for job, requirement in (("a", 7), ("b", 6))
    ]
    return m.ProjectJobScheduleModel(
        projects=[m.ProjectModel(id="P", release_date=0, critical_path_duration=0)],
        resources=[m.ResourceModel(id="R", capacity=100, renewable=renewable, project_id="P")],
        jobs=jobs,
        allocations=[
            m.AllocationModel(id=job.id, job_id=job.id, execution_mode_id=f"m{job.id}", delay=0) for job in jobs
        ],
    ).to_core()


@pytest.mark.parametrize(("renewable", "cost"), [(False, 13), (True, 0)])
def test_the_cost_by_hand(renewable, cost):
    picks = [NonRenewableResourceUsageCost(weight=5)]
    raw = pj.constraint_costs(schedule(renewable), picks)
    assert raw["non_renewable_resource_usage_cost"]["costs"] == [cost]


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "non_renewable_resource_usage_cost"]
    picks = [*others, NonRenewableResourceUsageCost(weight=5)]
    solved = pj.solve(generate_demo_data(), config=step_limited(pj, 5_000), constraints=picks, full_assert=True)
    assert solved.score_hard == 0
```

```sh
uv run pytest -q tests/project_job_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=project_job_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # pjs_test, pjs_plugin_test
```

The other tests find the new constraint by themselves. `pjs_plugin_test` walks at random with every constraint at a weight and compares each raw cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `pj.constraint_info()`, and a line to `CHANGELOG.md`.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
pj.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a wrong score would not show.

## 4. Make it cheaper per move

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| any total of the schedule and its dates | `ScheduleAggregateConstraint` | `evaluate()` over the whole schedule | step 2 |
| a total that follows the dates (a resource profile, a project end) | a total kept in `ScheduleDates`, and `ScheduleDatesConstraint` with `cost()` reading it | one update for each job the move shifts | [`renewable_resource_capacity_cost.hpp`](../../../optimaru/project_job_scheduling/cpp/pjs/score/constraint/renewable_resource_capacity_cost.hpp), kept by `use()` in the context |
| a sum of one term per allocation, each from its own mode and delay | `optimaru::MemberChangeGlobalConstraint`: keep the total in `on_member_changed()` | two updates | below |

For the second row, add the total to `ScheduleDates::recompute()`, the one place where an allocation gets new dates, and start it over in `reset_once()`.

The example reads no date, so it is in the third row. The engine tells a member-change global which allocation left which value and which it joined. Change the base, in the struct and in the constructor, to `optimaru::MemberChangeGlobalConstraint<ProjectJobSchedule>`, and replace `evaluate()` with:

```cpp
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
    bool idle_at_weight_zero() const override { return true; }

private:
    // The table cell of the mode slot in `value`.
    std::size_t cell(int allocation, int value) const {
        return static_cast<std::size_t>(allocation) * slotCount_ + value % slotCount_;
    }

    int slotCount_ = 1;
    std::vector<std::int64_t> usage_;  // (allocation, mode slot) -> its use
    std::int64_t total_ = 0;
```

- **Joins and leaves must cancel exactly.** The engine undoes a rejected move through the same calls. An integer total does that, and `full_assert` checks it.
- **`reset()` may be slow.** It runs at the start of a solve and for the final score, not per move.
- **`idle_at_weight_zero()`** lets the engine skip the constraint while its weight is 0 ([what it promises](../../adding-a-cost.md#2-the-component)).
- **Keep it a global.** As a unit constraint, `exponent` and `offset` would shape each value's cost instead of the one total.
- **Keep raw costs whole numbers.** Return `static_cast<double>` of an integer count.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores of every schedule that takes from a stock, in `tests/project_job_scheduling/cpp/` and in the Python tests.
- The independent scorer, `tests/project_job_scheduling/cpp/pjs_reference.hpp`, which `pjs_plugin_test` compares the default score with on random schedules: add the cost there, written out without the component.
- The constraint table in [README.md](README.md), the C++ comments and the Python docstrings.
- The published results of [`benchmarks/project-job-scheduling`](../../../benchmarks/project-job-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Both lines must end on the same score. Compare two rates only when the solves end on the same score: then they made the same moves. The second line follows the tree it runs on, because `get_constraints()` returns the new constraint from step 2 on.

Measured with optimaru 0.20.0, one thread of an Apple M4 Max, 2 million steps, median of at least seven runs, in CPU time. Differences up to a tenth are noise. `medium` is the instance of that name in the CP-SAT comparison (72 jobs, 4 projects, 13 resources).

| Assembly (million steps per second) | demo | `medium` |
| --- | --- | --- |
| default solve | 2.8 | 1.2 |
| picks, the defaults | 2.9 | 1.2 |
| picks, the defaults and the example of step 2 at weight 1 | 2.3 | 0.9 |
| picks, the defaults and the example of step 2 at weight 0 | 2.5 | 0.9 |
| picks, the defaults and the example of step 4 at weight 1 | 2.6 | 1.2 |
| picks, the defaults and the example of step 4 at weight 0 | 2.8 | 1.2 |
| default solve with the example (step 5) | 2.7 | 1.2 |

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
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/project_job_scheduling/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/project-job-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/project_job_scheduling/cpp/pjs_reference.hpp` | | | | the cost |
| the other tests in `tests/project_job_scheduling/` | | | | expected scores |
| `benchmarks/project-job-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
