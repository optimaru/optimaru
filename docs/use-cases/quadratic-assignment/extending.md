# Quadratic assignment: adding a constraint, step by step

Add a constraint to the quadratic assignment in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `unusedLocationCapacityCost`: the capacity a location has beyond the demand of the facility standing there. It keeps the large locations for the facilities that need them.

## How an assignment is scored

- The score is kept per **unit**: one location. Its **members** are the facilities standing there: one, or two for a moment in the middle of a swap.
- A move swaps two facilities, so it touches two locations.
- The side constraints are a sum of one term per location. The objectives are **global**: each keeps one total for the whole assignment.
- Every solve searches on an assembly of these components (`cpp/qap/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/calculation/score_calculator.cpp), scores a finished assignment with the same components, built from nothing. The tests compare the incremental score with it.

## 1. Change a constraint that exists

```python
import random

from optimaru import quadratic_assignment as qap
from optimaru.quadratic_assignment.constraints import FlowDistanceCost, ForbiddenAssignmentsCost, get_constraints
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

size = 40
rng = random.Random(5)  # the generator of the benchmark, at 40 facilities
facilities = [f"F{i}" for i in range(size)]
locations = [f"L{i}" for i in range(size)]
flows = [[0] * size for _ in range(size)]
distances = [[0] * size for _ in range(size)]
for a in range(size):
    for b in range(a + 1, size):
        flows[a][b] = flows[b][a] = rng.randint(0, 9)
        distances[a][b] = distances[b][a] = rng.randint(1, 9)
problem = QuadraticAssignmentProblemModel(
    facilities=facilities,
    locations=locations,
    flows=flows,
    distances=distances,
    fixed_assignments={locations[0]: facilities[size - 1]},
    forbidden_assignments=[{"facility": facilities[0], "location": locations[1]}],
    facility_demands={name: rng.randint(1, 9) for name in facilities},  # not in the benchmark
    location_capacities={name: 9 for name in locations[::2]},  # not in the benchmark
)

changed = {"flow_distance_cost", "forbidden_assignments_cost", "assignment_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    FlowDistanceCost(weight=2),                                        # heavier (default 1)
    ForbiddenAssignmentsCost(level="soft", weight=500),                # hard by default
]                                                                      # assignment_cost: dropped
result = qap.solve(problem, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished assignment with other picks:

```python
from optimaru.quadratic_assignment.constraints import score

raw = qap.constraint_costs(result, picks)  # raw cost of every constraint, per location or as one total
print(score(raw, picks))                   # the score those picks give this assignment
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/common.hpp) by what the constraint is:

| The cost is | Base | You write |
| --- | --- | --- |
| a sum of one term per location | `QapUnitConstraint` | `cost(problem, location, members)` |
| one number for the whole assignment | `QapMemberChangeGlobalConstraint` | `reset()`, `on_member_changed()` and `cost()` |

The example reads one location and the facility on it, so it is one function.

**1. The component**, `optimaru/quadratic_assignment/cpp/qap/score/constraint/unused_location_capacity_cost.hpp`:

```cpp
#ifndef QAP_SCORE_CONSTRAINT_UNUSED_LOCATION_CAPACITY_COST_HPP
#define QAP_SCORE_CONSTRAINT_UNUSED_LOCATION_CAPACITY_COST_HPP

#include "qap/score/constraint/common.hpp"

namespace qap {

// Off by default (weight 0). Location capacity left unused. Per location with a capacity: max(0,
// capacity - demand of its facilities). A facility missing from facility_demands has demand 0.
struct UnusedLocationCapacityCost final : QapUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UnusedLocationCapacityCost(double weight = kDefaultWeight)
        : QapUnitConstraint("unusedLocationCapacityCost", weight, kDefaultLevel) {}

    void on_reset(const QuadraticAssignmentProblem& problem) override {
        detail::requirePrepared(problem);
    }

    double cost(const QuadraticAssignmentProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.hasCapacity[unit]) return 0.0;
        std::int64_t demand = 0;
        for (int facility : members) demand += problem.demandOf[facility];
        const std::int64_t unused = problem.capacityOf[unit] - demand;
        return unused > 0 ? static_cast<double>(unused) : 0.0;
    }
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_UNUSED_LOCATION_CAPACITY_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `unused_location_capacity_cost` from it.
- `on_reset()` checks that `ScoreCalculator::prepare()` ran, which builds `hasCapacity`, `capacityOf` and `demandOf`.
- `cost()` loops over the members because a caller may write any state: an empty location, or two facilities on one.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: a hard contribution is rounded per location.
- A constraint that reads flows, distances or direct costs may come out negative. It then overrides `raw_cost_can_be_negative()`, as `AssignmentCost` does, and the engine refuses it on the hard level.

**2. The Python spec**, `optimaru/quadratic_assignment/_constraints/unused_location_capacity_cost.py`:

```python
from ..._constraint import Constraint


class UnusedLocationCapacityCost(Constraint):
    """Location capacity beyond the demand of its facilities. Default: soft, weight 0 (off)."""

    name = "unused_location_capacity_cost"
    label_en = "Unused location capacity"
    label_ko = "남는 위치 용량"
    description_en = (
        "Capacity of each location beyond the demand of the facility standing there, summed over the locations "
        "with a capacity; a facility without a facility_demands entry has demand 0. One unit of cost is one "
        "unit of capacity left unused; 0 means every location with a capacity is filled. "
        "Off by default (weight 0)."
    )
    description_ko = (
        "용량이 정해진 위치마다 배치된 시설의 수요를 채우고 남은 용량을 더합니다. facility_demands에 없는 시설의 "
        "수요는 0입니다. 남은 용량 1단위가 비용 1이며, 0이면 용량이 정해진 위치가 모두 가득 찬 상태입니다. "
        "기본 가중치가 0이라 가중치를 지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`problem` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=quadratic_assignment
uv sync                                    # rebuilds optimaru.quadratic_assignment._core
```

The build also rewrites `optimaru/quadratic_assignment/_catalog.py`, which imports the class and makes its instance `unused_location_capacity_cost`. Commit that file with yours.

```python
from optimaru.quadratic_assignment.constraints import UnusedLocationCapacityCost

others = [spec for spec in get_constraints() if spec.name != "unused_location_capacity_cost"]
picks = [*others, UnusedLocationCapacityCost(weight=20)]
config = qap.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = qap.solve(problem, config=config, constraints=picks)
raw = qap.constraint_costs(result, picks)
print(sum(raw["unused_location_capacity_cost"]["costs"]), raw["flow_distance_cost"]["costs"])
```

This prints `37.0 [28872.0]`. A default solve of the same length leaves 74 of capacity unused at a flow cost of 28,328 (0.20.0).

## 3. Check it

**A test file of its own**, `tests/quadratic_assignment/test_unused_location_capacity_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""unused_location_capacity_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.quadratic_assignment as qap
from optimaru.quadratic_assignment.constraints import UnusedLocationCapacityCost, get_constraints
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

OTHERS = [spec for spec in get_constraints() if spec.name != "unused_location_capacity_cost"]


def plant(first, second, capacities):
    """F1 needs 5 and F2 needs 2; F1 at L1 costs 22 of flow, F2 at L1 costs 23."""
    return QuadraticAssignmentProblemModel(
        facilities=["F1", "F2"],
        locations=["L1", "L2"],
        flows=[[0, 3], [2, 0]],
        distances=[[0, 4], [5, 0]],
        facility_demands={"F1": 5, "F2": 2},
        location_capacities=capacities,
        assignment={"L1": first, "L2": second},
    )


@pytest.mark.parametrize(
    ("problem", "costs"),
    [
        (plant("F2", "F1", {"L1": 3, "L2": 10}), [1, 5]),
        (plant("F1", "F2", {"L1": 3, "L2": 10}), [0, 8]),  # L1 is over its capacity: nothing unused
        (plant("F1", "F2", {"L1": 5}), [0, 0]),  # L1 is full, L2 has no capacity
    ],
)
def test_the_cost_by_hand(problem, costs):
    assert qap.constraint_costs(problem)["unused_location_capacity_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    problem = plant("F2", "F1", {"L1": 3, "L2": 10})
    assert qap.calculate_score(problem, get_constraints()) == (0, -23)
    assert qap.calculate_score(problem, [*OTHERS, UnusedLocationCapacityCost(weight=2)]) == (0, -23 - 2 * 6)


def test_a_solve_keeps_the_score_right():
    config = qap.SolverConfig()
    config.stop.step_limit = 2_000
    picks = [*OTHERS, UnusedLocationCapacityCost(weight=2)]
    problem = plant("F1", "F2", {"L1": 2, "L2": 5})
    solved = qap.solve(problem, config=config, constraints=picks, full_assert=True)
    assert (solved.score_hard, solved.score_soft) == (0, -23)  # both locations are full
```

```sh
uv run pytest -q tests/quadratic_assignment tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=quadratic_assignment && cmake --build build -j
ctest --test-dir build --output-on-failure        # qap_test and qap_plugin_test
```

The other tests find the new constraint by themselves. `qap_plugin_test` walks at random with every constraint at a weight and compares each location's cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `qap.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/quadratic_assignment/reference_quadratic_assignment.py`, after your pull request.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
qap.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

After a swap the engine calls `cost()` once for each of the two locations. A refused swap puts the old results back without a call. What a swap costs depends on the constraint:

| The constraint is | Use | Per swap | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per facility at the location | `QapUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | one lookup per join or leave | [`forbidden_assignments_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/forbidden_assignments_cost.hpp) |
| a clamp, or another function of the location that does not add up per facility | `QapUnitConstraint` with `cost()` alone | the location's facilities | step 2 |
| a sum of one number per facility over the whole assignment | `QapMemberChangeGlobalConstraint` with one `int64` total | one addition per join or leave | [`assignment_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/assignment_cost.hpp) |
| a sum over pairs of facilities | the same, with its own copy of the locations, and `on_member_moved()` for a facility that moves | every facility, once per moved facility | [`flow_distance_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp) |

A delta is exactly `cost(with the facility) - cost(without it)`. The example is a clamp (second row), so a delta would save nothing. [Adding a cost](../../adding-a-cost.md#2-the-component) says what each function promises.

**Say which locations it can charge.** The engine skips the constraint on the others. `prepare()` has the list:

```cpp
    void on_reset(const QuadraticAssignmentProblem& problem) override {
        detail::requirePrepared(problem);
        scope_ = &problem.capacitatedLocations;
    }
```

```cpp
    const std::vector<int>* scoped_units() const override { return scope_; }

private:
    const std::vector<int>* scope_ = nullptr;
```

Half of the locations here have a capacity, so this halves the calls. The scope is also part of what the constraint means:

- `constraint_costs()` reports the scoped locations as `units`.
- With an `offset` and `clip=False`, only the scoped locations are charged.

At weight 0 the engine leaves a unit constraint out of the moves, so it costs a swap nothing.

**Keep raw costs whole numbers.** Add in `int64` and return `static_cast<double>` of the result.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `qap_test.cpp`, `qap_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off. One of them is `score_soft == -total_cost`: `total_cost` stays the flow cost plus the direct cost.
- The independent scorer, `tests/quadratic_assignment/reference_quadratic_assignment.py`, which the tests compare the default score with.
- The table in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/quadratic-assignment`](../../../benchmarks/quadratic-assignment) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

steps = 5_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    core = problem.to_core()
    config = qap.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.process_time()  # CPU time: one thread, so other work on the machine counts less
    qap.solve(core, config=config, constraints=picked)
    seconds = time.process_time() - start
    print(f"{label:14s} {steps / seconds / 1e6:5.2f} M steps/s  {core.score}")
```

Both lines must end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on the instance of step 1 (40 facilities; optimaru 0.20.0, one thread of an Apple M4 Max, CPU time, median of five runs). Rebuilding alone moves a figure by a few percent.

| Assembly | Million steps per second |
| --- | --- |
| five constraints, default path | 4.23 |
| five constraints, `get_constraints()` | 4.25 |
| + the example at weight 0 | 4.26 |
| + the example at weight 20 | 3.93 |
| + the example with the scope (step 4) at weight 20 | 4.13 |
| six constraints by default (step 5) | 4.13 |

**What it buys**: compare the results at the same budget over several seeds, with and without it.

```python
for seed in range(1, 6):
    config = qap.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = seed
    for picked in (others, picks):
        raw = qap.constraint_costs(qap.solve(problem, config=config, constraints=picked), picks)
        print(seed, sum(raw["unused_location_capacity_cost"]["costs"]), raw["flow_distance_cost"]["costs"])
```

Each line is the unused capacity and the flow cost, first without the constraint, then with it. Without it the five solves leave 55 to 76 unused; with it 37 to 41, at a flow cost from 22 lower to 544 higher (0.20.0).

Against CP-SAT, after step 5: `uv run quadratic-assignment-compare --seconds 10 --workers 8` in `benchmarks/quadratic-assignment/cpsat` ([README](../../../benchmarks/quadratic-assignment/README.md)). The QAPLIB instances have no capacities, so this constraint is 0 on them.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/qap/score/constraint/<subject>_cost.hpp` | new | | scope | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/quadratic_assignment/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/quadratic-assignment/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/quadratic_assignment/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/quadratic-assignment` | | | | results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
