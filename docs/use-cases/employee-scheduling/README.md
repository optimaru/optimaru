# Employee scheduling

Derived from the Timefold Quickstarts `employee-scheduling` example (Apache-2.0), translated
and modified; see the repository [NOTICE](../../../NOTICE).

Domain model, constraints and API details: [`python.md`](python.md).

<!-- usage-and-extending -->

## Usage

```sh
OPTIMARU_USE_CASES=employee_scheduling uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/employee_scheduling
```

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

`solve` takes `time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`, `full_assert`, `on_new_best`, a full `config`
(`es.SolverConfig`, whose fields include `stop.time_limit_seconds`, `run.random_seed`,
`run.parallel_solver_count` and `run.full_assert`; the keywords override a copy of it) and
`constraints`: a list of constraint specs or a `DecomposedCalculator` (see
[Constraints](#constraints)). With `constraints` the solve is a single search and
`parallel_solver_count` is ignored.

The JSON layer solves a request model:

```python
from optimaru.employee_scheduling.demo import generate_demo_data
from optimaru.employee_scheduling.models import solve_request

request = generate_demo_data()                    # models.ScheduleRequest
request.time_limit_seconds = 2.0
solution = solve_request(request)
print(solution.score_hard, solution.score_soft)
```

`solve_request` reads `time_limit_seconds`, the seed and search options in `settings`
(`models.SolverSettings`), and the constraint list in `model_input.constraints`. The
lower-level path takes a `optimaru.employee_scheduling.Solver`, a `SolverConfig` and a
`DecomposedCalculator` built from `optimaru.employee_scheduling.constraints`. The C++ side
builds and tests with:

```sh
cmake -B build -DOPTIMARU_USE_CASES=employee_scheduling && cmake --build build -j
ctest --test-dir build
```

## Constraints

The constraints (the eight defaults and the opt-in ones, with their default levels and
weights) and the knob table are in [`python.md`](python.md#the-constraints); the table
is not repeated here.

A constraint may be picked several times, with other options or knobs or with the
same ones (every pick is its own instance, and the instances add up), and every constraint
takes the keyword knobs `offset` and `clip`, which shift the per-employee shaping
(`UndesiredDayCost(offset=120)` counts only the minutes beyond two hours;
`clip=False` shapes `cost - offset` as it is, and is refused with an offset on hard,
because hard 0 must mean no violation). `offset=0` is the plain power shaping; see
[`python.md`](python.md) for the knob table.


## Enterprise constraints

These 8 constraints belong to the optimaru Enterprise edition. They are declared in `optimaru.employee_scheduling.constraints` (`enterprise_constraints()` lists them), so code can name them, check their parameters and send them to the optimaru API like any other pick, but this engine does not score them: a local solve, `constraint_costs()` or `score()` with one of them raises `optimaru.EnterpriseOnlyError`. Solved on the API by an account with the Enterprise edition, they take the same five knobs as every constraint; the level below is the one they get with `level=None`. Indices in their parameters are positions in the problem's lists. See [Enterprise constraints](../README.md#enterprise-constraints).

| Constraint | Default level | Parameters | What one unit of cost is |
| --- | --- | --- | --- |
| `weekend_share_imbalance_cost` | soft | `worker_indices`, `shift_indices`, `first_weekday` | The gap between the employee who works the most weekends and the one who works the fewest (a weekend counts when any shift falls on its Saturday or Sunday; first_weekday says which weekday day 0 is, 0 = Monday). One unit of cost is one weekend; 0 means everyone works as many weekends. |
| `split_weekend_cost` | soft | `worker_indices`, `shift_indices`, `first_weekday` | Weekends an employee works on exactly one of Saturday and Sunday, so that a weekend is either worked or free as a whole (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one split weekend; 0 means nobody has a weekend cut in half. |
| `backward_rotation_cost` | soft | `worker_indices`, `shift_indices`, `min_minutes` | Pairs of consecutive worked days on which the second day's shift starts more than min_minutes earlier in the day than the first day's (an evening shift followed by a morning one). Rotating forward, morning to evening to night, is easier on sleep. One unit of cost is one such pair; 0 means every rotation goes forward. |
| `max_consecutive_nights_cost` | hard | `worker_indices`, `shift_indices`, `value`, `night_start_minute`, `night_end_minute` | Nights beyond value (default 3) in each run of consecutive night shifts. A night shift starts at or after night_start_minute or before night_end_minute (minutes of the day; defaults 21:00 and 05:00). One unit of cost is one night too many; 0 means nobody works more than value nights in a row. |
| `night_share_imbalance_cost` | soft | `worker_indices`, `shift_indices`, `night_start_minute`, `night_end_minute` | The gap between the employee with the most night shifts and the one with the fewest. A night shift starts at or after night_start_minute or before night_end_minute. One unit of cost is one night shift; 0 means everyone works as many nights. |
| `min_senior_per_day_cost` | hard | `worker_indices`, `shift_indices`, `senior_worker_indices`, `min_count` | On every day with at least one assigned shift, how many of the senior_worker_indices employees are missing to reach min_count at work that day. One unit of cost is one missing senior on one day; 0 means every working day has enough experienced staff. |
| `shift_start_variation_cost` | soft | `worker_indices`, `shift_indices` | Per employee and week (seven days from day 0), the minutes between the earliest and the latest start time of day of their shifts, so that a week keeps a regular rhythm. One unit of cost is one minute; 0 means everyone starts at the same time all week. |
| `max_total_minutes_cost` | hard | `worker_indices`, `shift_indices`, `value` | Minutes an employee works beyond value (default 9600, 160 hours) over the whole schedule, such as a monthly contract limit. One unit of cost is one minute over; 0 means nobody works more than value minutes in the period. |

## Starting from an existing solution

```python
from optimaru.employee_scheduling import with_initial_solution

# Start again from that result: construction only fills what it leaves out.
request = with_initial_solution(request, solution)   # `request`, `solution` from Usage
print(solve_request(request).score_soft)
```

`with_initial_solution` returns a new request and leaves its input untouched.
Workers and shifts are matched by id, a partial solution is fine, and a pinned
shift the solution moves or unassigns raises `ValueError`. Details:
[`python.md`](python.md#starting-from-an-earlier-solution).

`recommend_placements` scores a shift (by id) with each employee and ranks the best; `explain_placements` breaks the solution's score down by placement and by constraint. Both are local and read-only: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

Engine contracts and code skeletons: [docs/extending.md](../../extending.md).
The solution has the **assignment** shape; the domain solver that configures the
engine is `optimaru/employee_scheduling/cpp/es/solver.hpp` + `optimaru/employee_scheduling/cpp/es/solver.cpp`.

**Adding a move.** The engine already mixes change / swap moves
(weights in `Solver::Config`), and this use case registers its own on top:
a smart change move, a window swap between two employees, a hot-employee ruin
and an optional unassign move, all next to the engine construction in
`optimaru/employee_scheduling/cpp/es/solver.cpp`. A new move is a `optimaru::MoveOperator<…>` registered
with `engine.add_move_operator(...)` there; a ruin for LNS is a `RuinOperator`
registered with `engine.add_ruin_operator(...)`.

**Changing the construction heuristic.** `seedDayAwareInitialRoster` in
`optimaru/employee_scheduling/cpp/es/solver.cpp` places shifts day by day, scarce skills first; the engine's
First Fit then fills whatever is left. Both only touch shifts that are still
unassigned, so pre-assigning part of the solution (`ShiftModel.worker`, or
`with_initial_solution`) keeps that part as the starting point.

**Adding a hard or soft cost.** [Adding a constraint, step by step](extending.md) takes one new
constraint through this use case's files in six steps: changed from Python, written as a
component, tested, made cheaper per move, moved to the default fast path and measured.

## Benchmark

[`benchmarks/employee-scheduling`](../../../benchmarks/employee-scheduling) compares this use case with OR-Tools CP-SAT on the same instances.
