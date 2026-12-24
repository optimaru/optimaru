# Quadratic assignment: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its five
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | the raw total in the full recompute, C++ test cases, the catalog in the tests, the Python reference scorer |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header, two checks |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `unusedLocationCapacityCost` measures how much capacity remains at a
location after accounting for the assigned facility's demand. It is the other side of
`locationCapacityCost`, which charges the demand over the capacity, and it keeps the large
locations for the facilities that need them. Every snippet below was compiled and run on
optimaru 0.4.3, and again, with every figure measured, on 0.20.0, the first release with a
single scoring path. Timing results may vary with the solver version.

## How an assignment is scored

A facility stands at a location. The score is kept per **unit**: one location, with
the facilities standing there as its **members**. That is one facility once the
assignment is complete, and two for a moment in the middle of a swap. The search
only swaps two facilities, so a move touches two locations. Three of the five constraints
are a sum of one term per location. The two objectives, the direct cost and flow
times distance, are one number for the whole assignment: they are **global**
components that keep their own totals.

Every solve searches on an assembly of components, one per constraint, in
`cpp/qap/score/constraint/`:

| | `qap.solve(problem)` | `qap.solve(problem, constraints=[...])` |
| --- | --- | --- |
| Assembly | the default one, `defaultConstraints()`: the five, at their defaults | the ones you list, with your settings |
| Final score | the full recompute, `ScoreCalculator::score()` in `cpp/qap/score/calculation/score_calculator.cpp` | your assembly's |
| Steps per second | 4.23 million | 4.25 million with the five defaults (the same assembly) |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The full recompute is the five written out by hand. `qap_plugin_test` checks that it and the
default assembly give the same score and every constraint the same raw total on 500 random
assignments.

The speeds are the instance of step 1 (40 facilities from the generator of the
benchmark, with demands and capacities added), 5 million steps, one thread of an Apple
M4 Max, in CPU time on a machine busy with other work, which lowers every figure alike;
[step 6](#6-measure) has the script. Step 5 also adds a constraint to the full recompute,
which gives the final score of a default solve.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override.
The generated instances of the benchmark have no demands and no capacities, so this one
adds them:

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
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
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

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/quadratic_assignment/constraints.py).
Stop here if the constraint you need is one of the five.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

