# Quadratic assignment

Place `n` facilities on `n` locations, one each, so that the flow between facilities times the distance between their locations is as small as possible. Direct placement costs, pinned and forbidden placements, and demands against capacities are optional.

## Usage

```python
from optimaru import quadratic_assignment as qap
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

problem = QuadraticAssignmentProblemModel(
    facilities=["F1", "F2"], locations=["L1", "L2"],
    flows=[[0, 3], [2, 0]], distances=[[0, 4], [5, 0]],
)
solved = qap.solve(problem, time_limit_seconds=1.0, random_seed=42)
print(solved.score_hard, solved.score_soft)      # 0 -22.0
print(solved.assignment, solved.total_cost)      # {'L1': 'F1', 'L2': 'F2'} 22
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../README.md#one-way-to-solve). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per facility: its location. Every location ends up with exactly one facility.

| Field | Meaning |
|---|---|
| `facilities`, `locations` | their ids, unique, the same number of each |
| `flows` | facility x facility matrix of whole numbers |
| `distances` | location x location matrix of whole numbers |
| `assignment_costs` (None) | facility x location matrix: what placing a facility there costs |
| `fixed_assignments` ({}) | `{location: facility}` that must hold |
| `forbidden_assignments` ([]) | `{"facility", "location"}` pairs that must not be used; a repeated pair counts once |
| `facility_demands` ({}) | demand per facility, >= 0; not listed = 0 |
| `location_capacities` ({}) | capacity per location, >= 0; not listed = no limit |
| `assignment` | the solution, `{location: facility}` |

The matrices may hold negative numbers. Values too large to score in 64-bit integers are refused.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `pinned_assignments_cost` | `PinnedAssignmentsCost` | hard | 1 | per location: 1 when it is fixed to a facility that is not standing there (an empty location included), else 0 |
| `forbidden_assignments_cost` | `ForbiddenAssignmentsCost` | hard | 1 | per location: its facilities that a forbidden row forbids there |
| `location_capacity_cost` | `LocationCapacityCost` | hard | 1 | per location: `max(0, demand of its facility - capacity)` for a location with a capacity, else 0 |
| `assignment_cost` | `AssignmentCost` | soft | 1 | one total: `sum assignment_costs[f][location of f]` (0 without a matrix) |
| `flow_distance_cost` | `FlowDistanceCost` | soft | 1 | one total: `sum over facilities a, b of flows[a][b] * distances[loc a][loc b]` (the diagonal `a == b` included) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per location: 1 when the facility the reference plan put there now stands elsewhere ([Replanning](../README.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard or soft (`level=`). There is no medium level: `level="medium"` raises `ValueError`. None is a reward.

Weights, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../README.md#constraints-names-and-knobs). Here:

- The knobs shape each location's cost for the three side constraints, and the one total for the two objectives.
- Hard contributions are rounded per location: two broken pins at weight 0.5 cost 2.
- `clip=False` with an offset charges only the locations a constraint evaluates: the fixed ones, the ones in a forbidden row, the ones with a capacity.
- With a negative entry in `assignment_costs`, `assignment_cost` cannot be hard. With a negative flow or distance, `flow_distance_cost` cannot. Both raise `ValueError` ("can have a negative raw cost on this problem"). On soft a negative total is a bonus.

```python
from optimaru.quadratic_assignment.constraints import FlowDistanceCost, get_constraints

solved = qap.solve(problem, constraints=[
    *(spec for spec in get_constraints() if spec.name != "flow_distance_cost"),
    FlowDistanceCost(),                           # the flow cost
    FlowDistanceCost(weight=10, offset=1000),     # + 10 x (what exceeds a budget of 1000)
])
```

## How it searches

- **Start**: facility `i` at location `i`, or the assignment you give.
- **Moves**: swaps only. Two facilities exchange their locations, so every state is a complete assignment.
- **Acceptance**: late acceptance [in stages](../README.md#late-acceptance-in-stages). The first history has 8 entries per facility, at least 400 and at most 3,200.

Settings to try when the result stops improving:

| Setting | What it does |
|---|---|
| `parallel_solver_count` | independent starts with different seeds, from the same first assignment |
| `acceptance.rule` = `SIMULATED_ANNEALING` or `RECORD_TO_RECORD_TRAVEL` | other ways out of a local optimum. `ENTITY_TABU` accepts only swaps that make nothing worse |

[Choosing the acceptance rule](../README.md#choosing-the-acceptance-rule) lists the rules and their parameters.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../README.md#starting-from-an-existing-solution)). Two things differ here:

- The assignment must be complete. A missing location, an unknown id or a facility used twice raises `ValueError`.
- The search runs without stages, so from a local optimum it rarely improves.

```python
from optimaru.quadratic_assignment import with_initial_solution

again = qap.solve(with_initial_solution(problem, solved), time_limit_seconds=1.0)
```

`recommend_placements` and `explain_placements` say what each location would score for a facility, and what each placement costs: [Recommend and explain placements](../README.md#recommend-and-explain-placements).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves and construction. The files are under `optimaru/quadratic_assignment/cpp/qap/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: a facility's location index, `-1` = unassigned) |
| `score/constraint/` | one component per constraint; `constraints.hpp` assembles the default set |
| `score/calculation/score_calculator.cpp` | `prepare()` (validation, flat matrices) and the full recompute, the reference the components are checked against |
| `solver.cpp` | the engine setup and the start (`start()`) |

A move or a start of your own must keep every facility at its own location, or the solve ends with an error. `solve` runs its starts with `solve_multistart`, which does not pass on moves added with `engine.add_move_operator(...)`: switch to `optimaru::solve_parallel_starts` first ([Extending a use case](../../extending.md)). A move from a [move library](../../move-libraries.md) reaches every start.

Build and test:

```sh
OPTIMARU_USE_CASES=quadratic_assignment uv sync && uv run pytest -q tests/quadratic_assignment
cmake -B build -DOPTIMARU_USE_CASES=quadratic_assignment && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/quadratic_assignment/qap_demo 2      # the demo: a plant layout and a random 25-facility instance
```

## Benchmark

[`benchmarks/quadratic-assignment`](../../../benchmarks/quadratic-assignment/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. In the run of 2026-12-17 (30 s per solver, 20 instances of 6 to 25 facilities) it was better on 10 and equal on 10.

It also runs the [QAPLIB instances](../../../benchmarks/quadratic-assignment/README.md#qaplib) with 30 to 50 facilities against their best-known values.
