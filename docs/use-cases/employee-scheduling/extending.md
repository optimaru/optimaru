# Employee scheduling: adding a constraint, step by step

Add a constraint to the roster in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its 30 constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level, shape or pick a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, three lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests that work a case out by hand or list the constraints |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, the delta group |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | one line of C++, one of Python, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `unusedSkillCost`: for each assigned shift, the skills its employee has that other shifts need and this one does not. It keeps people with many skills free for the shifts only they can take. The figures below were measured on 0.20.0. Paths that start with `cpp/` are under `optimaru/employee_scheduling/`.

## How a schedule is scored

- A **unit** is one employee; its **members** are the shifts assigned to them. A shift nobody works belongs to no unit. A move scores again only the employees it touches.
- Every solve searches on an **assembly**: one component per constraint you picked (`cpp/es/score/constraint/`).
- `cpp/es/constraints.hpp` holds two lists: `defaultConstraints()`, the eight defaults, and `catalogConstraints()`, all 30. The other 22 are **opt-in**: a caller has to pick them.
- Python builds a pick through `factory()` in [`cpp/bindings.cpp`](../../../optimaru/employee_scheduling/cpp/bindings.cpp): one entry per Python name, which also reads its parameters.
- `ScoreCalculator::score()` in `cpp/es/score/calculation/score_calculator.cpp` is the full recompute of the eight defaults, written by hand. A solve without `constraints=` reports its score, and `es_plugin_test` checks that the default assembly gives the same.

Steps 1 to 4 add a constraint to the catalog. Step 5 adds it to the defaults and the full recompute.

## 1. Change a constraint that exists

