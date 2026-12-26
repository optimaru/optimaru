# Task assigning: adding a constraint, step by step

Add a constraint to task assigning in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its six constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `customerSwitchCost`: the times an employee goes from a task of one customer to a task of another. It keeps an employee's work for one customer together.

## How a solution is scored

- The score is kept per **unit**. A unit is one employee; its **members** are the tasks on their list, in order. A move changes one or two lists, and only those are scored again, each as a whole.
- Every solve searches on an assembly of components (`cpp/ta/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. A constraint costs the same per move in both.
- A default solve and `calculate_score` report the score of the full recompute, `ScoreCalculator` in `cpp/ta/score/calculation/score_calculator.cpp`: the six written out by hand. It also fills in each task's employee and start time. Tests check that both give the same score.

## 1. Change a constraint that exists

```python
import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import CriticalPriorityTaskEndTimeCost, UnassignedTasksCost, get_constraints
from optimaru.task_assigning.demo import generate_demo_data

solution = generate_demo_data()
changed = {"critical_priority_task_end_time_cost", "unassigned_tasks_cost", "minor_priority_task_end_time_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    CriticalPriorityTaskEndTimeCost(weight=8),                          # heavier (default 4)
    UnassignedTasksCost(level="hard"),                                  # medium by default
]                                                                       # minor_priority_task_end_time_cost: dropped
result = ta.solve(solution, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished solution with other picks:

```python
from optimaru.task_assigning.constraints import score

raw = ta.constraint_costs(result.to_core(), picks)  # raw cost of every constraint, per employee
print(score(raw, picks))                            # the score those picks give this solution
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick what to build on, in [`score/constraint/common.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/common.hpp):

| The constraint | Build on | You write | Example to copy |
| --- | --- | --- | --- |
| reads the tasks of one employee, in order | `TaUnitConstraint` | `cost()` | [`required_skill_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/required_skill_cost.hpp) |
| needs start or end times | the same, and `detail::walkChain()` | `cost()` with a callback per task end | `walkChain()` itself, in `common.hpp` |
| sums the end times of one priority | `PriorityTaskEndTimeCostBase` | a constructor that names the priority | [`critical_priority_task_end_time_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/critical_priority_task_end_time_cost.hpp) |
| spans employees, or counts the tasks on no list | `TaGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()`, and `preview_cost()` ([step 4](#4-make-it-cheaper-per-move)) | [`unassigned_tasks_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/unassigned_tasks_cost.hpp) |

The example reads one list in order.

**1. The component**, `optimaru/task_assigning/cpp/ta/score/constraint/customer_switch_cost.hpp`:

```cpp
#ifndef TA_SCORE_CONSTRAINT_CUSTOMER_SWITCH_COST_HPP
#define TA_SCORE_CONSTRAINT_CUSTOMER_SWITCH_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// Soft, off by default (weight 0): customerSwitchCost — the times an employee
// goes from a task of one customer to a task of another. Raw cost per
// employee = the number of consecutive task pairs on its list whose customers
// differ, so 0 = all of the employee's tasks are for one customer. It keeps
// an employee's work for one customer together.
struct CustomerSwitchCost final : TaUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit CustomerSwitchCost(double weight = kDefaultWeight)
        : TaUnitConstraint("customerSwitchCost", weight, kDefaultLevel) {}
    double cost(const TaskAssigningSolution& solution, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t switches = 0;
        for (std::size_t i = 1; i < members.size(); ++i) {
            if (solution.tasks[members[i]].customer != solution.tasks[members[i - 1]].customer)
                ++switches;
        }
        return static_cast<double>(switches);
    }
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_CUSTOMER_SWITCH_COST_HPP
```

Rules for the component:

- `cost()` reads nothing but `(solution, unit, members)`: the engine also calls it on lists that do not exist yet. Data built once from the problem, such as a table made in `on_reset()`, is fine to read.
- `Task::employee` and `Task::startTime` are filled in only when a solve ends. Take times from `detail::walkChain()`.
- The name is the struct name with a lower-case first letter. Python derives `customer_switch_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level, without the 10^9 of the medium fold.
- A hard or a medium constraint returns whole numbers: both are rounded per employee.
- A new soft constraint shares the soft level with `squaredMakespanCost`, which weighs 10^7 per squared minute. With a weight far below that it decides between solutions of equal makespans, and its total shows in `soft2`.

**2. The assembly**, `cpp/ta/constraints.hpp`: include the header and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<CustomerSwitchCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score and the engine asks it on no move.

**3. The Python spec**, `optimaru/task_assigning/_constraints/customer_switch_cost.py`:

```python
from ..._constraint import Constraint


class CustomerSwitchCost(Constraint):
    """Times an employee goes from one customer's task to another's. Opt-in: soft, weight 0."""

    name = "customer_switch_cost"
    label_en = "Customer switches"
    label_ko = "고객 전환"
    description_en = (
        "For each employee: the number of consecutive tasks on its list that are for different customers. "
        "One unit of cost is one switch; 0 means all tasks of every employee are for one customer."
    )
    description_ko = (
        "직원마다 목록에서 연달아 놓인 두 작업의 고객이 서로 다른 횟수를 셉니다. 고객이 바뀌는 1회가 비용 "
        "1이며, 0이면 모든 직원이 한 고객의 작업만 맡습니다."
    )
```

**4. Its default instance**, in `optimaru/task_assigning/constraints.py`: the import `from ._constraints.customer_switch_cost import CustomerSwitchCost`, `customer_switch_cost = CustomerSwitchCost()` with the other instances, that instance in `_DEFAULTS` before `unassigned_tasks_cost` (the per-employee constraints come first, the global last), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=task_assigning
uv sync                                    # rebuilds optimaru.task_assigning._core
```

```python
from optimaru.task_assigning.constraints import CustomerSwitchCost

others = [spec for spec in get_constraints() if spec.name != "customer_switch_cost"]
picks = [*others, CustomerSwitchCost(weight=200)]
config = ta.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = ta.solve(solution, config=config, constraints=picks)
print(sum(ta.constraint_costs(result.to_core(), picks)["customer_switch_cost"]["costs"]))
```

On the demo instance this prints 8. A default solve of the same length leaves it at 12 (0.20.0).

## 3. Check it

**Cases worked out by hand**, in `tests/task_assigning/cpp/ta_plugin_test.cpp`. One in `verifyPartialAssemblies()`, below, and in `verifyRawCostsByHand()` a violating and a clean case.

```cpp
    {  // customerSwitchCost alone: four tasks for customers 0, 1, 1, 0 in a
        // row -> the employee changes customer twice; at weight 3 that is 6
        // on soft[2].
        Builder b;
        const int other = b.addCustomer();
        b.addEmployee({});
        const int first = b.addTask(10);
        const int second = b.addTask(10, {}, Priority::MINOR, /*minStart*/ 0, other);
        const int third = b.addTask(10, {}, Priority::MINOR, /*minStart*/ 0, other);
        const int fourth = b.addTask(10);
        b.solution.employees[0].tasks = {first, second, third, fourth};
        DecomposedCalculator calculator;
        calculator.emplace<CustomerSwitchCost>(3.0);
        checkScore("customerSwitchCost alone (3 * 2)", scoreWith(calculator, b.solution),
                   Score{0, 0, 0, -6});
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=task_assigning && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the seventh:

| File | What to add |
| --- | --- |
| `tests/task_assigning/cpp/ta_plugin_test.cpp` | the count of 6 in `verifyConstraintTotals()`; in `verifyCatalog()` the count, the name, and the new row before `unassignedTasksCost`, checked field by field (`!rows[5].default_enabled`), because `rowIs()` expects a constraint that is on by default |
| `tests/task_assigning/test_constraint_specs.py` | the name in `test_list_constraints_matches_the_spec_names`, the instance in `test_module_level_instances_keep_every_default`, the row in `test_constraint_info_reports_the_cpp_defaults` |
| [README.md](README.md) | the row in the constraint table, equal to `ta.constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ta.solve(solution, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here: at weight 0 a wrong score would not show. Run it once more with the constraint picked twice (`CustomerSwitchCost(weight=200), CustomerSwitchCost(weight=1, exponent=2)`), which checks that a repeated pick shares its raw cost correctly.

## 4. Make it cheaper per move

The engine asks what a move would cost before it makes it (a **preview**), and makes only the moves it takes. A constraint with `cost()` alone gets the candidate list written out and `cost()` called on it, about 2 times per step here.

- **Keep `cost()` to one pass over `members`.** Lists are short. The example compares one integer per task and has nothing left to cut.
- **Put lookups in a table.** Build it in `on_reset()`, as `detail::TaskChains` does for the missing skills. A reset runs at the start and the end of a solve, not per move (under `full_assert` it runs on every step).
- **Join the shared walk.** The five constraints that sum along a list share `detail::TaskChains`, which walks a candidate list once for all of them. Add a term to it (its id in `Term`, its sum in `Walker::step()`) and derive the component from `detail::ChainTermConstraint` with that id, as `squared_makespan_cost.hpp` does.
- **A global constraint must answer previews**, with `supports_preview()` and `preview_cost()`, as `unassigned_tasks_cost.hpp` does. One that does not switches them off for the whole assembly: the demo instance fell from 6.7 to 2.4 million steps per second.

`verifyPreviews()` in `ta_plugin_test.cpp` and `full_assert` check previews against the score of the applied move.

## 5. Put it on the default path

Do this when every solve should use the constraint. `ta_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 200.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. Where the recompute reads it.** Add `customerSwitchWeight()` to `cpp/ta/constraints.hpp`, after `priorityWeight()`:

```cpp
inline std::int64_t customerSwitchWeight() {
    constexpr auto kWeight = static_cast<std::int64_t>(CustomerSwitchCost::kDefaultWeight);
    static_assert(kWeight == CustomerSwitchCost::kDefaultWeight &&
                          CustomerSwitchCost::kDefaultLevel == optimaru::Level::Soft,
                  "the full recompute adds a whole soft weight");
    return kWeight;
}
```

**3. The term**, in the loop over an employee's tasks of `ScoreCalculator::score()` in `cpp/ta/score/calculation/score_calculator.cpp`, with `const Task* previous = nullptr;` declared before the loop:

```cpp
            // customerSwitchCost: a task for another customer than the one
            // before it. A soft term, so it joins soft[2].
            if (previous != nullptr && previous->customer != task.customer)
                weightedEndTimeTotal += customerSwitchWeight();
            previous = &task;
```

The level decides the total a term joins: hard `missingSkillTotal`, medium `unassignedTotal`, soft `weightedEndTimeTotal`, which must stay below 10^7.

**4. What states the default set or a score**, and changes with it

- The catalog row in `ta_plugin_test.cpp` and in `test_constraint_info_reports_the_cpp_defaults`: the weight, and that it is on by default.
- `test_weight_none_means_the_component_default`: its list of default weights.
- `ta_test.cpp`: add a violating and a clean case. No case there checks `soft2` on a list that mixes customers.
- The tables and counts in [README.md](README.md) and [python.md](python.md), the C++ comments (`domain.hpp` says what soft[2] holds) and the Python docstrings.
- The CP-SAT model, [`external_solver.task_assigning.constraints`](https://github.com/optimaru/external-solver/blob/v0.3.1/src/external_solver/task_assigning/constraints.py) in external-solver, and then the published results of [`benchmarks/task-assigning`](../../../benchmarks/task-assigning) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed, without and with picks.

```python
import time

import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import get_constraints
from optimaru.task_assigning.demo import generate_demo_data

solution = generate_demo_data()
steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    config = ta.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    result = ta.solve(solution, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  soft {result.score_soft1} / {result.score_soft2}")
```

Both lines must end on the same soft levels. If they differ, a pick no longer means what the default does.

Measured with optimaru 0.20.0 (one thread of an Apple M4 Max, 2 million steps, median of three runs). `xlarge` is the largest instance of the benchmark.

| Million steps per second | Demo: 28 tasks, 8 employees | `xlarge`: 240 tasks, 32 employees |
| --- | --- | --- |
| six constraints | 8.3 | 5.3 |
| six + the example at weight 0 | 8.5 | 5.7 |
| six + the example at weight 200 | 6.7 | 4.1 |
| seven constraints, on by default (step 5) | 6.7 | 4.2 |
| seven, with a global that answers no previews (step 4) | 2.4 | 1.3 |

The first two rows run the same constraints: their difference is noise between builds.

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    result = ta.solve(solution, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, result.score_hard, result.score_soft0, result.score_soft1, result.score_soft2)
```

There is no C++ quality bench. To compare the default before and after step 5, solve with `constraints=None` from two checkouts, each with its own build. Against CP-SAT: `uv run task-assigning-compare --seconds 10 --workers 8` in `benchmarks/task-assigning/cpsat` ([README](../../../benchmarks/task-assigning/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ta/score/constraint/<subject>_cost.hpp` | new | | the walk it joins, if any | weight |
| `cpp/ta/constraints.hpp` | include, `emplace` | | | the weight for the full recompute |
| `_constraints/customer_switch_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/task_assigning/cpp/ta_plugin_test.cpp` | | cases, counts | | catalog row |
| `tests/task_assigning/test_constraint_specs.py` | | lists | | defaults |
| `docs/use-cases/task-assigning/README.md`, `python.md` | | table row | | defaults |
| `cpp/ta/score/constraint/common.hpp` | | | a term of `TaskChains`, if it joins | |
| `cpp/ta/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/task_assigning/cpp/ta_test.cpp` | | | | new cases |
| external-solver, `benchmarks/task-assigning` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
