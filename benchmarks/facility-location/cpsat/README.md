# Facility location CP-SAT

OR-Tools CP-SAT alternative for the canonical `optimaru.facility_location.models`
contract, `external_solver.facility_location` from
[external-solver](https://github.com/optimaru/external-solver); this project runs it
against the engine in this checkout.  It assigns every consumer, minimizes capacity overflow first, then
minimizes the engine's weighted setup and distance cost.  The final assignment
is re-scored by the shared C++ evaluator before it is returned.

```python
import facility_location_cpsat  # noqa: F401 - points external_solver at the checkout engine
from external_solver.facility_location import solve

solution = solve(problem, time_limit_seconds=10, random_seed=0)
```

## Engine comparison

The runner generates reproducible instances and gives both solvers the same time
limit. The engine then evaluates both solutions using the same scoring function.

```sh
uv run facility-location-compare --seconds 10
uv run facility-location-compare --instance demo --seconds 2 --json
```