```python
import optimaru.employee_scheduling as es
from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost, MinRestCost, UndesiredDayCost, get_constraints
from optimaru.employee_scheduling.demo import generate_demo_data
from optimaru.employee_scheduling.models import to_schedule

schedule = to_schedule(generate_demo_data().model_input)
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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`; the [guide](README.md#limit-a-constraint-to-some-people-or-shifts) has the scopes. There is no medium level. A JSON request states the same picks in `model_input.constraints`.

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

// Soft, weight 1, opt-in: unusedSkillCost. Raw cost per employee = for each
// of its assigned, non-pinned shifts, the number of skills it holds that some
// shift requires and this shift does not, so 0 = nobody with a spare skill
// covers a shift that does not need it. Keeps multi-skilled workers free for
// the shifts only they can take.
struct UnusedSkillCost final : EsUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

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
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The weight is 1 also for an opt-in constraint: it is off because it is not in `defaultConstraints()`. The level is `Hard` or `Soft`.
- A hard constraint returns whole numbers, because hard is rounded per employee.
- A reward returns 0 or less and sets `reward = true; level_flippable = false;` in its constructor (`DesiredDayCost`).
- Parameters come after the weight, each with a default that does nothing. Set `label` to tell the picks apart (`DayPatternCost`).
- Pinned shifts are history, so a constraint about single shifts skips them.
- `ScoreCalculator::prepare()` fills `skillMask` and `requiredSkillBit` before anything is scored. Only skills that some shift needs get a bit.

**2. The catalog**, `cpp/es/constraints.hpp`: include the header, and add one line at the end of `catalogConstraints()`:

```cpp
    assembly.emplace<UnusedSkillCost>();
```

**3. The factory entry**, at the end of the table in `factory()` in `cpp/bindings.cpp`:

```cpp
            {"unused_skill_cost", [](const py::dict&) { return unitOf<UnusedSkillCost>(); }},
```

- The order is the same in `factory()`, `catalogConstraints()` and `SPEC_CLASSES`.
- A constraint with parameters reads them here by their Python names: `param<int>(p, "value", 6)`.
- `worker_indices` and `shift_indices` need no code: the factory wraps the constraint in `ScopedUnit`. The wrapper passes only the shifts in scope as `members`, so read an employee's shifts through `members` alone.

**4. The Python spec**, `optimaru/employee_scheduling/_constraints/unused_skill_cost.py`:

```python
from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class UnusedSkillCost(_Scoped):
    """Per assigned shift, the skills the employee holds that some shift requires and this
    one does not. Default: soft, weight 1."""

    name = "unused_skill_cost"
    label_en = "Unused skills"
    label_ko = "쓰지 않는 기술"
    description_en = (
        "For each assigned shift, the skills its employee holds that some shift requires and this shift does not "
        "(pinned shifts are not counted). One unit of cost is one such skill on one shift; 0 means no employee "
        "with a spare skill covers a shift that does not need it."
    )
    description_ko = (
        "배정된 근무마다, 맡은 직원이 가진 기술 가운데 어떤 근무에는 필요하지만 이 근무에는 필요하지 않은 기술의 "
        "수를 더합니다(고정 근무는 세지 않습니다). 근무 하나에서 그런 기술 하나가 비용 1이며, 0이면 남는 기술을 "
        "가진 직원이 그 기술이 필요 없는 근무를 맡은 경우가 없습니다."
    )
```

- `_Scoped` gives a unit constraint its scope fields. A global constraint derives from `_EsConstraint`.
- Parameters are dataclass fields, with their limits in `bounds`. The JSON model is generated from the class.

**5. Its place**, in `optimaru/employee_scheduling/constraints.py`: the import `from ._constraints.unused_skill_cost import UnusedSkillCost`, `UnusedSkillCost` at the end of `SPEC_CLASSES`, `unused_skill_cost = UnusedSkillCost()` with the other instances, and both names in `__all__`. Leave `_DEFAULTS` as it is.

Build and use it:

```sh
export OPTIMARU_USE_CASES=employee_scheduling
uv sync                                    # rebuilds optimaru.employee_scheduling._core
```

```python
from optimaru.employee_scheduling.constraints import UnusedSkillCost

picks = [*get_constraints(), UnusedSkillCost(weight=5)]
for picked in (None, picks):
    config = es.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = 1
    schedule = to_schedule(generate_demo_data().model_input)
    es.solve(schedule, config=config, constraints=picked)
    print(sum(es.constraint_costs(schedule, picks)["unused_skill_cost"]["costs"]))
```

On the demo (84 shifts, 12 workers) a default solve leaves that sum at 119; the solve that picks the constraint, at 102.

## 3. Check it

**A case worked out by hand**, one positive and one zero, in `tests/employee_scheduling/test_constraint_costs.py`:

```python
def test_unused_skill_cost():
    # Shifts need A (E0), nothing (E0) and B (E1). E0 holds A, B and C, but no shift needs C:
    # B is spare on the first shift (1), A and B on the second (2). E1 holds only B (0).
    shifts = [(0, 9, 8, "L", "A", 0), (1, 9, 8, "L", "", 0), (2, 9, 8, "L", "B", 1)]
    spec = UnusedSkillCost()
    assert raw(roster([es.Employee("E0", {"A", "B", "C"}), es.Employee("E1", {"B"})], shifts), spec) == [3.0, 0.0]
    exact = [(0, 9, 8, "L", "A", 0), (2, 9, 8, "L", "B", 1)]
    assert raw(roster([es.Employee("E0", {"A", "C"}), es.Employee("E1", {"B"})], exact), spec) == [0.0, 0.0]
```

**Incremental against full.** `es_plugin_test` makes 2,000 random moves on an assembly of every component and compares each score with a full recompute. Add the constraint to `addEveryComponent()` in `tests/employee_scheduling/cpp/es_plugin_test.cpp`:

```cpp
    calc.emplace<UnusedSkillCost>();
```

From Python, solve with every score checked. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
es.solve(to_schedule(generate_demo_data().model_input), time_limit_seconds=1, random_seed=1,
         constraints=picks, full_assert=True)
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the 31st:

| File | What to add |
| --- | --- |
| `es_plugin_test.cpp`, `verifyCatalog()` | 31 in both `rows.size() == 30`; `rowIs<UnusedSkillCost>(rows[24], "unusedSkillCost", Level::Soft, false, false)` after `workerDayCountInRangeCost`. The six global constraints after it move to `rows[25]`..`rows[30]` |
| `tests/employee_scheduling/test_constraint_specs.py` | the name in `NAMES` |
| [README.md](README.md) | the row in the opt-in table, equal to `es.constraint_info()` |
| `constraints.py`, `__init__.py`, `helpers.py`, `_core.pyi`, `cpp/es/score/constraint/common.hpp`, `cpp/es/constraints.hpp` | the counts of 30 and 22 in the text |

Then the whole suite:

```sh
cmake -B build -DOPTIMARU_USE_CASES=employee_scheduling -DOPTIMARU_ENGINE_TESTS=OFF
cmake --build build -j
ctest --test-dir build --output-on-failure           # es_demo, es_plugin_test
uv run pytest -q tests/employee_scheduling tests/test_constraints_contract.py
```

## 4. Make it cheaper per move

A unit constraint with `cost()` alone is correct, but the engine then computes the whole employee again on every change. `delta_cost()` returns what one shift adds, given the others. It must equal `cost(with the shift) - cost(without it)` exactly; the checks of step 3 test that.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a term per (employee, shift) | a table in `on_reset()`, `delta_cost()`, and the delta group | one table read | [`required_skill_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/required_skill_cost.hpp), [`desired_shift_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/desired_shift_cost.hpp) |
| a sum over pairs of one employee's shifts | `delta_cost()` over the other shifts, and the delta group | one pass over the employee's shifts | [`shift_overlap_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_overlap_cost.hpp), [`min_rest_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/min_rest_cost.hpp) |
| runs of days or weekly totals of one employee | `DayPresenceConstraint` / `WeeklyMinutesConstraint`, `cost()` alone | the whole employee again | [`max_consecutive_days_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/max_consecutive_days_cost.hpp), [`max_weekly_minutes_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/max_weekly_minutes_cost.hpp) |
| something several picks compute alike | a `SharedConstraintContext` (`shared_context_key()`, `bind_shared_context()`) | computed once for all of them | [`day_pattern_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/day_pattern_cost.hpp) |
| across employees | `EsGlobalConstraint` with `supports_member_change()` and `on_member_changed()` | what your update costs | [`shift_count_imbalance_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_count_imbalance_cost.hpp), [`shift_coverage_cost.hpp`](../../../optimaru/employee_scheduling/cpp/es/score/constraint/shift_coverage_cost.hpp) |

The example is the first row. It takes two changes.

**A table and a delta.** Skills never change during a solve, so the term becomes a table, filled once per solve (`<cstdint>` and `<vector>` come with `common.hpp`):

```cpp
    // One table per solve: (employee, shift) -> spare skills.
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

Do this when every solve should use the constraint. Requests without `constraints` get it too, because `models.default_constraints()` reads `get_constraints()`. `es_plugin_test` fails until the default assembly and the full recompute agree.

**1. The default set.** Add `assembly.emplace<UnusedSkillCost>();` to `defaultConstraints()` before `ShiftCountImbalanceCost` (unit constraints come before global ones). Keep the line in `catalogConstraints()`. In `constraints.py`, put `unused_skill_cost` in `_DEFAULTS` at the same place. The weight stays 1: the full recompute has no weights.

**2. The term**, in `cpp/es/score/calculation/score_calculator.cpp`. Include the header and `<bitset>`, add the weight and the level to the two `static_assert`s, and add the term to `ScoreCalculator::shiftSoftDelta()`:

```cpp
std::int64_t ScoreCalculator::shiftSoftDelta(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;  // settled history, as in shiftHardPenalty
    // unusedSkillCost: the required skills the employee holds that this shift does not need.
    const std::int64_t spare = std::bitset<64>(emp.skillMask & ~shift.requiredSkillBit).count();
    return overlapWithDates(shift, emp.desiredDates)       // desiredDayCost (reward)
           - overlapWithDates(shift, emp.undesiredDates)   // undesiredDayCost (penalty)
           - spare;                                        // unusedSkillCost (penalty)
}
```

Other kinds of constraints have other places: a hard one per shift, `shiftHardPenalty()`; a hard one per pair, `pairHardPenalty()`; runs, weeks or several employees, a sum of its own in `ScoreCalculator::score()`.

**3. What states the defaults**, and changes with them:

- `verifyCatalog()` in `es_plugin_test.cpp`: `defaults.size() == 9`, the new row at `defaults[7]` and `shiftCountImbalanceCost` at `defaults[8]`. The opt-in rows start at `rows[9]`, without the new constraint.
- The tests that count or list the eight defaults, in `test_constraint_specs.py` and `test_scheduling.py`.
- `REFERENCE_SCORE` in `tests/employee_scheduling/_reference.py`: with the example it goes from `-602hard/357.34169soft` to `-602hard/351.34169soft`.
- The tables and the word "eight" in [README.md](README.md), [python.md](python.md), `constraints.py`, `__init__.py`, `helpers.py`, `_core.pyi`, `bindings.cpp`, `constraints.hpp`, `common.hpp` and `score_calculator.cpp`.
- The CP-SAT model of the benchmark, `external_solver.employee_scheduling` in [external-solver](https://github.com/optimaru/external-solver): one plugin per constraint, which subclasses the spec of step 2 and adds `build()`. An opt-in constraint needs one too, for requests that pick it.
- The published results of [`benchmarks/employee-scheduling`](../../../benchmarks/employee-scheduling) and `CHANGELOG.md`.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

from optimaru.employee_scheduling.constraints import get_constraints

request = generate_demo_data(workers=24, days=28)
steps = 2_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    schedule = to_schedule(request.model_input)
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

With the eight defaults, both lines take the same steps and end on the same score, `0hard/23040soft`.

Measured at the benchmark's medium size (336 shifts, 24 workers), 2 million steps, one thread of an Apple M4 Max, 0.20.0. Medians of three runs; the runs of one row differed by up to 3%, the builds by up to 5%.

| Solve | Steps per second |
| --- | --- |
| default, eight constraints | 2.89 million |
| `get_constraints()`, eight constraints | 2.87 million |
| eight + the constraint of step 2 (`cost()` alone) | 2.02 million |
| eight + the table and delta of step 4 | 2.39 million |
| eight + a group member that the group does not know | 1.67 million |
| eight + the constraint in the delta group (step 4) | 2.46 million |
| default, nine constraints (step 5) | 2.40 million |

**What it buys**: compare the scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    schedule = to_schedule(generate_demo_data(workers=48, days=28).model_input)
    es.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

Against CP-SAT: `uv run employee-scheduling-compare --seconds 10 --workers 8` in `benchmarks/employee-scheduling/cpsat` ([README](../../../benchmarks/employee-scheduling/README.md)). It solves each instance with the constraints the instance lists.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/es/score/constraint/<subject>_cost.hpp` | new | | table, delta, group base | |
| `cpp/es/constraints.hpp` | include, `catalogConstraints()` | | | `defaultConstraints()` |
| `cpp/bindings.cpp` | factory entry | | | counts in the text |
| `_constraints/unused_skill_cost.py`, `constraints.py` | spec (new file); import, instance, `SPEC_CLASSES`, `__all__` | | | `_DEFAULTS` |
| `cpp/es/score/constraint/assignment_delta_group.hpp` | | | the new member | |
| `tests/employee_scheduling/test_constraint_costs.py` | | case | | |
| `tests/employee_scheduling/cpp/es_plugin_test.cpp` | | `addEveryComponent()`, catalog | | catalog |
| `tests/employee_scheduling/test_constraint_specs.py` | | `NAMES` | | default lists |
| `docs/use-cases/employee-scheduling/README.md` | | table row | | defaults |
| `cpp/es/score/calculation/score_calculator.cpp` | | | | the term, `static_assert`s |
| `tests/employee_scheduling/_reference.py`, `test_scheduling.py` | | | | expected scores |
| external-solver, `benchmarks/employee-scheduling` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
