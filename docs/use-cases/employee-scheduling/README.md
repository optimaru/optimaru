# Employee scheduling

Decide who works which shift, so that skills, days off, rest and working hours are respected and people get the days they like.

Derived from the Timefold Quickstarts `employee-scheduling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import employee_scheduling as es

workers = [es.Employee("Worker 01", {"Skill A"}), es.Employee("Worker 02", {"Skill B"})]
shifts = [
    es.Shift("Shift 1", es.minutes(0, 9), es.minutes(0, 17), required_skill="Skill A"),
    es.Shift("Shift 2", es.minutes(1, 9), es.minutes(1, 12), required_skill="Skill B"),
]
schedule = es.EmployeeSchedule(workers, shifts)
solved = es.solve(schedule, time_limit_seconds=1.0, random_seed=42)   # solves in place and returns the schedule
print(solved.score)                                                   # 0hard/0soft
print([solved.employees[who].name for who in solved.assignment()])    # ['Worker 01', 'Worker 02']
```

`solve` changes the schedule in place and returns it. The keywords of `solve` are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API, with the JSON request.

## Model

The solver decides one thing per shift: its employee, or nobody.

| Field | Meaning |
|---|---|
| shift `id`, `start`, `end` | when the work is, in minutes since day 0, 00:00; `es.minutes(1, 9)` is day 1, 09:00 |
| shift `location` | a label that the location constraints compare: a site, a team or a shift type |
| shift `required_skill` | the skill the employee must have; empty = none |
| shift `pinned` | `True` = the solver never moves it; it needs an employee |
| employee `name` (worker `id` in JSON), `skills` | who can work, and what they can do |
| employee `unavailable_dates` | day numbers they cannot work |
| employee `undesired_dates`, `desired_dates` | day numbers they would rather not, or would like to, work |
| employee `desired_shifts` | `(day, location)` pairs they ask for; needs `desired_shift_cost` picked |

- Day 0 is the first day of the problem, carried-in history included. Times are never negative, and the last day is 36525.
- A shift belongs to the day it starts on. Minutes on a day count up to 23:59.
- Shift ids and employee names must be unique, and shifts may ask for at most 64 different skills. Anything else raises `ValueError`.

## Constraints

These constraints are on by default (`get_constraints()`):

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per employee (0 = no violation) |
|---|---|---|---|---|
| `required_skill_cost` | `RequiredSkillCost` | hard | 1 | shifts given to someone without the needed skill (at most 64 distinct required skills) |
| `employee_unavailability_cost` | `EmployeeUnavailabilityCost` | hard | 1 | minutes worked on an unavailable day |
| `shift_overlap_cost` | `ShiftOverlapCost` | hard | 1 | minutes where two of an employee's shifts overlap |
| `max_one_shift_per_day_cost` | `MaxOneShiftPerDayCost` | hard | 1 | PAIRS of same-day shifts for one person |
| `min_rest_cost` | `MinRestCost` | hard | 1 | missing rest minutes below `min_gap_minutes` (600) between shifts |
| `undesired_day_cost` | `UndesiredDayCost` | soft | 1 | minutes worked on a disliked day (`per_day`: 1 per shift) |
| `desired_day_cost` | `DesiredDayCost` | soft (reward) | 1 | minus the minutes worked on a wished day (`per_day`: −1 per shift); raw ≤ 0 |
| `shift_count_imbalance_cost` | `ShiftCountImbalanceCost` | soft | 1 | sqrt of the squared deviations of the shift counts (global) |

