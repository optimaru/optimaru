# optimaru.facility_location (Python)

The pybind11 package of the facility-location use case (C++ in `optimaru/facility_location/cpp`).
Picks one facility per consumer — `Consumer.facility` is the only
decision variable (facility index, -1 = unassigned).

Score, at the default weights:

- hard = -(sum over used facilities of `max(0, assigned demand - capacity)`) — `facility_capacity_cost`, hard x1
- soft = -(2 x setup cost of used facilities + 6 x consumer-facility distance (m) x the
  consumer's `distance_weight`) — `facility_setup_cost` soft x2, `distance_from_facility_cost` soft x6

`Consumer(id, location, demand, distance_weight=1.0)`: a volume or trips per period as the
weight make the distance cost volume x distance. `FacilityLocationProblem(..., distances=[...])`
takes consumer-to-facility meters (consumer-major, such as road distances) in place of the
Euclidean distance; a matrix of the wrong shape or with a value outside 0..2^53 raises
`ValueError`, as do weighted distances that can sum above 2^53.
Every facility and every consumer has an id of its own: `recommend_placements` and
`disruption` report by id, so a problem with two facilities or two consumers of one id is
refused with `ValueError` by every solve and score, of a model too.

The problem carries no weights. Pick, re-weight or flip constraints with
`optimaru.facility_location.constraints`, and read the defaults with `fl.constraint_info()`:

```python
from optimaru.facility_location.constraints import (
    DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost, score,
)

fl.constraint_info()
# [ConstraintInfo(name='facility_capacity_cost', default_level='hard', default_weight=1.0,
#                 level_flippable=True, reward=False, default_enabled=True), ...]
fl.solve(problem, time_limit_seconds=1.0, constraints=[
    FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=5),
])                                        # distance weighted 5 instead of 6
raw = fl.constraint_costs(problem)        # raw per-facility costs, re-priced in pure Python:
score(raw), score(raw, [DistanceFromFacilityCost(exponent=2.0)])
# A constraint may be picked several times, each pick with its own knobs; offset / clip
# shift the shaping per facility (clip=True: only the distance beyond 500 m counts).
score(raw, [DistanceFromFacilityCost(), DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500)])
```

## Install and test

```bash
OPTIMARU_USE_CASES=facility_location uv sync      # builds only this use case's C++ extension
uv run pytest -q tests/facility_location
```

## Usage

```python
from optimaru import facility_location as fl

facilities = [fl.Facility("F1", fl.Location(51.5, -0.1), 50_000, 150), ...]
consumers = [fl.Consumer("C1", fl.Location(51.52, -0.12), 15), ...]
problem = fl.FacilityLocationProblem(facilities, consumers)

fl.solve(problem, time_limit_seconds=5.0, random_seed=42)  # in-place solve
print(problem.score)  # 0hard/-...soft
print(problem.assignment())  # facility index per consumer
print(problem.total_cost(), problem.total_distance_meters())
```

For finer control build `fl.SolverConfig()` (time budget, multistart, ALNS knobs,
the macro moves `custom_moves.close_facility`, `custom_moves.swap_facility` and (off by default)
`custom_moves.open_facility` with their share of steps
`custom_moves.share`, the `run.on_new_best` callback, `stop.target_score` early stop, ...;
see the guide's [Search](README.md#search)) and call
`fl.Solver(cfg).solve(problem)` or `fl.solve(problem, config=cfg)`.

The pydantic v2 mirror (JSON serialization) is `optimaru.facility_location.models`:

```python
from optimaru.facility_location.models import FacilityLocationProblemModel

model = FacilityLocationProblemModel.from_core(problem)
problem2 = FacilityLocationProblemModel.model_validate_json(model.model_dump_json()).to_core()
```

Note: `problem.consumers[i]` returns a copy — write assignments in bulk with
`problem.set_assignment([...])`.

## JSON in, JSON out

`solve_request` takes a pydantic request, `models.FacilityLocationRequest`: the problem model as
`model_input`, with the settings of the solve under the names of `solve`'s keywords
(`time_limit_seconds`, `random_seed`, `parallel_solver_count`, `stop_at_first_feasible`,
`full_assert`, and `solver_parameters` for further `SolverConfig` settings by group, such as
`{"perturbation": {"min_ruin_fraction": 0.05}}`). It
returns the solved `FacilityLocationProblemModel`, as `solve(model, ...)` does, and leaves the request
unchanged. `constraints=` is the selection `solve` takes.

```python
from optimaru.facility_location import solve_request
from optimaru.facility_location.models import FacilityLocationRequest

request = FacilityLocationRequest.model_validate_json(text)  # or FacilityLocationRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

## Replanning

To solve a changed problem again without moving more than needed, pick `DisruptionCost` with
the earlier plan as its reference (in no default set; see the constraint table and
[Replanning with minimal disruption](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.facility_location import disruption, solve
from optimaru.facility_location.constraints import DisruptionCost, get_constraints

first = solve(problem)  # a model
picks = [*get_constraints(), DisruptionCost(reference=first, weight=100)]
again = solve(changed_problem, constraints=picks)
disruption(again, first)  # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

With a compiled problem, give the reference as `models.disruption_reference(problem, first)`.

## Parameters and their costs

A request is refused when it sets a field that acts only through a cost while its
constraints leave that cost out ([Parameters and their costs](../README.md#parameters-and-their-costs)).
The one such field here is a consumer's `distance_weight`: a value other than 1 needs
`distance_from_facility_cost` in the selection. `distances` is not checked, since
`total_distance_meters()` reports from it whatever the constraints.
