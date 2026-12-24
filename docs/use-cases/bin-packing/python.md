# optimaru.bin_packing (Python)

The pybind11 package of the bin-packing C++ use case (`optimaru/bin_packing/cpp`). Puts every item in
one of n identical bins — `Item.bin` is the only decision variable (bin index, -1 =
unassigned).

Score, at the default weights (1 each):

- hard = -(load above capacity, per bin — `bin_capacity_cost`
  + items beyond the first of their colour, per bin — `color_conflict_cost`
  + listed conflict pairs sharing a bin — `item_conflict_cost`)
- soft = -(bins in use) — `used_bins_cost`

The problem carries no weights. Pick, re-weight or flip constraints with `optimaru.bin_packing.constraints`, and read the
defaults with `bp.constraint_info()`:

```python
from optimaru import bin_packing as bp
from optimaru.bin_packing.constraints import UsedBinsCost, get_constraints, score

bp.constraint_info()
# [ConstraintInfo(name='bin_capacity_cost', default_level='hard', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True), ...]
picks = [UsedBinsCost(weight=2) if spec.name == "used_bins_cost" else spec for spec in get_constraints()]
bp.solve(problem, time_limit_seconds=1.0, constraints=picks)
raw = bp.constraint_costs(problem)   # raw per-bin costs (used_bins_cost: [count])
score(raw), score(raw, [UsedBinsCost(exponent=2.0)])
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping (clip=True: only the bins beyond the tenth count).
score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])
```

`weight` (None = the default, 1), `level` (None = the default level, otherwise "hard" or
"soft", or `Level.HARD` / `Level.SOFT`; the domain has no medium level, so "medium" raises
`ValueError`), `exponent` (1.0) and the keyword-only `offset` (0.0) / `clip` (True) are the
knobs. The exponent shapes each bin's cost for the three per-bin constraints and the bin
count for `used_bins_cost`. `offset` / `clip` shift that shaping at the same granularity: `clip=True` counts
only what lies beyond the offset, `clip=False` shapes `cost - offset` as it is, on every
bin, an empty one included (per bin, not over the sum). That is refused on hard, where
hard 0 must mean no violation: `ValueError: constraint 'bin_capacity_cost': clip=False with
a non-zero offset cannot be hard, because hard 0 must mean no violation; use clip=True (a
threshold) or another level`. On soft it is allowed.

## Install and test

```bash
OPTIMARU_USE_CASES=bin_packing uv sync   # builds only this use case's C++ extension
uv run pytest -q tests/bin_packing
```

`tests/bin_packing/reference_bin_packing.py` is an independent pure-Python scorer and
construction; `tests/bin_packing/test_reference_parity.py` checks the C++ domain against it.

## Usage

```python
from optimaru import bin_packing as bp

problem = bp.BinPackingProblem(
    10,
    [bp.Item("A", 8, color="red"), bp.Item("B", 7), bp.Item("C", 3, color="red"), bp.Item("D", 2)],
    conflicts=[("A", "D")],
)
bp.solve(problem, time_limit_seconds=1.0, random_seed=42)   # in-place solve
print(problem.score)                                        # 0hard/-3soft: A shares with nobody
print(problem.assignment(), problem.bins_used(), problem.bin_loads())
```

For finer control build `bp.SolverConfig()` and set attributes (time budget
`stop.time_limit_seconds`, `stop.step_limit`, `run.parallel_solver_count`, the ALNS knobs, the
move mix, the bin-emptying macro moves `custom_moves.empty_bin` / `custom_moves.empty_bin_candidates` and
`custom_moves.repack` / `custom_moves.repack_partner_bins`, `custom_moves.trade` and `acceptance.fill_tie_break` (see the use
case README's [Search](README.md#search)), `stop.target_score`, the
`run.on_new_best(step, score)` callback, `run.full_assert`, ...), then call
`bp.Solver(cfg).solve(problem)` or `bp.solve(problem, config=cfg)`. Zero budget is
`stop.time_limit_seconds = 0`, a fixed number of steps is `stop.step_limit`.

The JSON contract is `optimaru.bin_packing.models`:

```python
from optimaru.bin_packing.models import BinPackingProblemModel

model = BinPackingProblemModel.from_core(problem)            # + score_hard, score_soft, bins_used, bin_loads
problem2 = BinPackingProblemModel.model_validate_json(model.model_dump_json()).to_core()
```

Note: `problem.items[i]` returns a copy — write bins in bulk with
`problem.set_assignment([...])`.

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.BinPackingRequest`: the problem model as
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, and `solver_parameters` for further `SolverConfig` settings by group, such as
`{"perturbation": {"min_ruin_fraction": 0.05}}`). It
returns the solved `BinPackingProblemModel`, as `solve(model, ...)` does, and leaves the request
unchanged. `constraints=` is the selection `solve` takes.

```python
from optimaru.bin_packing import solve_request
from optimaru.bin_packing.models import BinPackingRequest

request = BinPackingRequest.model_validate_json(text)  # or BinPackingRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

## Replanning

To solve a changed problem again without moving more than needed, pick `DisruptionCost` with
the earlier plan as its reference (in no default set; see the constraint table and
[Replanning with minimal disruption](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.bin_packing import disruption, solve
from optimaru.bin_packing.constraints import DisruptionCost, get_constraints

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