The others are off until you pick them. Their settings are in the last column, with the default in brackets:

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per employee (0 = no violation) |
|---|---|---|---|---|
| `desired_shift_cost` | `DesiredShiftCost` | soft (reward) | 1 | −1 per satisfied (day, location) wish in `Employee.desired_shifts`; raw ≤ 0 |
| `max_consecutive_days_cost` | `MaxConsecutiveDaysCost` | hard | 1 | workdays beyond `value` (6) in a row |
| `min_consecutive_days_cost` | `MinConsecutiveDaysCost` | soft | 1 | how far runs fall below `value` (2) |
| `max_consecutive_days_off_cost` | `MaxConsecutiveDaysOffCost` | soft | 1 | off days beyond `value` (3) in a run bounded by work on both sides |
| `rest_after_consecutive_work_cost` | `RestAfterConsecutiveWorkCost` | hard | 1 | rest-gap shortfall below `rest_days` (3) after a run of `work_days` (6)+ |
| `max_weekly_minutes_cost` | `MaxWeeklyMinutesCost` | hard | 1 | minutes beyond the weekly cap `minutes` (2400); weeks from `week_anchor` |
| `min_weekly_minutes_cost` | `MinWeeklyMinutesCost` | soft | 1 | minutes missing to the weekly guarantee `minutes` (480); an idle week costs the full amount |
| `min_weekly_rest_days_cost` | `MinWeeklyRestDaysCost` | hard | 1 | worked days beyond `7 - value` per week; `value` (1) is the days of rest |
| `assignment_cost` | `AssignmentCost` | soft | 1 | money: the `shift_costs[name][shift id]` entry, else `cost_per_hour`, else `cost_per_shift` |
| `location_run_length_cost` | `LocationRunLengthCost` | soft | 1 | runs of days at `location` outside [`min_run`, `max_run`] |
| `rest_after_location_run_cost` | `RestAfterLocationRunCost` | hard | 1 | worked days in the `rest_days` (1) after a run at `location` |
| `location_run_gap_cost` | `LocationRunGapCost` | soft | 1 | shortfall below `min_gap` days between two runs at `location` |
| `worker_location_count_cost` | `WorkerLocationCountCost` | soft | 1 | per worker holding `worker_skill`, `location` shifts outside [`min_count`, `max_count`] |
| `day_pattern_cost` | `DayPatternCost` | soft | 1 | occurrences of an ordered pattern of days (see below) |
| `target_days_off_cost` | `TargetDaysOffCost` | soft | 1 | shortfall below `min_count` days off among `target_days` (a target day no shift starts on is off for everyone) |
| `worker_day_count_in_range_cost` | `WorkerDayCountInRangeCost` | soft | 1 | distinct worked days from day `lo` (0) to `hi` (-1 = none), at `location` if given, outside [`min_count`, `max_count`] |
| `unassigned_shifts_cost` | `UnassignedShiftsCost` | hard | 1 | shifts nobody works (global) |
| `shift_count_gap_cost` | `ShiftCountGapCost` | soft | 1 | busiest minus least-busy shift count, beyond `tolerance` (0) (global) |
| `weekly_minutes_gap_cost` | `WeeklyMinutesGapCost` | soft | 1 | per week, busiest minus least-busy minutes beyond `tolerance_minutes` (120), in HOURS (global) |
| `shift_coverage_cost` | `ShiftCoverageCost` | soft | 1 | per (day, location), assignees holding `worker_skill` outside [`min_count`, `max_count`] (global) |
| `location_imbalance_cost` | `LocationImbalanceCost` | soft | 1 | how unevenly a count is spread over the workers who hold `worker_skill` (global). The count is the shifts at `location`, or the days off among `off_target_days`. `metric` `"ssd"` (default) is the sqrt of the squared deviations, `"gap"` the highest minus the lowest beyond `tolerance` (0) |
| `worker_pairing_cost` | `WorkerPairingCost` | soft | 1 | (day, location) buckets, from `bucket_days` and `bucket_locations`, where only one of the workers `anchor` and `paired` works; with `penalty`, where both do (global). The two are positions in the worker list |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per worker: shifts the reference plan gave them that now have another worker or none (see [Replanning](../../solving.md#replanning-with-minimal-disruption)) |

A constraint marked "global" has one cost for the whole schedule. A minimum of 0 and a maximum of -1 (`max_count`, `max_run`) mean no limit. An empty `worker_skill` means everyone, and an empty `location` any work.

- **Levels**: hard and soft; there is no medium level. The two rewards stay soft.
- **Units differ** (shifts, minutes, days). Use the weight to bring them together: `UndesiredDayCost(weight=1/60)` counts hours.
- **Hard is a whole number**: each employee's hard cost is rounded per constraint.
- **Weeks** are blocks of 7 days from day 0, or from `week_anchor`. A shift counts in the week it starts in.
- **`day_pattern_cost`** counts each place where its `pattern` fits. The pattern is a list of days separated by commas: a location, `OFF` (no work), `*` (any day), `WORK` (any worked day) or `!x` (a worked day not at location x). `"Location A,OFF,Location B"` is a day at A, a day off, then a day at B.

### Limit a constraint to some people or shifts

Every per-employee constraint takes `worker_indices` and `shift_indices`, positions in the problem's lists. `None` means all.

```python
from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost, get_constraints

picks = [*get_constraints(), MaxConsecutiveDaysCost(value=4, worker_indices=(0, 1))]   # the first two only
es.solve(schedule, time_limit_seconds=1.0, constraints=picks)
```

`shift_coverage_cost` takes them too; there an empty list also means all. The other global constraints refuse them.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md).

## Pinned shifts and history

Pin a shift to keep an assignment that is settled, or to carry in the last days of the previous period, so that rest and runs of days are checked across the border. Number the days so that the history comes first.

| Constraints | What a pinned shift does |
|---|---|
| `required_skill_cost`, `employee_unavailability_cost`, `undesired_day_cost`, `desired_day_cost`, `worker_location_count_cost` | it is not counted |
| `max_consecutive_days_cost`, `min_consecutive_days_cost`, `location_run_length_cost`, `max_weekly_minutes_cost`, `min_weekly_minutes_cost`, `min_weekly_rest_days_cost` | it counts, but a run or a week made only of pinned shifts costs nothing |
| all others | it counts like any other shift |

**The end of the plan**: a run of days that reaches the last day may go on after it. `min_consecutive_days_cost`, `rest_after_consecutive_work_cost` and `location_run_length_cost` (with `waive_min_at_end`, the default) do not charge it for being too short. Too long still costs.

## Enterprise constraints

These 19 constraints belong to the optimaru Enterprise edition. `enterprise_constraints()` in `optimaru.employee_scheduling.constraints` lists them. You can name them, check their parameters and send them to the optimaru API. This engine does not score them: a local solve, `constraint_costs()` or `score()` with one raises `optimaru.EnterpriseOnlyError`. They take the same five knobs as every constraint, and indices are positions in the problem's lists. See [Enterprise constraints](../../constraints.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `backward_rotation_cost` | soft | `worker_indices`, `shift_indices`, `min_minutes` | Pairs of consecutive worked days on which the second day's shift starts more than min_minutes earlier in the day than the first day's (an evening shift followed by a morning one). Rotating forward, morning to evening to night, is easier on sleep. One unit of cost is one such pair; 0 means every rotation goes forward. |
| `identical_weekend_shift_cost` | soft | `worker_indices`, `shift_indices`, `first_weekday` | Weekends an employee works on both days where Saturday's and Sunday's shifts are not the same kind: they differ in location or in start time of day (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one such weekend; 0 means every fully worked weekend keeps one kind of shift. |
| `max_consecutive_nights_cost` | hard | `worker_indices`, `shift_indices`, `value`, `night_start_minute`, `night_end_minute` | Nights beyond value (default 3) in each run of consecutive night shifts. A night shift starts at or after night_start_minute or before night_end_minute (minutes of the day; defaults 21:00 and 05:00). One unit of cost is one night too many; 0 means nobody works more than value nights in a row. |
| `max_consecutive_weekends_cost` | soft | `worker_indices`, `shift_indices`, `value`, `first_weekday` | Weekends beyond value (default 2) in each run of worked weekends that follow one another week after week (a weekend counts when any shift starts on its Saturday or Sunday; first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one weekend too many; 0 means nobody works more than value weekends in a row. |
| `max_distinct_locations_cost` | soft | `worker_indices`, `shift_indices`, `value`, `period` | Per employee and period (a day, a week of seven days from day 0, or the whole schedule), the distinct locations of their shifts beyond value (default 1), for continuity at one site or ward. One unit of cost is one location too many in one period; 0 means nobody works at more than value locations in a period. |
| `max_total_minutes_cost` | hard | `worker_indices`, `shift_indices`, `value` | Minutes an employee works beyond value (default 9600, 160 hours) over the whole schedule, such as a monthly contract limit. One unit of cost is one minute over; 0 means nobody works more than value minutes in the period. |
| `max_working_weekends_cost` | hard | `worker_indices`, `shift_indices`, `value`, `first_weekday` | Weekends an employee works beyond value (default 2) over the whole schedule. A weekend counts when any shift starts on its Saturday or Sunday (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one weekend too many; 0 means nobody works more than value weekends. |
| `min_consecutive_days_off_cost` | soft | `worker_indices`, `shift_indices`, `value` | For each run of days off between two worked days, the days it falls short of value (default 2), so that time off comes in blocks and not as single days. Days off before the first and after the last worked day are not judged. One unit of cost is one missing day; 0 means every break lasts at least value days. |
| `min_senior_per_day_cost` | hard | `worker_indices`, `shift_indices`, `senior_worker_indices`, `min_count` | On every day with at least one assigned shift, how many of the senior_worker_indices employees are missing to reach min_count at work that day. One unit of cost is one missing senior on one day; 0 means every working day has enough experienced staff. |
| `min_total_minutes_cost` | soft | `worker_indices`, `shift_indices`, `value` | Minutes an employee's assigned work falls short of value (default 4800, 80 hours) over the whole schedule, such as contracted hours; an employee without any shift is short by value. One unit of cost is one missing minute; 0 means everyone reaches value minutes. |
| `night_share_imbalance_cost` | soft | `worker_indices`, `shift_indices`, `night_start_minute`, `night_end_minute` | The gap between the employee with the most night shifts and the one with the fewest. A night shift starts at or after night_start_minute or before night_end_minute. One unit of cost is one night shift; 0 means everyone works as many nights. |
| `rolling_window_cost` | hard | `worker_indices`, `shift_indices`, `measure`, `window_days`, `max_amount` | For every run of window_days consecutive days of the schedule (not only calendar weeks), the amount an employee works beyond max_amount in the chosen measure: minutes worked, days worked or shifts (a shift counts on the day it starts). The windows slide one day at a time from day 0 to the last day a shift starts on; a schedule shorter than window_days is one window. One unit of cost is one unit of the measure over, in one window; 0 means no window is over the limit. |
| `shift_near_day_off_cost` | soft | `worker_indices`, `shift_indices`, `late_start_minute`, `early_start_minute`, `days` | Shifts that eat into a day off the employee asked for: a shift on the day before that starts at or after late_start_minute, or one on the day after that starts before early_start_minute (minutes of the day; defaults 18:00 and 08:00). The days off are the employee's unavailable days, undesired days or both (days). One unit of cost is one such shift, counted once; 0 means no requested day off has a late shift before it or an early one after it. |
| `shift_start_variation_cost` | soft | `worker_indices`, `shift_indices` | Per employee and week (seven days from day 0), the minutes between the earliest and the latest start time of day of their shifts, so that a week keeps a regular rhythm. One unit of cost is one minute; 0 means everyone starts at the same time all week. |
| `site_change_rest_cost` | hard | `worker_indices`, `shift_indices`, `min_minutes` | For each pair of an employee's consecutive shifts (by start time) at different locations, the minutes the gap between the end of the first and the start of the second falls short of min_minutes (default 60), the time to travel between sites; overlapping shifts are short by all of min_minutes. One unit of cost is one missing minute; 0 means every change of site leaves at least min_minutes. |
| `split_weekend_cost` | soft | `worker_indices`, `shift_indices`, `first_weekday` | Weekends an employee works on exactly one of Saturday and Sunday, so that a weekend is either worked or free as a whole (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one split weekend; 0 means nobody has a weekend cut in half. |
| `undesired_shift_cost` | soft | `worker_indices`, `shift_indices`, `pairs` | Assignments listed in pairs: each [employee index, shift index] names a shift that employee asked not to work (a single shift, finer than an undesired day). One unit of cost is one such assignment; 0 means every shift-off request is granted. |
| `weekend_share_imbalance_cost` | soft | `worker_indices`, `shift_indices`, `first_weekday` | The gap between the employee who works the most weekends and the one who works the fewest (a weekend counts when any shift falls on its Saturday or Sunday; first_weekday says which weekday day 0 is, 0 = Monday). One unit of cost is one weekend; 0 means everyone works as many weekends. |
| `weekly_continuous_rest_cost` | hard | `worker_indices`, `shift_indices`, `min_minutes` | Per employee and whole week (seven days from day 0, up to the last day a shift starts on; a shorter last week is left out), the minutes by which the longest stretch without work inside the week falls short of min_minutes (default 2100: 24 hours plus 11 hours of daily rest). One unit of cost is one missing minute; 0 means every week holds one rest of at least min_minutes. |

## How it searches

- **Start**: day by day, the shifts with the fewest suitable employees first. A shift goes to someone who is free that day, has the skill and is not on leave. What is left over is placed by the engine's construction.
- **Moves**: give a shift to another employee, swap two shifts, a short descent over two nearby shifts, and ruin and recreate.
- **Moves of its own** (`custom_moves`): swap a window of days between two employees, and a ruin around employees with broken hard rules.
- **Guided** (`custom_moves.guided`): a move prefers shifts of employees with a broken hard rule, and employees who have the skill and are not on leave.
- **Repair**: if hard rules are still broken after the last step, a repair pass uses the time that is left.

| Setting | Default | What it does |
|---|---|---|
| `custom_moves.employee_unassign` | `False` | lets the search leave a shift open. Use it with `unassigned_shifts_cost` at the soft level, for optional coverage or too few people |
| `custom_moves.employee_window` | `True` | two employees swap all their shifts of a few days; only with `custom_moves.guided` |
| `custom_moves.employee_window_max_days` | 3 | the longest window a swap takes |
| `custom_moves.employee_window_partners` | 1 | how many partners a window swap tries; above 1 it takes the best |
| `custom_moves.employee_window_eligible_partners` | `False` | draws partners who may work the first shift drawn; the other shifts of the window are not checked |
| `custom_moves.smart_change` | `False` | tries several employees for one shift (`smart_change_candidate_count`, 6) |
| `custom_moves.share` | 0.30 | the share of steps for the moves of its own |
| `custom_moves.guided` | `True` | `False` also turns off the start above, the window swap, the smart change, the ruin and the repair |
| `selection.nearby_shifts_probability` | 0.65 | how often a swap partner is a shift close in time; 0.8 is better on plans of 1,000 shifts and more |
| `construction.greedy_repair_budget_fraction` | 0 | the part of the time limit kept for the repair; at 0 it runs only when the search stops before the time limit |
| `strategies.descent_weight` | 0.02 | how often a step is a descent |
| `acceptance.late_acceptance_size` | 400 | 0 is refused; there is no automatic size here |

## Starting from an existing solution

`with_initial_solution(request, solution)` returns a new request that starts from a solved one or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). Only shifts the solution leaves out, or lists as `unassigned`, are constructed.

```python
from optimaru.employee_scheduling import with_initial_solution
from optimaru.employee_scheduling.demo import generate_demo_data
from optimaru.employee_scheduling.models import solve_request

request = generate_demo_data()
request.time_limit_seconds = 1.0
solution = solve_request(request)
print(solve_request(with_initial_solution(request, solution)).score_soft)
```

- Workers and shifts are matched by id. An unknown id, a shift given twice, or a solution that moves or unassigns a pinned shift raises `ValueError`.
- `ShiftModel.worker` is the same for one shift: a start, not a pin. The search may still move the shift.
- To stay close to an earlier plan, pick `DisruptionCost(reference=solution)`: [Replanning](../../solving.md#replanning-with-minimal-disruption). Workers and shifts that the new request no longer has are left out of the reference, and so is a shift it pins to someone else.

`recommend_placements` ranks the employees for one shift, and `explain_placements` says what each assignment costs and what keeps a shift open: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/employee_scheduling/cpp/es/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is the employee, -1 = nobody) |
| `score/constraint/` | one component per constraint; a new file is a new constraint |
| `score/calculation/score_calculator.cpp` | the full recompute: the default components, built from nothing |
| `move/custom/` | the moves of its own, one header each. `eligible_employees.hpp` says who may work a shift; `employee_window_swap_move.hpp` can be registered again with other settings. A new `*_move.hpp` is a new move with its own switch in `custom_moves` |
| `move/strategies/ruin_recreate/ruin/` | the ruin around employees with broken hard rules |
| `construct/construction.cpp` | the start, `seedDayAwareInitialRoster()` |
| `solver.cpp` | the repair and the engine setup; `registerMoves` also registers the ruin, and is the place for one of your own |

Build and test:

```sh
OPTIMARU_USE_CASES=employee_scheduling uv sync && uv run pytest -q tests/employee_scheduling
cmake -B build -DOPTIMARU_USE_CASES=employee_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/employee_scheduling/es_demo 14 5 10     # 14 days, 5 shifts a day, 10 seconds
```

## Benchmark

[`benchmarks/employee-scheduling`](../../../benchmarks/employee-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same calculator. In the latest run (2026-12-27, 30 s per solver, 20 instances) the engine was better on the 7 instances with 48 or 80 workers, CP-SAT on one small one, and 12 were ties.
