# Employee scheduling: adding a constraint, step by step

Add a constraint to the roster in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level, shape or pick a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, the delta group |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | two lines less, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `unusedSkillCost`: for each assigned shift, the skills its employee has that other shifts need and this one does not. It keeps people with many skills free for the shifts only they can take. Paths that start with `cpp/` are under `optimaru/employee_scheduling/`.

## How a schedule is scored

- A **unit** is one employee; its **members** are the shifts assigned to them. A shift nobody works belongs to no unit. A move scores again only the employees it touches.
- Every solve searches on an **assembly**: one component per constraint you picked (`cpp/es/score/constraint/`).
- `defaultConstraints()` in `cpp/es/constraints.hpp` is what a solve scores when you pick nothing. Every other constraint is **opt-in**: a caller has to pick it.
- Python builds a pick by its name and hands the component its parameters (`from(params)`, step 2).
- The full recompute, `ScoreCalculator::score()` in `cpp/es/score/calculation/score_calculator.cpp`, scores a finished schedule with the default components, built from nothing. The tests compare the incremental score with it.

Steps 1 to 4 add an opt-in constraint. Step 5 adds it to the defaults.

## 1. Change a constraint that exists

```python
import optimaru.employee_scheduling as es
from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost, MinRestCost, UndesiredDayCost, get_constraints
from optimaru.employee_scheduling.demo import generate_demo_data

schedule = generate_demo_data().to_core()
changed = {"undesired_day_cost", "min_rest_cost", "max_one_shift_per_day_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    UndesiredDayCost(weight=3, per_day=True),                          # heavier, one per shift
    MinRestCost(min_gap_minutes=720, level="soft"),                    # 12 hours, and soft
    MaxConsecutiveDaysCost(value=5),                                   # an opt-in constraint, picked
]                                                                      # max_one_shift_per_day_cost: dropped
es.solve(schedule, time_limit_seconds=10, constraints=picks)          # solved in place and returned
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.employee_scheduling.constraints import score

raw = es.constraint_costs(schedule, picks)  # raw cost of every constraint, per employee
print(score(raw, picks))                    # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`; the [guide](README.md#limit-a-constraint-to-some-people-or-shifts) has the scopes. There is no medium level. A JSON request states the same picks in `model_input.constraints`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost** per employee: positive for a violation, 0 for none. The engine applies the weight and the level. Pick the base by what the constraint reads:

| The constraint reads | Base | You write |
| --- | --- | --- |
| the runs of days an employee works | `DayPresenceConstraint` | `runCost(len, touchesEnd)` |
| an employee's minutes per week | `WeeklyMinutesConstraint` | `weekCost(totalMinutes)` |
| anything else about one employee's shifts | `EsUnitConstraint` (`optimaru::UnitConstraint`) | `cost(schedule, unit, members)` |
| something across employees | `EsGlobalConstraint` (`optimaru::GlobalConstraint`) | `reset()`, `on_unit_changed()`, `cost()` |

The example adds up one employee's shifts, so it is the third row.

**1. The component**, `cpp/es/score/constraint/unused_skill_cost.hpp`:

```cpp
#ifndef ES_SCORE_CONSTRAINT_UNUSED_SKILL_COST_HPP
#define ES_SCORE_CONSTRAINT_UNUSED_SKILL_COST_HPP

#include <bitset>

#include "es/score/constraint/common.hpp"

namespace es {

// Opt-in. Skills that an assigned shift leaves unused. Per employee: over their shifts, the skills
// they hold that some shift requires and this one does not. Pinned shifts are left out.
struct UnusedSkillCost final : EsUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;
    static constexpr const char* kDescription =
            "per employee: over their shifts, the skills they hold that some shift requires and this "
            "one does not (pinned shifts left out)";

    explicit UnusedSkillCost(double weight = kDefaultWeight)
        : EsUnitConstraint("unusedSkillCost", weight, kDefaultLevel) {}
    double cost(const EmployeeSchedule& s, int unit,
                const std::vector<int>& members) const override {
        const std::uint64_t held = s.employees[unit].skillMask;
        std::size_t c = 0;
        for (int i : members)
            if (!s.shifts[i].pinned)
                c += std::bitset<64>(held & ~s.shifts[i].requiredSkillBit).count();
        return static_cast<double>(c);
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_UNUSED_SKILL_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `unused_skill_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The weight is 1 also for an opt-in constraint: `kInDefaults = false` is what keeps it out of the default set. The level is `Hard` or `Soft`.
- A hard constraint returns whole numbers, because hard is rounded per employee.
- A reward returns 0 or less and sets `reward = true; level_flippable = false;` in its constructor (`DesiredDayCost`).
- Parameters come after the weight, each with a default that does nothing. Set `label` to tell the picks apart (`DayPatternCost`). A static `from(params)` makes the component from a pick and reads the parameters by their Python names, such as `params.get("value", 6)` in [`max_consecutive_days_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/max_consecutive_days_cost.hpp). Without parameters there is nothing to write.
- `worker_indices` and `shift_indices` need no code: a unit constraint with a scope is wrapped in `ScopedUnit`. The wrapper passes only the shifts in scope as `members`, so read an employee's shifts through `members` alone.
- Pinned shifts are history, so a constraint about single shifts skips them.
- `ScoreCalculator::prepare()` fills `skillMask` and `requiredSkillBit` before anything is scored. Only skills that some shift needs get a bit.

**2. The Python spec**, `optimaru/employee_scheduling/_constraints/unused_skill_cost.py`:

```python
from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class UnusedSkillCost(_Scoped):
    """Skills an assigned shift leaves unused, of those that some shift requires. Default: soft, weight 1."""

    name = "unused_skill_cost"
    in_defaults = False
    label_en = "Unused skills"
    label_ko = "쓰지 않는 기술"
    description_en = (
        "For each assigned shift, the skills its employee holds that some shift requires and this shift does not "
        "(pinned shifts are not counted). One unit of cost is one such skill on one shift; 0 means no employee "
        "with a spare skill covers a shift that does not need it."
    )
    description_ko = (
        "배정된 근무마다 직원이 가진 기술 중 이 근무에는 필요 없고 다른 근무에 필요한 기술의 수를 더합니다"
        "(고정 근무 제외). 그런 기술 하나가 비용 1입니다. 0이면 다른 근무에 필요한 기술을 가진 직원이 그 기술이 "
        "필요 없는 근무에 배정되지 않았습니다."
    )
```

- The class is there for the scope fields, which `_Scoped` gives a unit constraint, and for the Korean text. Without it the build writes one from `kDescription`, which has neither. A global constraint derives from `_EsConstraint`.
- Parameters are dataclass fields, with their limits in `bounds`. The JSON model is generated from the class.

Build and use it:

```sh
export OPTIMARU_USE_CASES=employee_scheduling
uv sync                                    # rebuilds optimaru.employee_scheduling._core
```

The build also writes `optimaru/employee_scheduling/_catalog.py` and the row in the guide. You do not have to commit them.

```python
from optimaru.employee_scheduling.constraints import UnusedSkillCost

picks = [*get_constraints(), UnusedSkillCost(weight=5)]
for picked in (None, picks):
    config = es.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = 1
    schedule = generate_demo_data().to_core()
    es.solve(schedule, config=config, constraints=picked)
    print(sum(es.constraint_costs(schedule, picks)["unused_skill_cost"]["costs"]))
```

On the demo (84 shifts, 12 workers) a default solve leaves that sum at 119; the solve that picks the constraint, at 102 (0.22.0).

## 3. Check it

**A test file of its own**, `tests/employee_scheduling/test_unused_skill_cost.py`: a case worked out by hand, one free of cost, and a solve that compares every score with a full recompute.

```python
"""unused_skill_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.employee_scheduling as es
from optimaru.employee_scheduling.constraints import UnusedSkillCost, get_constraints

from .._settings import step_limited


def roster(assigned):
    """Shifts on days 0, 1 and 2: the first needs skill A, the second none, the third B. Nobody needs C."""
    skills = ["A", "", "B"]
    shifts = [es.Shift(f"S{d}", es.minutes(d, 9), es.minutes(d, 17), "L", skill) for d, skill in enumerate(skills)]
    for shift, employee in zip(shifts, assigned, strict=True):
        shift.employee_index = employee
    return es.EmployeeSchedule([es.Employee("E0", {"A", "B", "C"}), es.Employee("E1", {"B"})], shifts)


@pytest.mark.parametrize(
    ("assigned", "unused"),
    [
        ([0, 0, 1], [3.0, 0.0]),  # E0: B on the first shift, A and B on the second
        ([0, 1, 1], [1.0, 1.0]),
        ([-1, -1, 1], [0.0, 0.0]),
    ],
)
def test_the_cost_by_hand(assigned, unused):
    costs = es.constraint_costs(roster(assigned), [UnusedSkillCost()])["unused_skill_cost"]["costs"]
    assert costs == unused


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "unused_skill_cost"]
    config = step_limited(es, 2_000)
    config.run.full_assert = True
    schedule = es.solve(roster([-1, -1, -1]), config=config, constraints=[*others, UnusedSkillCost(weight=10)])
    assert [shift.employee_index for shift in schedule.shifts] == [0, 1, 1]  # only E0 can take the first
```

```sh
uv run pytest -q tests/employee_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=employee_scheduling -DOPTIMARU_ENGINE_TESTS=OFF && cmake --build build -j
ctest --test-dir build --output-on-failure           # es_plugin_test
```

`es_plugin_test` makes 2,000 random moves on every constraint and compares each score with a full recompute. It takes yours at its defaults; the tests in `tests/` name no list of constraints. A constraint with parameters costs nothing there when its defaults do nothing: then add one with values that bite to `addEveryComponent()`.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
es.solve(generate_demo_data().to_core(), time_limit_seconds=1, random_seed=1,
         constraints=picks, full_assert=True)
```

## 4. Make it cheaper per move

With `cost()` alone the engine computes the whole employee again on every change. `delta_cost()` returns what one shift adds, given the others: exactly `cost(with the shift) - cost(without it)`, which the checks of step 3 test. The other functions are in [Adding a cost](../../adding-a-cost.md#2-the-component).

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a term per (employee, shift) | a table in `on_reset()`, `delta_cost()`, and the delta group | one table read | [`required_skill_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/required_skill_cost.hpp), [`desired_shift_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/desired_shift_cost.hpp) |
| a sum over pairs of one employee's shifts | `delta_cost()` over the other shifts, and the delta group | one pass over the employee's shifts | [`shift_overlap_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_overlap_cost.hpp), [`min_rest_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/min_rest_cost.hpp) |
| runs of days or weekly totals of one employee | `DayPresenceConstraint` / `WeeklyMinutesConstraint`, `cost()` alone | the whole employee again | [`max_consecutive_days_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/max_consecutive_days_cost.hpp), [`max_weekly_minutes_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/max_weekly_minutes_cost.hpp) |
| something several picks compute alike | a `SharedConstraintContext` (`shared_context_key()`, `bind_shared_context()`) | computed once for all of them | [`day_pattern_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/day_pattern_cost.hpp) |
| across employees | `EsGlobalConstraint` with `supports_member_change()` and `on_member_changed()` | what your update costs | [`shift_count_imbalance_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_count_imbalance_cost.hpp), [`shift_coverage_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_coverage_cost.hpp) |

The example is the first row. It takes two changes. The delta group is the one list you still edit by hand, because its constraints compute their deltas together.

**A table and a delta.** Skills never change during a solve, so a table holds the term (`<cstdint>` and `<vector>` come with `common.hpp`):

```cpp
    void on_reset(const EmployeeSchedule& s) override {
        shiftCount_ = static_cast<int>(s.shifts.size());
        spare_.assign(s.employees.size() * s.shifts.size(), 0);
        for (std::size_t e = 0; e < s.employees.size(); ++e) {
            const std::uint64_t held = s.employees[e].skillMask;
            for (std::size_t i = 0; i < s.shifts.size(); ++i) {
                spare_[e * s.shifts.size() + i] = static_cast<std::uint8_t>(
                        std::bitset<64>(held & ~s.shifts[i].requiredSkillBit).count());
            }
        }
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const EmployeeSchedule& s, int unit, const std::vector<int>&,
                      int entity) const override {
        return memberDelta(s, unit, entity);
    }
    double memberDelta(const EmployeeSchedule& s, int unit, int entity) const {
        if (s.shifts[entity].pinned) return 0.0;
        return spare_[static_cast<std::size_t>(unit) * shiftCount_ + entity];
    }

private:
    std::vector<std::uint8_t> spare_;  // (employee, shift) -> spare skills
    int shiftCount_ = 0;
```

Let `cost()` add up the same table over the members, and skip pinned shifts there too.

**The delta group.** Eight constraints about one shift or a pair of shifts share one evaluator, `EmployeeAssignmentDeltaGroup` in [`assignment_delta_group.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/assignment_delta_group.hpp). It computes all their deltas in one pass. To join it:

1. In the component, include `es/score/constraint/assignment_constraint.hpp` instead of `common.hpp`, and derive from `GroupableAssignmentConstraint` (also in the constructor).
2. In the group, include the component's header and add two members: `const UnusedSkillCost* unusedSkill_ = nullptr;` and `std::size_t unusedSkillIndex_ = NONE;`.
3. Recognize it in `add()`:

```cpp
        } else if (const auto* typed = dynamic_cast<const UnusedSkillCost*>(&constraint)) {
            if (unusedSkill_ != nullptr) duplicate_ = true;
            unusedSkill_ = typed;
            unusedSkillIndex_ = index;
        } else {
```

4. Fill its delta in `evaluate()`, next to the other terms per shift:

```cpp
        if (unusedSkill_ != nullptr)
            deltas[unusedSkillIndex_] = unusedSkill_->memberDelta(schedule, unit, entity);
```

Rules of the group:

- **Do both halves or neither.** A `GroupableAssignmentConstraint` that the group does not know switches the group off for all, which is slower than no delta at all (see the table in step 6). The calculator's `delta_group_count` is then 0 instead of 1.
- The group is also off when a member is picked twice, and when fewer than two of `shiftOverlapCost`, `maxOneShiftPerDayCost` and `minRestCost` are picked.
- Every member's delta must be a whole number (`has_integral_raw_deltas()`).
- A pick with a scope stays out of the group and uses its own `delta_cost()`.

## 5. Put it on the default path

Do this when every solve should use the constraint. Requests without `constraints` get it too, because `models.default_constraints()` reads `get_constraints()`.

Take out `static constexpr bool kInDefaults = false;` in the component and `in_defaults = False` in the Python class. What states a score at the defaults changes with it:

- `REFERENCE_SCORE` in `tests/employee_scheduling/_reference.py`: with the example it goes from `-602hard/357.34169soft` to `-602hard/351.34169soft`.
- `es::reference::score` in `tests/employee_scheduling/cpp/es_reference.hpp`, an independent recompute of the default constraints. `es_plugin_test` fails until it has the cost. Include `<bitset>` and the component's header, add the weight and the level to the two `static_assert`s, and the term to `shiftSoftDelta()`:

```cpp
inline std::int64_t shiftSoftDelta(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;  // settled history, as in shiftHardPenalty
    const std::int64_t spare = std::bitset<64>(emp.skillMask & ~shift.requiredSkillBit).count();
    return overlapWithDates(shift, emp.desiredDates)       // desiredDayCost (reward)
           - overlapWithDates(shift, emp.undesiredDates)   // undesiredDayCost (penalty)
           - spare;                                        // unusedSkillCost (penalty)
}
```

  Other kinds have other places: a hard one per shift, `shiftHardPenalty()`; a hard one per pair, `pairHardPenalty()`; runs, weeks or several employees, a sum of its own in `score()`.
- The tables in [README.md](README.md), [python.md](python.md), the Python docstrings, and `CHANGELOG.md`.
- The published results of [`benchmarks/employee-scheduling`](../../../benchmarks/employee-scheduling). The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

from optimaru.employee_scheduling.constraints import get_constraints

request = generate_demo_data(workers=24, days=28)
steps = 2_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    schedule = request.to_core()
    config = es.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    config.run.parallel_solver_count = 1
    start = time.perf_counter()
    es.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:14s} {steps / seconds / 1e6:5.2f} M steps/s  {schedule.score}")
```

Both lines take the same steps and end on the same score, `0hard/23040soft`.

Measured at the benchmark's medium size (336 shifts, 24 workers), 2 million steps, one thread of an Apple M4 Max, 0.20.0. Medians of three runs; the runs of one row differed by up to 3%, the builds by up to 5%.

| Solve | Steps per second |
| --- | --- |
| the defaults | 2.89 million |
| `get_constraints()`, the same picks | 2.87 million |
| the defaults + the constraint of step 2 (`cost()` alone) | 2.02 million |
| the defaults + the table and delta of step 4 | 2.39 million |
| the defaults + a group member that the group does not know | 1.67 million |
| the defaults + the constraint in the delta group (step 4) | 2.46 million |
| the example on by default (step 5) | 2.40 million |

**What it buys**: compare the scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    schedule = generate_demo_data(workers=48, days=28).to_core()
    es.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

Against CP-SAT: `uv run employee-scheduling-compare --seconds 10 --workers 8` in `benchmarks/employee-scheduling/cpsat` ([README](../../../benchmarks/employee-scheduling/README.md)). It solves each instance with the constraints the instance lists.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/es/score/constraint/<subject>_cost.hpp` | new | | table, delta, group base | `kInDefaults` |
| `_constraints/<subject>_cost.py` | new | | | `in_defaults` |
| `_catalog.py` | written by the build | | | rewritten |
| `cpp/es/score/constraint/assignment_delta_group.hpp` | | | the new member | |
| `tests/employee_scheduling/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/employee-scheduling/README.md` | the row, written by the build | | | defaults |
| `tests/employee_scheduling/cpp/es_reference.hpp`, `_reference.py` and the other tests | | | | the cost, expected scores |
| `benchmarks/employee-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
