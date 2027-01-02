# Task assigning

Give every task to an employee and put each employee's tasks in order, so that nobody lacks a required skill, the work ends early, and urgent tasks come first.

Derived from the Timefold Quickstarts `task-assigning` example (Apache-2.0), translated and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import task_assigning as ta
from optimaru.task_assigning.demo import generate_demo_data

solution = generate_demo_data()
result = ta.solve(solution, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_soft0, result.score_soft1, result.score_soft2)
```

The demo has 4 task types, 4 customers, 8 employees and 28 tasks. The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per employee: `tasks`, the ids of their tasks in the order they do them, back to back. A task on no list is unassigned. Times are whole minutes from the start of the plan.

| Field | Meaning |
|---|---|
| task type `code`, `base_duration` | its id, and the minutes the task takes the employee who knows the customer best |
| task type `required_skills` ([]) | what an employee must have; charged per missing skill |
| task `task_type_code`, `customer_id` | what kind of task, and for whom |
| task `min_start_time` (0) | the task starts at the earliest here, else right after the one before it |
| task `priority` ("MINOR") | `"MINOR"`, `"MAJOR"` or `"CRITICAL"` |
| employee `skills` ([]) | what they can do |
| employee `customer_to_affinity` ({}) | per customer id, how long a task takes them: `"HIGH"` 1 x `base_duration`, `"MEDIUM"` 2 x, `"LOW"` 3 x, `"NONE"` or not listed 4 x |

A solved task carries its `start_time`. These raise `ValueError`:

- a repeated or unknown id, or a task on two lists;
- a `min_start_time` above 2^20 minutes. Count from the start of the plan, not from an epoch;
- a `base_duration` above 2^26, or durations that add up to more than 2^26 minutes at the slowest affinity.

## Constraints

| Constraint (Python name) | C++ component | Score level | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|---|
| `required_skill_cost` | `RequiredSkillCost` | hard[0] | hard | 1 | per employee: required skills of its tasks' types it lacks |
| `squared_makespan_cost` | `SquaredMakespanCost` | soft[1] | soft | 10^7 | per employee: (end of its last task)^2, minutes^2 |
| `critical_priority_task_end_time_cost` | `CriticalPriorityTaskEndTimeCost` | soft[2] | soft | 4 | per employee: summed end times of its CRITICAL tasks (min) |
| `major_priority_task_end_time_cost` | `MajorPriorityTaskEndTimeCost` | soft[2] | soft | 2 | per employee: summed end times of its MAJOR tasks (min) |
| `minor_priority_task_end_time_cost` | `MinorPriorityTaskEndTimeCost` | soft[2] | soft | 1 | per employee: summed end times of its MINOR tasks (min) |
| `unassigned_tasks_cost` | `UnassignedTasksCost` | soft[0] | **medium** | 1 | global: tasks on no employee's list |
| `disruption_cost` | `DisruptionCost` | soft[2] | soft | 1 (needs a reference plan; in no default set) | per employee: tasks its reference queue held that are on another employee or unassigned, plus `predecessor_weight` per task whose predecessor changed ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Any of them can take any of the three levels, and none is a reward.

**The four score levels.** A solved model has `score_hard`, `score_soft0`, `score_soft1` and `score_soft2`, the most important first:

- One missing skill outweighs any number of unassigned tasks below 10^9.
- `score_soft1` and `score_soft2` share the soft level. The weight 10^7 of `squared_makespan_cost` keeps the first above the second.
- A weight is in units of its level, never with the 10^9 in it. `UnassignedTasksCost(level="hard")` costs one hard unit per task.
- Medium counts toward the hard score here. Hard and medium costs are rounded per employee, and `clip=False` with an offset is refused on both.
- `squared_makespan_cost` sums the squared end times of all employees. It is not the latest end time.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each employee, and the one total of `unassigned_tasks_cost`:

```python
from optimaru.task_assigning.constraints import CriticalPriorityTaskEndTimeCost, get_constraints

ta.solve(solution, constraints=[
    *get_constraints(),
    CriticalPriorityTaskEndTimeCost(exponent=2, offset=120),  # + (critical end times beyond 120)^2
])
```

## How it searches

- **Start**: each task goes where it costs least, in the order given (cheapest insertion).
- **Moves**: move a task (`moves.relocate_weight`, 0.4), swap two (`list_swap_weight`, 0.3), reverse a stretch (`two_opt_weight`, 0.1), move a short run (`or_opt_weight`, 0.1), swap the ends of two lists (`tail_swap_weight`, 0.1), and ruin and recreate. There is no move of its own.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 8 x the number of tasks, between 400 and 3,200.
- **Every task ends up on a list.** The search never leaves one out, so a task nobody has the skills for is assigned at a hard cost and `score_soft0` is 0.

## Enterprise constraints

These 7 constraints belong to the optimaru Enterprise edition, which the optimaru API runs. This engine declares them but does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. They take the same five knobs as every constraint, and the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `employee_workload_balance_cost` | soft | none | The gap between the employee with the most task minutes and the one with the fewest. One unit of cost is one minute; 0 means everyone works as long. |
| `forbidden_employee_cost` | hard | `forbidden` | Tasks done by an employee listed against them in forbidden, such as a customer who asked not to see someone again. One unit of cost is one such task; 0 means no task goes to an excluded employee. |
| `max_tasks_per_employee_cost` | hard | `value` | Tasks an employee holds beyond value. One unit of cost is one task too many; 0 means nobody holds more than value tasks. |
| `preferred_employee_cost` | soft | `preferred` | Tasks done by someone other than an employee listed for them in preferred, such as the technician who knows the site. One unit of cost is one such task; 0 means every listed task goes to a preferred employee. |
| `task_deadline_cost` | soft | `deadlines` | Minutes a task ends after its deadline in deadlines (minutes on the schedule's clock), such as a service-level agreement. One unit of cost is one minute late; 0 means every listed task ends in time. |
| `task_group_split_cost` | soft | `groups` | For every group in groups (tasks sharing a label, such as the jobs of one site visit), the number of employees beyond one who work on it. One unit of cost is one extra employee; 0 means every group is done by one person. |
| `task_precedence_cost` | hard | `pairs` | For every (before, after) pair in pairs, the minutes the `after` task starts before the `before` task has ended, whoever does them: a pick that waits for a replenishment, or an inspection after a repair. A pair with an unassigned task is not counted. One unit of cost is one minute of overlap; 0 means every listed task starts after the task it depends on. |

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). The solution's lists replace all of the problem's; an employee it leaves out starts empty. Only tasks on no list are placed by the start.

```python
again = ta.solve(ta.with_initial_solution(solution, result), time_limit_seconds=2.0)
```

`recommend_placements` and `explain_placements` say what putting a task at each position of each list does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/task_assigning/cpp/ta/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem, its `optimaru::SolutionTraits` (**sequence** shape: a list of tasks per employee) and the score levels |
| `score/constraint/` | one component per constraint; `common.hpp` has the shared bases and the walk along a list they share |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the derived task times, and the score of a finished solution built from nothing |
| `move/custom/` | the place for a move of your own, one per file ([Adding a move](../../adding-a-move.md)). The build registers it and gives it a switch in `custom_moves` |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `engineConfig.construction.difficulty` orders the tasks for the start |

Build and test:

```sh
OPTIMARU_USE_CASES=task_assigning uv sync && uv run pytest -q tests/task_assigning
cmake -B build -DOPTIMARU_USE_CASES=task_assigning && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Benchmark

[`benchmarks/task-assigning`](../../../benchmarks/task-assigning/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 13, CP-SAT on 1, and 6 were ties.
