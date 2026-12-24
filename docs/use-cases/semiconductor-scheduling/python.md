# optimaru.semiconductor_scheduling (Python)

The pybind11 package of the semiconductor fab use case (`optimaru/semiconductor_scheduling/cpp`, namespace `fab`). The
Pydantic models (`optimaru.semiconductor_scheduling.models`) are the primary API: the web demo and
the server speak them, and `solve` returns its result as a new model (the model it is given is not changed).

Score, at the default weights:

- hard = -(the raw costs of the 14 hard constraints, weight 1 each)
- soft = -(machine_preference_cost + min_batch_size_cost + machine_load_imbalance_cost
  + 10 x weighted_tardiness_cost + cycle_time_cost + makespan_cost)

The problem carries no weights. Pick, re-weight or flip constraints with
`optimaru.semiconductor_scheduling.constraints`, and read the defaults with `fab.constraint_info()`:

```python
from optimaru import semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.constraints import (
    MakespanCost, MaxQueueTimeCost, WeightedTardinessCost, get_constraints, score,
)

fab.constraint_info()
# [ConstraintInfo(name='machine_eligibility_cost', default_level='hard', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True), ...]
changed = {
    "max_queue_time_cost": MaxQueueTimeCost(level="soft"),
    "weighted_tardiness_cost": WeightedTardinessCost(weight=50),
}
picks = [changed.get(spec.name, spec) for spec in get_constraints()]   # catalog order, two replaced
problem = fab.solve(problem, time_limit_seconds=5, constraints=picks)
raw = fab.constraint_costs(problem)        # raw totals, re-priced in pure Python:
score(raw), score(raw, picks), score(raw, [WeightedTardinessCost(exponent=2.0)])
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping of the total (clip=True: only the minutes beyond 480 count).
score(raw, [MakespanCost(), MakespanCost(weight=100, offset=480)])
fab.constraint_items(problem)              # the per-item lists behind each total
```

Every constraint is global: `exponent`, `offset` and `clip` shape its total, a raw
0 included. `clip=False` with an offset is refused on hard, where hard 0 must mean no
violation: `ValueError: constraint 'machine_capacity_cost': clip=False with a non-zero offset
cannot be hard, because hard 0 must mean no violation; use clip=True (a threshold) or another
level`. On soft it is allowed. `constraint_costs(problem, picks)` scores a pick list, the
second pick of a name keyed
`<name>#2`. `level` is None (the default level), "hard" or "soft" (or `Level.HARD` /
`Level.SOFT`); the domain has no medium level, so "medium" raises `ValueError`, and a
repeat carries its own level.

## Install and test

```bash
OPTIMARU_USE_CASES=semiconductor_scheduling uv sync --python 3.14   # builds only this use case's C++ extension
uv run --python 3.14 --with pytest python -m pytest -q tests/semiconductor_scheduling
```

`tests/semiconductor_scheduling/reference_semiconductor_scheduling.py` is a pure-Python reference scorer and
decoder: `tests/semiconductor_scheduling/test_reference_parity.py` checks the C++ raw costs, per-item lists, default
score, decoded schedules and seed states against it on every sample and on 200 seeded
random instances.

## Usage

```python
from optimaru import semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleModel

problem = SemiconductorScheduleModel.model_validate_json(open("fab.json").read())
problem = fab.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
hard, soft = problem.score_hard, problem.score_soft
print(problem.makespan, problem.total_weighted_tardiness, problem.assignments[0])

core = problem.to_core()                     # the engine object (what the server solves)
fab.solve(core, time_limit_seconds=5.0)      # in place
hard, soft = core.score                      # a Score is also a (hard, soft) pair
solved = SemiconductorScheduleModel.from_core(core)
```

For finer control build `fab.SolverConfig()` and pass `config=`:

| knob | default | meaning |
|---|---|---|
| `stop.time_limit_seconds` | 30 | wall clock; 0 returns the start as is |
| `stop.step_limit`, `stop.unimproved_step_limit`, `stop.unimproved_time_limit_seconds` | 0 (off) | early exits |
| `run.random_seed`, `run.parallel_solver_count` | 0, 1 | independent threads with seed + i; the strictly best wins |
| `acceptance.rule` | `SIMULATED_ANNEALING` | the engine's acceptor (`LATE_ACCEPTANCE`, `HILL_CLIMBING`, ...) |
| `acceptance.simulated_annealing_starting_temperature`, `acceptance.simulated_annealing_temperature_fraction` | (0, 0) = auto, 0.01 | auto: hard 0, soft = 1% of the start's \|soft\|, cooling over the time limit (or over `stop.step_limit` when that is further along). A seeded `stop.step_limit` run repeats only while its step fraction leads the time fraction: give it a time limit generous enough for the step budget |
| `acceptance.late_acceptance_size` | 0 (= clamp(16 x rows, 400, 3200)) | for `LATE_ACCEPTANCE` |
| `acceptance.entity_tabu_size`, `acceptance.great_deluge_water_level_step`, `acceptance.step_counting_hill_climbing_size`, `acceptance.record_to_record_start_gap`, `acceptance.record_to_record_end_gap` | 7, (0, 0), 400, 0.02, 0.0 | the parameters of the other rules: see [Choosing the acceptance rule](../README.md#choosing-the-acceptance-rule) |
| `selection.machine_move_probability` | 0.55 | share of change moves that switch a machine (else a priority shift of 1..8) |
| `custom_moves.priority_swap`, `custom_moves.share` | True, 0.45 | the priority swap of two operations, and its share of steps |
| `moves.change_weight`, `moves.swap_weight` | 1, 0 | the engine's assignment-shape move mix |
| `perturbation.*`, `ruin_recreate.*` | off | the engine's ALNS (a recreate decodes once per candidate value) |
| `stop.target_score`, `run.full_assert`, `run.on_new_best` | | stop early, verify every move, `on_new_best(step, score)` |

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.SemiconductorScheduleRequest`: the problem model as
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, and `solver_parameters` for further `SolverConfig` settings by group, such as
`{"perturbation": {"min_ruin_fraction": 0.05}}`). It
returns the solved `SemiconductorScheduleModel`, as `solve(model, ...)` does, and leaves the request
unchanged. `constraints=` is the selection `solve` takes.

```python
from optimaru.semiconductor_scheduling import solve_request
from optimaru.semiconductor_scheduling.models import SemiconductorScheduleRequest

request = SemiconductorScheduleRequest.model_validate_json(text)  # or SemiconductorScheduleRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

## Starting from an existing solution

`fab.with_initial_solution(problem, solution)` returns a copy whose search starts from
`solution` (a solved model or its JSON dict). A complete seed is scored as supplied and
returned unchanged unless the search finds a strictly better schedule; a partial seed
keeps its machines and relative order and is decoded.

## Replanning

To solve a changed problem again without moving more than needed, pick `DisruptionCost` with
the earlier plan as its reference (in no default set; see the constraint table and
[Replanning with minimal disruption](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.semiconductor_scheduling import disruption, solve
from optimaru.semiconductor_scheduling.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

With a compiled problem, give the reference as `models.disruption_reference(problem, first)`.

## Parameters and their costs

Some fields affect the score only through specific constraints. If you set one of these
fields and omit all corresponding constraints, `solve_request` and `solve(model)` raise
`ValueError`. The message names the field and lists the constraints you can add. A
constraint with weight 0 still counts as present. Compiled problems skip this check.

Use `models.parameter_uses(model)` to list the fields set in a request. See
[Parameters and their costs](../README.md#parameters-and-their-costs) for the mapping.
