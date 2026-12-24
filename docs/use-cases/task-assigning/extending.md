# Task assigning: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its six
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | two C++ test cases, six checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the default weight, the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `customerSwitchCost` counts how often an employee switches customers
between tasks. It keeps an employee's work for one customer together. Every snippet below was
compiled and run on optimaru 0.4.3, and those of steps 2 and 5 again, with every figure of
steps 2, 4, 5 and 6, on 0.20.0, the first release with a single scoring path. Timing results
may vary with the solver version.

## How a solution is scored

Every employee has an ordered list of tasks, done back to back; a task on no list is
unassigned. The score is kept per **unit**: one employee, with the tasks on its list as
its **members**, in execution order. A move changes one or two lists, and only those
are scored again, each as a whole.

There is one scoring path: every solve scores on a constraint assembly, one component per
constraint in `cpp/ta/score/constraint/`.

| | `ta.solve(solution)` | `ta.solve(solution, constraints=[...])` |
| --- | --- | --- |
| Scored by | the default assembly, `addDefaultConstraints` in `cpp/ta/constraints.hpp` | an assembly of your picks |
| Constraints | the six, at their defaults | the ones you list, with your settings |
| Parallel starts | `parallel_solver_count`, each start on an assembly of its own | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

A constraint costs the same per move whether it is on by default or picked: on the demo
instance (28 tasks, 8 employees), 2 million steps, one thread of an Apple M4 Max,
`ta.solve(solution)` runs at 8.3 million steps per second; [step 6](#6-measure) has the
script and a larger instance.

`cpp/ta/score/calculation/score_calculator.cpp` stays as a reference: a full recompute of the six
constraints at their default weights, which also fills in each task's employee and start
time. `ta_plugin_test` compares it with the default assembly on 300 random list layouts,
and `calculate_score` and the final score of `ta.solve(solution)` come from it; the search
never calls it. Steps 1 to 4 work on any assembly. Step 5 turns a constraint on by default.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import CriticalPriorityTaskEndTimeCost, UnassignedTasksCost, get_constraints
from optimaru.task_assigning.demo import generate_demo_data

solution = generate_demo_data()
changed = {"critical_priority_task_end_time_cost", "unassigned_tasks_cost", "minor_priority_task_end_time_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/task_assigning/constraints.py).
Stop here if the constraint you need is one of the six.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

[`score/constraint/common.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/common.hpp)
has no base that asks for less than the engine's own. A constraint over one employee is a
`TaUnitConstraint` (the engine's `UnitConstraint`), and the one function you write is
`cost(solution, unit, members)`. What the file gives you to build on:

| The constraint | Build on | You write | Example to copy |
| --- | --- | --- | --- |
| reads the tasks of one employee, in order | `TaUnitConstraint` | `cost()` | [`required_skill_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/required_skill_cost.hpp) |
| needs start or end times | the same, and `detail::walkChain()` | `cost()` with a callback per task end | `walkChain()` itself, in [`common.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/common.hpp) |
| sums the end times of one priority | `PriorityTaskEndTimeCostBase` | a constructor that names the priority | [`critical_priority_task_end_time_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/critical_priority_task_end_time_cost.hpp) |
| spans employees, or counts the tasks on no list | `TaGlobalConstraint` (the engine's `GlobalConstraint`) | `reset()`, `on_unit_changed()`, `cost()`, and `preview_cost()` ([step 4](#4-make-it-cheaper-per-move)) | [`unassigned_tasks_cost.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/unassigned_tasks_cost.hpp) |

The example reads one list in order. Four edits:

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

The name passed to the base, `"customerSwitchCost"`, is the struct name with a
lower-case first letter. Python derives `customer_switch_cost` from it.

The defaults live in these two constants and nowhere else; Python reads them through
`ta.constraint_info()`. `kDefaultLevel` is `Hard`, `Medium` or `Soft`, and the weight is
in units of that level. The score has four levels on those three (`domain.hpp`):

- hard is hard[0], and medium is soft[0]. Medium folds below hard (`kMediumFold`:
  `engine.hard = hard * 10^9 + medium`), so a medium constraint states its weight in medium
  units (`unassignedTasksCost`: 1) and no weight carries the 10^9. A hard or a medium
  constraint returns whole numbers, because both are rounded per employee.
- soft holds soft[1] and soft[2] together. `squaredMakespanCost` weighs 10^7 per squared
  minute there, which is what keeps it above the priority end times. A new soft constraint
  shares that level: with a weight far below 10^7 it decides between solutions of equal
  makespans, which here means the order of each employee's tasks, and its total shows in
  `soft2` (the soft level modulo 10^7).

**2. The assembly**, `cpp/ta/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<CustomerSwitchCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default score changes: the engine asks a constraint at weight 0 on no move.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/task_assigning/_constraints/customer_switch_cost.py`:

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

**4. Its default instance**, in `optimaru/task_assigning/constraints.py`: the import `from ._constraints.customer_switch_cost import CustomerSwitchCost`, `customer_switch_cost =
CustomerSwitchCost()` with the other instances, that instance in `_DEFAULTS`
before `unassigned_tasks_cost` (the per-employee constraints come first, the one global
last, as `list_constraints()` reports them), and both names in `__all__`.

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

On the demo instance that sum is 8. A default solve of the same length
(`constraints=None`) leaves it at 12.

What the engine does with the one function: when a move would change an employee's list, it
calls `cost()` on the whole candidate list and replaces what that employee contributed.
`members` is the list in execution order, so a constraint can read neighbours, as this one
does. It must read nothing but `(solution, unit, members)`: `Task::employee` and
`Task::startTime` are filled in only when a solve ends, so a constraint that needs times
takes them from `detail::walkChain()`. Data built once from the problem (tasks, employees, a
table made in `on_reset()`) is fine to read: it does not change between resets.

## 3. Check it

**Cases worked out by hand**, in `tests/task_assigning/cpp/ta_plugin_test.cpp`. One
next to the other single-component cases in `verifyPartialAssemblies()`:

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

And, in `verifyRawCostsByHand()`, a violating and a clean case of the raw cost per
employee, as every constraint has there.

```sh
cmake -B build -DOPTIMARU_USE_CASES=task_assigning && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The counts.** A seventh constraint fails six checks that count or list the catalog.
Update them:

- `ta_plugin_test.cpp`: `constraint_totals().size() == 6` in `verifyConstraintTotals()`,
  and `rows.size() == 6` and the `names()` list in `verifyCatalog()`. Add the new row
  there, before `unassignedTasksCost`. `rowIs()` expects a constraint that is on by default,
  so check the new row's fields directly (`!rows[5].default_enabled`);
- `tests/task_assigning/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list),
  `test_module_level_instances_keep_every_default` (the instances) and
  `test_constraint_info_reports_the_cpp_defaults` (the rows).

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
ta.solve(solution, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Run it once more with the constraint picked twice (`CustomerSwitchCost(weight=200),
CustomerSwitchCost(weight=1, exponent=2)`): the engine computes the raw cost of a
repeated pick once, and this checks that too. The 3,000 random moves of
`ta_plugin_test` run on the default assembly, where the constraint is at weight 0, so they
say nothing about its value.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `ta.constraint_info()`; add the row. The notebook
`examples/task-assigning.ipynb` prints the constraint list, and the docstrings of
`_core.pyi` name the constraints.

## 4. Make it cheaper per move

The engine previews a move before it makes one: it describes each list the move would
change as pieces of the lists as they are, asks every constraint what it would cost on
them, and applies only the move it takes. A constraint that answers from `cost()` alone gets
the candidate list written out and `cost()` called on it. In 2 million steps on the demo
instance the example's `cost()` at weight 200 ran 1.95 times a step (2.7 on `xlarge`, the
largest instance of [`benchmarks/task-assigning`](../../../benchmarks/task-assigning)). Two
things cut that: what one call does, and whether a preview needs the list written out.

**What one call does.** Lists are short, so one plain pass over `members` is the right
shape for `cost()`. The example compares one integer per task and has nothing left to
cut. A term behind strings or a lookup, such as the missing skills of an employee for a
task type, belongs in a table built in `on_reset()`, as `detail::TaskChains` builds its
own. The engine resets the assembly at the start, when the best solution is put back at
the end, for the final score and after every rejected compound move (this use case
switches none of them on); under `full_assert` it resets on every step.

**Answer a preview without the written-out list.** The six constraints of the use case do.
The five that sum along an employee's chain share one context, `detail::TaskChains` in
[`common.hpp`](../../../optimaru/task_assigning/cpp/ta/score/constraint/common.hpp): it walks a
candidate list once per preview and hands each of them its term, so a preview costs one
walk of each changed list however many of the five carry a weight
(`supports_piecewise_preview()`, `piecewise_cost()` and the context's `preview_unit()`).
`UnassignedTasksCost` answers from the sizes of the candidate lists. A constraint that sums
along the chain can join that walk: a term of its own in `TaskChains` (its id in `Term`,
its sum in `Walker::step()`) and a component derived from `detail::ChainTermConstraint`
with that id, as `squared_makespan_cost.hpp` is.

A new global constraint must answer previews too, with `supports_preview()` and
`preview_cost()` (see `unassigned_tasks_cost.hpp`): one that does not switches them off for
the whole assembly, which then applies, scores and undoes every move. With the example on by
default (step 5) that took the demo instance from 6.7 to 2.4 million steps per second, and
the example's `cost()` from 1.95 to 4.4 calls a step; the solve ended on the same score.
`verifyPreviews()` in `ta_plugin_test.cpp` checks every kind of preview against the score of
the applied move, on the default assembly and with shaped and repeated picks; `full_assert`
(step 3) makes the same comparison during a solve. From the first preview on, `cost()` is
called on lists that do not exist yet, which is why it may read only `(solution, unit,
members)`.

## 5. Put it on the default path

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`).
`ta.solve(solution)` scores on the default assembly, where the constraint already is, so
the weight turns it on. `ta_plugin_test` compares the default assembly with the full
recompute, `ScoreCalculator::score()`, on 300 random layouts, so it fails from the moment
the weight is not 0 until the recompute scores the constraint too.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 200.0;`.
It must be a whole number, because the full recompute adds in `int64`.

**2. Where the recompute reads it.** It never copies the number. Add
`customerSwitchWeight()` to `cpp/ta/constraints.hpp`, after `priorityWeight()`:

```cpp
inline std::int64_t customerSwitchWeight() {
    constexpr auto kWeight = static_cast<std::int64_t>(CustomerSwitchCost::kDefaultWeight);
    static_assert(kWeight == CustomerSwitchCost::kDefaultWeight &&
                          CustomerSwitchCost::kDefaultLevel == optimaru::Level::Soft,
                  "the full recompute adds a whole soft weight");
    return kWeight;
}
```

**3. The term.** In the loop over an employee's tasks of `ScoreCalculator::score()` in
`cpp/ta/score/calculation/score_calculator.cpp`, with `const Task* previous = nullptr;` declared before
the loop:

```cpp
            // customerSwitchCost: a task for another customer than the one
            // before it. A soft term, so it joins soft[2].
            if (previous != nullptr && previous->customer != task.customer)
                weightedEndTimeTotal += customerSwitchWeight();
            previous = &task;
```

The level decides which total a term joins: `Score` has four fields, and a hard term
adds to `missingSkillTotal`, a medium one to `unassignedTotal` and a soft one to
`weightedEndTimeTotal`, which must stay below 10^7.

The default solve then ran at 6.7 million steps per second, as the picks of step 2 at
weight 200 did, and ended on the same score: it is the same assembly.

**4. What else moves.** A constraint that is on by default changes every default score:

- three checks failed here: the catalog row of step 3 in `ta_plugin_test.cpp` and
  `test_constraint_info_reports_the_cpp_defaults` (both say weight 0, off by default),
  and `test_weight_none_means_the_component_default`, whose list of explicit default
  weights has six constraints. `ta_test`, the hand-computed scores of the full recompute,
  still passed: no case of it checks soft[2] on a list that mixes customers. Add a
  violating and a clean case there;
- the tables and the "six" in [README.md](README.md), [python.md](python.md),
  `constraints.py`, `__init__.py`, `_core.pyi`, `common.hpp` and `score_calculator.hpp`,
  and what `domain.hpp` says soft[2] holds;
- the CP-SAT model the benchmark compares against,
  [`external_solver.task_assigning.constraints`](https://github.com/optimaru/external-solver/blob/v0.3.1/src/external_solver/task_assigning/constraints.py)
  in external-solver: a plugin that subclasses the Python spec and takes its defaults from
  `constraint_info()`. Without the same constraint there,
  [`benchmarks/task-assigning`](../../../benchmarks/task-assigning) no longer compares one
  objective;
- the published results in `benchmarks/task-assigning/README.md`, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps, with one seed, without and with picks:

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

Both lines end on the same soft levels: the picks are the defaults, so both solves run the
same assembly with the same seed. If they differ after a change, a pick no longer means
what the default does.

| Million steps per second | Demo: 28 tasks, 8 employees | `xlarge`: 240 tasks, 32 employees |
| --- | --- | --- |
| six constraints | 8.3 | 5.3 |
| six + the constraint of step 2 at weight 0 | 8.5 | 5.7 |
| six + the constraint at weight 200 | 6.7 | 4.1 |
| seven constraints, on by default (step 5) | 6.7 | 4.2 |
| seven, with a global that answers no previews (step 4) | 2.4 | 1.3 |

Each is the median of three runs of 2 million steps, all in one session; `xlarge` has 12
customers. The row at weight 0 is the speed of the six alone, since the engine asks that
constraint on no move: it differs from the first row by the noise between builds.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    result = ta.solve(solution, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, result.score_hard, result.score_soft0, result.score_soft1, result.score_soft2)
```

This use case has no C++ quality bench. To compare the default before and after step 5,
solve with `constraints=None` from two checkouts, each with its own build. Against CP-SAT:
`uv run task-assigning-compare --seconds 10 --workers 8` in
`benchmarks/task-assigning/cpsat`
([README](../../../benchmarks/task-assigning/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ta/score/constraint/<subject>_cost.hpp` | new | | the walk it joins, if any | weight |
| `cpp/ta/constraints.hpp` | include, `emplace` | | | the weight for the full recompute |
| `_constraints/customer_switch_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/task_assigning/cpp/ta_plugin_test.cpp` | | cases, counts | | catalog row |
| `tests/task_assigning/test_constraint_specs.py` | | lists | | defaults |
| `docs/use-cases/task-assigning/README.md`, `python.md` | | table row | | defaults |
| `cpp/ta/score/constraint/common.hpp` | | | a term of `TaskChains`, if it joins | |
| `cpp/ta/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/task_assigning/cpp/ta_test.cpp` | | | | new cases |
| external-solver, `benchmarks/task-assigning` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
