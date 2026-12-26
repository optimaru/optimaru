# Quadratic assignment: adding a constraint, step by step

Add a constraint to the quadratic assignment in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its five constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | its total in the full recompute, tests, the Python reference scorer |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header, two checks |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `unusedLocationCapacityCost`: the capacity a location has beyond the demand of the facility standing there. It keeps the large locations for the facilities that need them.

## How an assignment is scored

- The score is kept per **unit**: one location. Its **members** are the facilities standing there: one, or two for a moment in the middle of a swap.
- A move swaps two facilities, so it touches two locations.
- The three side constraints are a sum of one term per location. The two objectives are **global**: each keeps one total for the whole assignment.
- Every solve searches on an assembly of these components (`cpp/qap/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in `cpp/qap/score/calculation/score_calculator.cpp`: the five written out by hand. `qap_plugin_test` checks that both give the same score.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/common.hpp) by what the cost is:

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

// Soft, off by default (weight 0): unusedLocationCapacityCost — capacity a
// location has beyond the demand standing there. Raw cost per location =
// max(0, capacity - summed demand of its facilities) for a location with a
// capacity, 0 for one without; a facility missing from facility_demands has
// demand 0, so it leaves the whole capacity unused. 0 = every capacitated
// location is filled (a demand above the capacity costs 0 here: that is
// locationCapacityCost's).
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

**2. The assembly**, `cpp/qap/constraints.hpp`: include the header and add one line to `defaultConstraints()`, after `LocationCapacityCost`:

```cpp
    assembly.emplace<UnusedLocationCapacityCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/quadratic_assignment/_constraints/unused_location_capacity_cost.py`:

```python
from ..._constraint import Constraint


class UnusedLocationCapacityCost(Constraint):
    """Location capacity beyond the demand standing there. Opt-in: soft, weight 0."""

    name = "unused_location_capacity_cost"
    label_en = "Unused location capacity"
    label_ko = "남는 위치 용량"
    description_en = (
        "Capacity of each location beyond the demand of the facility standing there, summed over the locations "
        "with a capacity; a facility without a facility_demands entry has demand 0. One unit of cost is one "
        "unit of capacity left unused; 0 means every location with a capacity is filled. Its default weight is "
        "0, so it only counts once you give it a weight."
    )
    description_ko = (
        "용량이 정해진 위치마다 그 위치의 용량이 놓인 시설의 수요보다 큰 만큼을 모두 더한 값이며, "
        "facility_demands에 없는 시설의 수요는 0으로 봅니다. 남는 용량 1단위가 비용 1이며, 0이면 용량이 정해진 "
        "모든 위치가 가득 찬 것입니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
```

**4. Its default instance**, in `optimaru/quadratic_assignment/constraints.py`: the import `from ._constraints.unused_location_capacity_cost import UnusedLocationCapacityCost`, `unused_location_capacity_cost = UnusedLocationCapacityCost()` with the other instances, that instance in `_DEFAULTS` after `location_capacity_cost`, and both names in `__all__`.

Build and use it (`problem` and `get_constraints` are from step 1):

```sh
export OPTIMARU_USE_CASES=quadratic_assignment
uv sync                                    # rebuilds optimaru.quadratic_assignment._core
```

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

**The raw total in the full recompute.** The C++ tests compare the assembly with `RawCosts` for every constraint, on or off. Add a field after `locationCapacityCost` in `cpp/qap/score/calculation/score_calculator.hpp`:

```cpp
        std::int64_t unusedLocationCapacityCost = 0;
```

and its total at the end of `ScoreCalculator::rawCosts()` in `score_calculator.cpp`:

```cpp
    // unusedLocationCapacityCost: the other side of the same loads.
    for (int l : problem.capacitatedLocations) {
        raw.unusedLocationCapacityCost +=
                std::max<std::int64_t>(0, problem.capacityOf[l] - load[l]);
    }
```

In `tests/quadratic_assignment/cpp/qap_fixtures.hpp`, add the name after `"locationCapacityCost"` in `kConstraintNames` (now of size 6) and the field in the same place in `perConstraint()`.

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/quadratic_assignment/cpp/qap_plugin_test.cpp`: a positive cost and its score at a weight, then the zero cases.

```cpp
    {
        // unusedLocationCapacityCost: what each capacity has beyond the demand
        // standing there. It is opt-in, so it scores at a weight.
        QuadraticAssignmentProblem p = sideInstance();
        place(p, {1, 0});  // L1 (capacity 3) holds F2 (2), L2 (10) holds F1 (5)
        check(rawCosts(p, "unusedLocationCapacityCost") == std::vector<double>{1.0, 5.0},
              "unused capacity: positive [1, 5]");
        check(sameScore(scoreWith(defaultConstraints().weight("unusedLocationCapacityCost", 2), p),
                        Score{0, -26.0 - 12.0}),
              "unused capacity at weight 2: 2 x 6 soft on top of 3 + 23");
        identity(p);  // L1 holds F1 (5), over its capacity: nothing unused there
        check(rawCosts(p, "unusedLocationCapacityCost") == std::vector<double>{0.0, 8.0},
              "unused capacity: 0 on a location over its capacity");
        QuadraticAssignmentProblem none = emptyInstance(2);
        identity(none);
        check(rawCosts(none, "unusedLocationCapacityCost") == std::vector<double>{0.0, 0.0},
              "unused capacity: zero (no capacities)");
    }
```

Add the same pair of cases for the full recompute in `verifyConstraintsByHand()` of `qap_test.cpp`.

```sh
cmake -B build -DOPTIMARU_USE_CASES=quadratic_assignment && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the sixth:

| File | What to add |
| --- | --- |
| `tests/quadratic_assignment/cpp/qap_plugin_test.cpp` | the layout in `verifyTotalsAndLayout()` (the globals now start at the fifth entry); the name lists in `verifyNames()`; the count and the row in `verifyCatalog()`, where `rowIs()` must compare `row.default_enabled` with `weight > 0.0`; the entries read by index in `verifyRepeatsAndOffsets()` |
| `tests/quadratic_assignment/test_constraint_specs.py` | `NAMES`, the instances, the `constraint_info()` rows, the raw costs and units by hand; the default weights in `test_weight_none_means_the_component_default`; a case that picks it, at a weight and on the hard level |
| `tests/quadratic_assignment/reference_quadratic_assignment.py`, the independent scorer in Python | `REFERENCE_NAMES`, `ENGINE_NAME`, `(False, 0.0)` in `REFERENCE_DEFAULTS`, and the terms in `constraint_costs()`, below |
| `tests/quadratic_assignment/test_reference_parity.py` | the spec class in `SPECS`. No test fails without it, but the constraint is then not compared at other exponents |
| [README.md](README.md) | the row in the constraint table, equal to `qap.constraint_info()` |
| `python.md`, `__init__.py`, `_core.pyi`, `examples/quadratic-assignment.ipynb` | the score in words, the printed list |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.quadratic_assignment` | the same constraint for CP-SAT; its parity test fails for a constraint without one |

```python
        "unused_location_capacities": [
            max(0, capacity - facility_demands.get(assignment[location], 0))
            for location, capacity in location_capacities.items()
        ],
```

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
qap.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 the engine does not ask it on a move.

## 4. Make it cheaper per move

After a swap the engine calls `cost()` once for each of the two locations. A refused swap puts the old results back without a call. What a swap costs depends on the constraint:

| The constraint is | Use | Per swap | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per facility at the location | `QapUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | one lookup per join or leave | [`forbidden_assignments_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/forbidden_assignments_cost.hpp) |
| a clamp, or another function of the location that does not add up per facility | `QapUnitConstraint` with `cost()` alone | the location's facilities | step 2 |
| a sum of one number per facility over the whole assignment | `QapMemberChangeGlobalConstraint` with one `int64` total | one addition per join or leave | [`assignment_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/assignment_cost.hpp) |
| a sum over pairs of facilities | the same, with its own copy of the locations, and `on_member_moved()` for a facility that moves | every facility, once per moved facility | [`flow_distance_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp) |

A delta must equal `cost(with the facility) - cost(without it)` exactly. The example is a clamp (second row), so a delta would save nothing.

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

- `constraint_costs()` reports the scoped locations as `units`. Update the scoped entries in `verifyRepeatsAndOffsets()` and `test_the_scoped_side_constraints_report_their_units`.
- With an `offset` and `clip=False`, only the scoped locations are charged.

At weight 0 the engine leaves a unit constraint out of the moves, so it costs a swap nothing.

**Keep raw costs whole numbers.** Add in `int64` and return `static_cast<double>` of the result.

## 5. Put it on the default path

Do this when every solve should use the constraint. `qap_plugin_test` fails from the moment the weight is not 0 until the full recompute weighs the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`. Change the comment above the struct and the text of the Python spec with it.

**2. The term**, in `cpp/qap/score/calculation/score_calculator.cpp`. Include the header, read the weight off the component as `kUnusedWeight`, and add the weight to the first `static_assert` and the level to the second. Then weigh the total in `score()`:

```cpp
    score.soft = static_cast<double>(-(kUnusedWeight * raw.unusedLocationCapacityCost +
                                       kAssignmentWeight * raw.assignmentCost +
                                       kFlowWeight * raw.flowDistanceCost));
```

**3. The checks that compare both sides**: `(False, 1.0)` in `REFERENCE_DEFAULTS`, the row in `verifyCatalog()` and the row in `test_constraint_info_reports_the_cpp_defaults`.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `qap_test`, `qap_plugin_test`, `test_constraint_specs.py` and `test_solve.py`. One of them is `score_soft == -total_cost`: `total_cost` stays the flow cost plus the direct cost.
- The constraint table, lists and counts in [README.md](README.md), [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model in `external_solver.quadratic_assignment`, and then the published results of [`benchmarks/quadratic-assignment`](../../../benchmarks/quadratic-assignment) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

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

Against CP-SAT, after step 5 and with the constraint in the CP-SAT model: `uv run quadratic-assignment-compare --seconds 10 --workers 8` in `benchmarks/quadratic-assignment/cpsat` ([README](../../../benchmarks/quadratic-assignment/README.md)). The QAPLIB instances have no capacities, so this constraint is 0 on them.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/qap/score/constraint/<subject>_cost.hpp` | new | | scope | weight |
| `cpp/qap/constraints.hpp` | include, `emplace` | | | |
| `_constraints/unused_location_capacity_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | the spec's text, counts |
| `cpp/qap/score/calculation/score_calculator.hpp`, `score_calculator.cpp` | | the field, the raw total | | the weight, the term |
| `tests/quadratic_assignment/cpp/qap_fixtures.hpp` | | names, totals | | |
| `tests/quadratic_assignment/cpp/qap_plugin_test.cpp` | | case, layout, names, catalog | scoped entries | expected scores, row |
| `tests/quadratic_assignment/cpp/qap_test.cpp` | | a case by hand | | expected scores |
| `tests/quadratic_assignment/test_constraint_specs.py` | | lists, cases | `units` | row, expected scores |
| `tests/quadratic_assignment/test_solve.py` | | | | expected scores |
| `tests/quadratic_assignment/reference_quadratic_assignment.py` | | the constraint, weight 0 | | weight |
| `tests/quadratic_assignment/test_reference_parity.py` | | `SPECS` | | |
| `docs/use-cases/quadratic-assignment/README.md`, `python.md` | | table row | | defaults |
| external-solver, `benchmarks/quadratic-assignment` | | the same constraint | | results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
