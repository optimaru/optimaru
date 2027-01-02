# Task assigning: adding a constraint, step by step

Add a constraint to task assigning in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, what states the defaults |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `customerSwitchCost`: the times an employee goes from a task of one customer to a task of another. It keeps an employee's work for one customer together.

## How a solution is scored

- The score is kept per **unit**. A unit is one employee; its **members** are the tasks on their list, in order. A move changes one or two lists, and only those are scored again, each as a whole.
- Every solve searches on an assembly of components (`cpp/ta/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. A constraint costs the same per move in both.
- `calculate_score` builds the same default assembly from nothing, and fills in each task's employee and start time. The tests compare the score kept move by move with such a fresh one.
- `tests/task_assigning/cpp/ta_reference.hpp` counts the default score a second way, without the components. `ta_plugin_test` compares the default assembly with it on random plans.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Off by default (weight 0). Changes of customer along an employee's list. Per employee: the
// consecutive task pairs whose customers differ.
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
- The name given to the base is the struct name with a lower-case first letter. Python derives `customer_switch_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`, and the weight is in units of that level, without the 10^9 of the medium fold.
- A hard or a medium constraint returns whole numbers: both are rounded per employee.
- A new soft constraint shares the soft level with `squaredMakespanCost`, which weighs 10^7 per squared minute. With a weight far below that it decides between solutions of equal makespans, and its total shows in `soft2`.

**2. The Python spec**, `optimaru/task_assigning/_constraints/customer_switch_cost.py`:

```python
from ..._constraint import Constraint


class CustomerSwitchCost(Constraint):
    """Times an employee goes from one customer's task to another's. Default: soft, weight 0 (off)."""

    name = "customer_switch_cost"
    label_en = "Customer switches"
    label_ko = "고객 전환"
    description_en = (
        "For each employee: the number of consecutive tasks on its list that are for different customers. "
        "One unit of cost is one switch; 0 means all tasks of every employee are for one customer."
    )
    description_ko = (
        "직원마다 이어지는 두 작업의 고객이 서로 다른 횟수를 더합니다. 고객이 한 번 바뀔 때마다 비용이 "
        "1이며, 0이면 모든 직원이 각자 한 고객의 작업만 맡습니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and the engine asks it on no move.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=task_assigning
uv sync                                    # rebuilds optimaru.task_assigning._core
```

The build also rewrites `optimaru/task_assigning/_catalog.py`, which imports the class and makes its instance `customer_switch_cost`. Commit that file with yours.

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

**A test file of its own**, `tests/task_assigning/test_customer_switch_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""customer_switch_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import CustomerSwitchCost, get_constraints, score


def solution(*lists):
    """Four tasks of 10 minutes: 0 and 3 for customer 0, 1 and 2 for customer 1."""
    tasks = [ta.Task(str(i), task_type=0, customer=customer) for i, customer in enumerate((0, 1, 1, 0))]
    employees = [ta.Employee(f"e{i}", tasks=assigned) for i, assigned in enumerate(lists)]
    return ta.TaskAssigningSolution(
        [ta.TaskType("T", base_duration=10)], [ta.Customer("a"), ta.Customer("b")], tasks, employees
    )


@pytest.mark.parametrize(
    ("lists", "costs"),
    [
        (([0, 1, 2, 3], []), [2, 0]),  # to customer 1 and back
        (([0, 1], [2, 3]), [1, 1]),
        (([0, 3], [1, 2]), [0, 0]),
    ],
)
def test_the_cost_by_hand(lists, costs):
    assert ta.constraint_costs(solution(*lists))["customer_switch_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    raw = ta.constraint_costs(solution([0, 1, 2, 3]))
    others = [spec for spec in get_constraints() if spec.name != "customer_switch_cost"]
    assert score(raw, [*others, CustomerSwitchCost(weight=3)]).soft == score(raw, others).soft - 6


def test_a_solve_keeps_the_score_right():
    problem = solution([], [])
    config = ta.SolverConfig()
    config.stop.step_limit = 5_000
    others = [spec for spec in get_constraints() if spec.name != "customer_switch_cost"]
    ta.solve(problem, config=config, constraints=[*others, CustomerSwitchCost(weight=200)], full_assert=True)
    # Two tasks each, and nobody changes customer.
    assert sum(ta.constraint_costs(problem)["customer_switch_cost"]["costs"]) == 0
```

```sh
uv run pytest -q tests/task_assigning tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=task_assigning && cmake --build build -j
ctest --test-dir build --output-on-failure
```

The other tests find the new constraint by themselves. `ta_plugin_test` walks at random and solves with every constraint at a weight, and compares each score, and the previewed one, with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `ta.constraint_info()`, and a line to `CHANGELOG.md`.

**On a solution of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ta.solve(solution, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same. Run it once more with the constraint picked twice (`CustomerSwitchCost(weight=200), CustomerSwitchCost(weight=1, exponent=2)`), which checks that a repeated pick shares its raw cost correctly.

## 4. Make it cheaper per move

The engine asks what a move would cost before it makes it (a **preview**), and makes only the moves it takes. A constraint with `cost()` alone gets the candidate list written out and `cost()` called on it, about 2 times per step here.

- **Keep `cost()` to one pass over `members`.** Lists are short. The example compares one integer per task and has nothing left to cut.
- **Put lookups in a table.** Build it in `on_reset()`, as `detail::TaskChains` does for the missing skills. A reset runs at the start and the end of a solve, not per move (under `full_assert` it runs on every step).
- **Join the shared walk.** The constraints that sum along a list share `detail::TaskChains`, which walks a candidate list once for all of them. Add a term to it (its id in `Term`, its sum in `Walker::step()`) and derive the component from `detail::ChainTermConstraint` with that id, as `squared_makespan_cost.hpp` does.
- **A global constraint must answer previews**, with `supports_preview()` and `preview_cost()`, as `unassigned_tasks_cost.hpp` does. One that does not switches them off for the whole assembly: the demo instance fell from 6.7 to 2.4 million steps per second.

`verifyPreviews()` in `ta_plugin_test.cpp` and `full_assert` check previews against the score of the applied move.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 200.0;`. On the soft level it shows in `soft2`, which must stay below 10^7. What states a score at the defaults changes with it:

- `score()` in `tests/task_assigning/cpp/ta_reference.hpp`. Add the cost there, without calling the component. `ta_plugin_test` fails until both agree.
- A line for the constraint in `verifyCatalog()` of `ta_plugin_test.cpp`.
- The tables in [README.md](README.md) and [python.md](python.md), the score levels in `domain.hpp` and the Python docstrings.
- The published results of [`benchmarks/task-assigning`](../../../benchmarks/task-assigning) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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
| `cpp/ta/score/constraint/common.hpp` | | | a term of `TaskChains`, if it joins | |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/task_assigning/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/task-assigning/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/task_assigning/cpp/ta_plugin_test.cpp` | | | | a catalog line |
| `tests/task_assigning/cpp/ta_reference.hpp` | | | | the same cost |
| `benchmarks/task-assigning` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