[`score/constraint/common.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/common.hpp)
names two bases. Pick the base by what the cost is:

| The cost is | Base | You write |
| --- | --- | --- |
| a sum of one term per location | `QapUnitConstraint` | `cost(problem, location, members)` |
| one number for the whole assignment | `QapMemberChangeGlobalConstraint` | `reset()`, `on_member_changed()` and `cost()` |

The example reads one location and the facility on it, so it is one function. Four
edits:

**1. The component**,
`optimaru/quadratic_assignment/cpp/qap/score/constraint/unused_location_capacity_cost.hpp`:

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

The name passed to the base, `"unusedLocationCapacityCost"`, is the struct name with
a lower-case first letter. Python derives `unused_location_capacity_cost` from it.
`on_reset()` checks that `ScoreCalculator::prepare()` ran: `hasCapacity`, `capacityOf`
and `demandOf` are the flat caches it builds, and every solve runs it first. `cost()`
loops over the members because it must be right for any state a caller writes: a
location left empty, or two facilities on one. The solver asks it when a swap is
complete, so there it sees one facility.

The defaults live in these two constants and nowhere else; Python reads them through
`qap.constraint_info()`. `kDefaultLevel` is `Hard` or `Soft`: this domain has no
medium level, and `level="medium"` raises `ValueError`. A hard constraint returns whole
numbers, because a hard contribution is rounded per location. The flows, distances
and direct costs are not checked to be 0 or more. A constraint that reads them and can
come out negative on such data overrides `raw_cost_can_be_negative()`, as
`AssignmentCost` does, and the engine then refuses it on the hard level.

**2. The assembly**, `cpp/qap/constraints.hpp`: include the header, and add
one line to `defaultConstraints()`, after `LocationCapacityCost`. The catalog lists
the unit constraints first and the globals after them; the docs and the tests select
defaults by name, not by position, so the new entry displaces none of their picks:

```cpp
    assembly.emplace<UnusedLocationCapacityCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/quadratic_assignment/_constraints/unused_location_capacity_cost.py`:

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

**4. Its default instance**, in `optimaru/quadratic_assignment/constraints.py`: the import `from ._constraints.unused_location_capacity_cost import UnusedLocationCapacityCost`, `unused_location_capacity_cost =
UnusedLocationCapacityCost()` with the other instances, that instance in `_DEFAULTS`
after `location_capacity_cost`, and both names in `__all__`.

Build and use it:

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

On the instance above that prints `37.0 [28872.0]`. A default solve of the same
length (`constraints=None`) leaves 74 of capacity unused at a flow cost of 28,328.
The lowest the instance allows is 28: its pin keeps F39, a demand of 2, on L0.

What the base gave you: after a swap the engine calls `cost()` once for each of the
two locations it touched, and keeps the results. A refused swap puts the old results
back without another call. Each call is one facility and one comparison, so the
constraint is cheap from the start. At weight 0 the engine does not call it on a swap at
all: it costs the constraint when the solve starts, and again when `qap.constraint_costs()`
reports it.

## 3. Check it

**The raw total in the full recompute.** `RawCosts` in `cpp/qap/score/calculation/score_calculator.hpp`
holds the raw total of every constraint of the catalog, on or off, and both C++ tests compare
the assembly with it: `qap_plugin_test` on 500 random assignments, and `qap_test` after every
move of a random walk. So an opt-in constraint gets its total there too, unweighted: a field
after `locationCapacityCost`,

```cpp
        std::int64_t unusedLocationCapacityCost = 0;
```

and, at the end of `ScoreCalculator::rawCosts()` in `cpp/qap/score/calculation/score_calculator.cpp`,
the total from the loads it has summed already:

```cpp
    // unusedLocationCapacityCost: the other side of the same loads.
    for (int l : problem.capacitatedLocations) {
        raw.unusedLocationCapacityCost +=
                std::max<std::int64_t>(0, problem.capacityOf[l] - load[l]);
    }
```

The two tests compare the totals in catalog order: add the name after
`"locationCapacityCost"` in `kConstraintNames` and the field in the same place in
`perConstraint()`, both in `tests/quadratic_assignment/cpp/qap_fixtures.hpp`.

**Cases worked out by hand.** In `tests/quadratic_assignment/cpp/qap_plugin_test.cpp`,
with the other components' cases in `verifyRawCostsByHand()`: a positive cost and the
score it gives at a weight, then a location over its capacity and an instance without
capacities.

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

`qap_test.cpp` checks the full recompute by hand, a positive and a zero case per constraint
in `verifyConstraintsByHand()`; add the pair next to `locationCapacityCost`'s, on the same
locations (4 unused when a facility without demand stands on a capacity of 4).

```sh
cmake -B build -DOPTIMARU_USE_CASES=quadratic_assignment && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The catalog.** After step 2 alone, a sixth constraint fails one check of `qap_test` (its
walk has one total more than the recompute), six of `qap_plugin_test` and 116 Python tests:
seven that list the catalog and 109 of `test_reference_parity.py`, which checks that the
reference scorer (below) knows every constraint. Update them:

- `qap_plugin_test.cpp`: the layout in `verifyTotalsAndLayout()` (six entries, the
  globals from the fifth), the two name lists of `verifyNames()`, `rows.size() == 5`
  and the row in `verifyCatalog()`, and the scoped entries in
  `verifyRepeatsAndOffsets()`, which are read by index. `rowIs()` expects a constraint that
  is on by default; make it compare `row.default_enabled` with `weight > 0.0`.
- `tests/quadratic_assignment/test_constraint_specs.py`, seven tests: `NAMES`, the
  instances and the `constraint_info()` rows list the catalog,
  `test_constraint_costs_match_the_hand_calculation` and
  `test_the_scoped_side_constraints_report_their_units` list every entry of
  `constraint_costs()`, and `test_weight_none_means_the_component_default` gave every
  constraint the weight 1 (read the default weights from `constraint_info()` there).
- `tests/quadratic_assignment/reference_quadratic_assignment.py`, the independent
  scorer in plain Python that `test_reference_parity.py` compares the engine with, per
  constraint. Add the constraint's name to `REFERENCE_NAMES` and `ENGINE_NAME`, its
  default `(False, 0.0)` to `REFERENCE_DEFAULTS`, and its terms to `constraint_costs()`:

  ```python
          "unused_location_capacities": [
              max(0, capacity - facility_demands.get(assignment[location], 0))
              for location, capacity in location_capacities.items()
          ],
  ```

- `tests/quadratic_assignment/test_reference_parity.py`, its own list of the spec
  classes, `SPECS`. No test fails without the new class there, but
  `test_every_constraint_shapes_like_the_oracle` then leaves the constraint out.

With these every test passes again. Then add cases that pick the constraint, at a weight
and on the hard level (`test_levels_by_hand_on_both_paths` in `test_constraint_specs.py`).

**Moves against a full recompute.** Solve with every score checked against a full
recompute. It raises `RuntimeError` ("Score corruption: incremental score ... != full
recompute ...") if a move leaves the score stale:

```python
qap.solve(problem, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight for this: at weight 0 the engine does not ask it on a move,
so there is nothing to check.

**The tables and the CP-SAT model.** The constraint table in [README.md](README.md)
must equal `qap.constraint_info()`; add the row, and the header to the component files
its C++ section lists. [python.md](python.md),
`__init__.py` and `_core.pyi` describe the score in words, and the notebook
`examples/quadratic-assignment.ipynb` prints the constraint list. The benchmark
compares against `external_solver.quadratic_assignment` in
[external-solver](https://github.com/optimaru/external-solver): one plugin per
constraint, a subclass of the Python spec with its defaults from `constraint_info()`.
Its `tests/quadratic_assignment/test_constraint_parity.py` runs over
`list_constraints()` and pins permutations to compare each raw cost, so it fails for
a constraint without a plugin, opt-in or not. Mirror the constraint there with an exact
encoding.

## 4. Make it cheaper per move

On the assembly a swap costs, for every constraint in the picks, the two locations the
facilities leave and join. What that costs depends on the constraint:

| The constraint is | Use | Per swap | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per facility at the location | `QapUnitConstraint` with `cost()`, `supports_delta()` and `delta_cost()` | one lookup per join or leave | [`forbidden_assignments_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/forbidden_assignments_cost.hpp) |
| a clamp, or another function of the location that does not add up per facility | `QapUnitConstraint` with `cost()` alone | the location's facilities | step 2 |
| a sum of one number per facility over the whole assignment | `QapMemberChangeGlobalConstraint` with one `int64` total | one addition per join or leave | [`assignment_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/assignment_cost.hpp) |
| a sum over pairs of facilities | the same, with its own copy of the locations, and `on_member_moved()` for a facility that moves | every facility, once per moved facility | [`flow_distance_cost.hpp`](../../../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp) |

The example is the second row, and it stays without `delta_cost()`. A delta must equal
`cost(with the facility) - cost(without it)` exactly. For a clamp that depends on the
other facilities of the location, so the delta would add them up as `cost()` does and
save nothing. `cost()` is one facility and one comparison already. The time of a swap
goes to the last row: flow times distance walks all 40 facilities for each of the two
facilities that move. A move from one location to another reaches a global as one
`on_member_moved()` call, and this one takes what the facility added where it stood off
what it adds where it goes in that one walk, instead of a walk for the leave and another
for the join.

What is left is to say which locations the constraint can charge. `scoped_units()` returns
them, and the engine skips the constraint on the others. `prepare()` has the list:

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

Half of the locations of the instance have a capacity, so the scope halves the calls to
`cost()`. The solve prints the same line as before, as it must. The builds of step 2 and
step 4 ran at 3.93 and 4.13 million steps per second with the constraint at weight 20, and
the five alone at 4.29 and 4.28 in the same builds ([step 6](#6-measure)). A rebuild alone
can move a figure by a few percent, so measure a small change like this inside one build
too (an environment variable read in `on_reset()`, say), not only across two.

At weight 0 neither the scope nor the constraint costs a swap anything: the engine
leaves a unit constraint at weight 0 out of the moves. `get_constraints()` lists the
opt-in constraint at weight 0, and solving with it ran at 4.27 million steps per second
in the build of step 4, where the five alone ran at 4.28 (step 2: 4.26 and 4.29): the
speed of the five.

The scope is also part of what the constraint means, so settle it when you add the constraint:

- `constraint_costs()` reports the scoped locations as `units`. Two checks of step 3
  list them and change with the scope: the scoped entries in
  `verifyRepeatsAndOffsets()`, and
  `test_the_scoped_side_constraints_report_their_units`.
- A pick with an `offset` and `clip=False` shapes every location the constraint
  evaluates, a raw cost of 0 included. Without a scope that is every location; with
  it, the locations that have a capacity.

**Keep raw costs whole numbers.** Demands and capacities are `int64`, so the costs
stay exact. Return `static_cast<double>` of the integer result.

## 5. Put it on the default path

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`).
`qap.solve(problem)` searches on the default assembly, where the constraint already is, so
the weight turns it on; it reports the full recompute's score, so the recompute has to
weigh it too. `qap_plugin_test` compares the default assembly with the full recompute on
random assignments, so it fails from the moment the weight is not 0 until both sides
agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1.0;`.
It must be a whole number, because the full recompute adds in `int64`. The
comment above the struct and the Python spec (its docstring and the last sentence of
both descriptions) say weight 0; change them with it.

**2. The term**, in `cpp/qap/score/calculation/score_calculator.cpp`. The raw total is there since
step 3: include the header, read the weight off the component (`kUnusedWeight`), add it to
the first `static_assert` and its level to the second, and weigh the total in `score()`:

```cpp
    score.soft = static_cast<double>(-(kUnusedWeight * raw.unusedLocationCapacityCost +
                                       kAssignmentWeight * raw.assignmentCost +
                                       kFlowWeight * raw.flowDistanceCost));
```

The search does not read the recompute: the default solve ran at 4.13 million steps per
second with the sixth constraint on, against 4.23 with five, and with the constraint on it
makes other moves.

**3. The reference scorer.** Its default for the constraint becomes `(False, 1.0)`; left at
0, its default score differs from the engine's and 67 more tests of
`test_reference_parity.py` fail. The row in `verifyCatalog()` gets the weight 1, and
`test_constraint_info_reports_the_cpp_defaults` the row.

**4. What else moves.** With that done the comparisons pass on both sides, and
every check that states a score at the defaults fails:

- `qap_test`: 2 checks, the hand-computed scores of the side instance. Its identity
  assignment is now -45 soft, not -37, because L2 holds a demand of 2 on a capacity
  of 10;
- `qap_plugin_test`: 12 checks, the scores it works out by hand on the same instance
  (dropped components, overrides, exponents), and the catalog row;
- Python: 8 cases, in `test_constraint_specs.py` (6) and `test_solve.py` (2). One of
  them is `score_soft == -total_cost`: the model's `total_cost` stays the flow cost
  plus the direct cost;
- the table and the counts in [README.md](README.md), the score in
  [python.md](python.md), and the constraint lists and counts in the comments of
  `common.hpp`, `constraints.hpp`, `domain.hpp`, `score_calculator.hpp` and
  `bindings.cpp` and in the docstrings of
  `constraints.py`, `__init__.py` and `_core.pyi`;
- the CP-SAT model: without the constraint at the same weight in
  `external_solver.quadratic_assignment`,
  [`benchmarks/quadratic-assignment`](../../../benchmarks/quadratic-assignment) no
  longer compares one objective. Its published results and `CHANGELOG.md` follow.

## 6. Measure

**Steps per second.** The same number of steps on both paths, with one seed:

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

Both lines end on the same score: same seed, same steps, same assembly. If they
differ after a change, the default assembly and `get_constraints()` no longer agree.

| Measured on the instance of step 1, median of five runs | Steps per second |
| --- | --- |
| default path, five constraints | 4.23 million |
| assembly, `get_constraints()` (the five) | 4.25 million |
| assembly, five + the constraint of step 2 at weight 0 (the five, 4.29) | 4.26 million |
| assembly, five + the constraint of step 2 at weight 20 | 3.93 million |
| assembly, five + the constraint with the scope (step 4) at weight 0 (the five, 4.28) | 4.27 million |
| assembly, five + the constraint with the scope at weight 20 | 4.13 million |
| default path, six constraints (step 5) | 4.13 million |
| assembly, `get_constraints()` (the six, step 5) | 4.15 million |

Each state of the tree is its own build of the extension, and the builds took turns so
that the load of the shared machine fell on all of them alike. A build still moves the
figures of code it did not change a little: the five alone ran at 4.25, 4.29 and 4.28
in the builds of the unchanged tree, of step 2 and of step 4. The two default-path rows
are not the same work either: with the constraint on, the solve makes other moves. The
rows at weight 0 are each next to the five alone in the same build (in brackets): at
weight 0 the constraint costs a swap nothing, so they are the speed of the assembly
without it.

**Solution quality.** A constraint changes what the search can reach, so compare the results
at the same budget over several seeds, with and without it:

```python
for seed in range(1, 6):
    config = qap.SolverConfig()
    config.stop.step_limit = 2_000_000
    config.run.random_seed = seed
    for picked in (others, picks):
        raw = qap.constraint_costs(qap.solve(problem, config=config, constraints=picked), picks)
        print(seed, sum(raw["unused_location_capacity_cost"]["costs"]), raw["flow_distance_cost"]["costs"])
```

Each line is the unused capacity and the flow cost, without the constraint and then
with it at weight 20. On the instance the five solves without the constraint leave 74,
74, 76, 67 and 55 of capacity unused; with it they leave 37, 37, 38, 41 and 38. The
flow cost is 230 to 544 higher on three seeds, the same on one and 22 lower on one. A step limit makes
the lines repeatable.

Against CP-SAT at a fixed time: `uv run quadratic-assignment-compare --seconds 10
--workers 8` in `benchmarks/quadratic-assignment/cpsat`
([README](../../../benchmarks/quadratic-assignment/README.md)). It solves on the
default path only, so it measures a constraint after step 5 and with the constraint in the
CP-SAT model. The QAPLIB runs of `quadratic-assignment-public-bench`, in the same project, have no
capacities, so this constraint is 0 on them.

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
