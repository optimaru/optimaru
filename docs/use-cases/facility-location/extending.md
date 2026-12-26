# Facility location: adding a constraint, step by step

Add a constraint to facility location in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its three constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | C++ test cases, the lists of constraints in the tests |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `demandDistanceCost`: the meters between a consumer and its facility, times the consumer's demand. You do not need it in practice: a consumer's `distance_weight` does the same ([Model](README.md#model)). It is here because it is small.

## How an assignment is scored

- The score is kept per **unit**: one facility. Its **members** are the consumers assigned to it. A consumer without a facility (`-1`) is in no unit and scores nothing.
- A move changes one or two consumers, or all consumers of a facility that opens or closes. Only the facilities they leave and join are scored again.
- Every solve searches on an assembly of the components in `cpp/fl/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. The search is the same for both.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/facility_location/cpp/fl/score/calculation/score_calculator.cpp): the three defaults written out by hand. `fl_plugin_test` checks that both give the same score.

## 1. Change a constraint that exists

The package has no demo data, so this page builds an instance:

```python
import random

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost


def build_problem(facility_count=80, consumer_count=600, seed=2):
    """Uniform points in the demo's box, demand 5 to 25, five times the total demand in capacity."""
    rng = random.Random(seed)

    def point():
        return fl.Location(rng.uniform(51.44, 51.56), rng.uniform(-0.16, -0.01))

    demands = [rng.randint(5, 25) for _ in range(consumer_count)]
    capacity = 5 * sum(demands) // facility_count
    facilities = [
        fl.Facility(f"F{index}", point(), max(1000, int(rng.gauss(50_000, 10_000))), capacity)
        for index in range(facility_count)
    ]
    consumers = [fl.Consumer(f"C{index}", point(), demand) for index, demand in enumerate(demands)]
    return fl.FacilityLocationProblem(facilities, consumers)


problem = build_problem()
picks = [
    FacilityCapacityCost(level="soft", weight=1000),     # hard by default
    FacilitySetupCost(weight=3),                         # heavier (default 2)
    DistanceFromFacilityCost(exponent=2, weight=0.001),  # squared per facility (default 6, linear)
]                                                        # a constraint you leave out is not scored
fl.solve(problem, time_limit_seconds=10, constraints=picks)
```

`fl.solve()` solves a `FacilityLocationProblem` in place, and a problem solved again starts from the solution it holds. Build a new one for every solve you compare.

To try weights without solving again, score a finished assignment with other picks:

```python
from optimaru.facility_location.constraints import score

raw = fl.constraint_costs(problem, picks)  # raw cost of every constraint, per facility
print(score(raw, picks))                   # the score those picks give this assignment
```

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

[`score/constraint/common.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/common.hpp) has the bases:

| The constraint is | Base | You write |
| --- | --- | --- |
| a function of one facility and its consumers | `FlUnitConstraint` | `cost(problem, unit, members)` |
| a function of the demand a facility carries (a limit, a target) | `optimaru::LoadConstraint<YourCost, FacilityLocationProblem, FacilityLoads>` (the class names itself) | `load_cost(problem, unit, load)` |
| a statistic across facilities (how many are open, the gap between two loads) | `FlGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` |

**1. The component**, `optimaru/facility_location/cpp/fl/score/constraint/demand_distance_cost.hpp`:

```cpp
#ifndef FL_SCORE_CONSTRAINT_DEMAND_DISTANCE_COST_HPP
#define FL_SCORE_CONSTRAINT_DEMAND_DISTANCE_COST_HPP

#include "fl/score/constraint/common.hpp"

namespace fl {

// Soft, off by default (weight 0): demandDistanceCost — the meters every
// assigned consumer stands from its facility, times the demand it draws. Raw
// cost per facility = sum over its consumers of demand * meters (0 for an
// unused facility), so 0 = all demand is served on the spot.
struct DemandDistanceCost final : FlUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DemandDistanceCost(double weight = kDefaultWeight)
        : FlUnitConstraint("demandDistanceCost", weight, kDefaultLevel) {}
    void on_reset(const FacilityLocationProblem& problem) override {
        detail::requirePrepared(problem);
    }
    double cost(const FacilityLocationProblem& problem, int unit,
                const std::vector<int>& members) const override {
        std::int64_t demandMeters = 0;
        for (int consumer : members) {
            demandMeters += problem.consumers[consumer].demand * problem.distanceOf(consumer, unit);
        }
        return static_cast<double>(demandMeters);
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_DEMAND_DISTANCE_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `demand_distance_cost` from it.
- `on_reset()` calls `detail::requirePrepared(problem)`: `problem.distanceOf()` reads the distance matrix that `ScoreCalculator::prepare()` builds.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers. Add in `int64` and convert at the end, so that sums stay exact.

**2. The assembly**, `cpp/fl/constraints.hpp`: include the header, add its row to the comment that lists the set, and add one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<DemandDistanceCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/facility_location/_constraints/demand_distance_cost.py`:

```python
from ..._constraint import Constraint


class DemandDistanceCost(Constraint):
    """Distance (m) from each assigned consumer to its facility, times its demand. Opt-in: soft, weight 0."""

    name = "demand_distance_cost"
    label_en = "Demand-weighted distance"
    label_ko = "수요 가중 거리"
    description_en = (
        "For each assigned consumer: its demand times the distance in meters to its facility, summed. "
        "0 means all demand is served on the spot. Opt-in: the default weight is 0."
    )
    description_ko = (
        "배정된 고객마다 수요에 담당 시설까지의 거리(미터)를 곱해 모두 더합니다. "
        "0이면 수요가 있는 모든 고객이 담당 시설과 같은 곳에 있습니다. "
        "기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
```

**4. Its default instance**, in `optimaru/facility_location/constraints.py`: the import `from ._constraints.demand_distance_cost import DemandDistanceCost`, `demand_distance_cost = DemandDistanceCost()` with the other instances, that instance at the end of `_DEFAULTS`, and both names in `__all__`.

Build and use it (`build_problem` is from step 1):

```sh
export OPTIMARU_USE_CASES=facility_location
uv sync                                    # rebuilds optimaru.facility_location._core
```

```python
from optimaru.facility_location.constraints import DemandDistanceCost, get_constraints

others = [spec for spec in get_constraints() if spec.name != "demand_distance_cost"]
picks = [*others, DemandDistanceCost(weight=1)]
config = fl.SolverConfig()
config.stop.step_limit = 4_000_000
config.run.random_seed = 1
problem = build_problem()
fl.solve(problem, config=config, constraints=picks)
print(sum(fl.constraint_costs(problem, picks)["demand_distance_cost"]["costs"]))
```

This prints 10555383. A default solve of the same length leaves 11996129 (0.20.0).

With `cost()` alone the constraint is correct. It costs a pass over the consumers of each facility a move touches, and [step 4](#4-make-it-cheaper-per-move) removes that pass.

## 3. Check it

**Cases worked out by hand**, in `verifyRawCostsByHand()` of `tests/facility_location/cpp/fl_plugin_test.cpp`. Write one that costs, like this one, and one that costs 0:

```cpp
    {
        // Demands 3 and 5 at the origin, both served by F1 (0.25 deg away):
        // (3 + 5) * 27750 m on F1; F0's own consumer stands on it.
        FacilityLocationProblem p = twoFacilities();
        addConsumerAt(p, 0.0, 9, 0);
        addConsumerAt(p, 0.0, 3, 1);
        addConsumerAt(p, 0.0, 5, 1);
        check(rawCosts(p, "demandDistanceCost") == std::vector<double>{0.0, 222000.0},
              "demandDistanceCost: [0, 222000] (demand 8 served from 27750 m)");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=facility_location && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the fourth:

| File | What to add |
| --- | --- |
| `tests/facility_location/cpp/fl_plugin_test.cpp` | the counts of 3 in `verifyConstraintTotals()` and `verifyCatalog()`, and the new row. `rowIs()` expects a constraint that is on by default: make it expect `row.default_enabled == (weight > 0.0)` |
| `tests/facility_location/test_constraint_specs.py` | the name, the instance, the row `("soft", 0.0, True, False, False)`, and a pick list with the constraint in `test_full_assert_solves_with_repeats_and_offsets` |
| [README.md](README.md) | the row in the constraint table, equal to `fl.constraint_info()` |
| `optimaru/facility_location/_core.pyi` | the docstrings of `list_constraints()` and `constraint_info()` |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
fl.solve(build_problem(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same and nothing fails.

## 4. Make it cheaper per move

Most changes a search tries are rejected. When every constraint can say what a change would cost before it is made (a **preview**), the engine writes only the changes it keeps.

| The constraint is | Use | A change of one consumer | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per consumer, a fact of the problem | `FlUnitConstraint` with `delta_cost()` and `sums_member_facts()` | two numbers of a table that all such constraints share | [`distance_from_facility_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/distance_from_facility_cost.hpp) |
| a function of the demand a facility carries | `optimaru::LoadConstraint`: the context `FacilityLoads` keeps the demand of every facility | four calls of `load_cost()`, previewed | [`facility_capacity_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/facility_capacity_cost.hpp) |
| a step (is anybody there) | `FlUnitConstraint` with `delta_cost()` and `cost_is_constant_time()` | two reads, previewed | [`facility_setup_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/facility_setup_cost.hpp) |
| any other function of one facility | `FlUnitConstraint` with `cost()` alone | a pass over the consumers of both facilities, and no previews for the whole solve | step 2 |
| a statistic across facilities | `optimaru::MemberChangeGlobalConstraint<FacilityLocationProblem>`: your own totals in `on_member_changed()`, previews from `change_preview_cost()` and `batch_preview_cost()` | what your update costs | sports league scheduling's [`repeat_match_on_next_day_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/repeat_match_on_next_day_cost.hpp) |

The example is the first row:

```cpp
    // What one consumer adds to its facility: a fact of the problem, whoever else is there.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const FacilityLocationProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(problem.consumers[entity].demand *
                                   problem.distanceOf(entity, unit));
    }
```

- `delta_cost()` must equal `cost(with the consumer) - cost(without it)` exactly. The `full_assert` solve of step 3 checks it, and a seeded solve ends on the same score as before.
- With `sums_member_facts()` it must read the problem's facts only, not where anybody is now: the engine looks every term up once, when a solve starts.
- A constraint that needs another table of facts builds it in `on_reset()`.
- A unit constraint at weight 0 costs a move nothing. A global at weight 0 is still sent every change, unless it declares `idle_at_weight_zero()` ([`global_constraint.hpp`](../../../core/optimaru/score/constraint/global_constraint.hpp)).

With the constraint at weight 1, in million steps per second (0.20.0):

| Instance | `cost()` alone | with the delta |
| --- | --- | --- |
| 600 consumers, 80 facilities, 4 million steps | 1.71 | 2.63 |
| 3,000 consumers, 20 facilities, 1 million steps | 0.08 | 0.13 |

## 5. Turn it on by default

Do this when every solve should use the constraint. `fl_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute adds in `int64`.

**2. The term**, in `cpp/fl/score/calculation/score_calculator.cpp`. Include the header and read the weight off the component:

```cpp
constexpr auto kDemandDistanceWeight =
        static_cast<std::int64_t>(DemandDistanceCost::kDefaultWeight);
```

Add the weight to the `static_assert`, declare `std::int64_t demandDistance = 0;` in `ScoreCalculator::score()`, and add the sum to its loop over the consumers and to the soft level:

```cpp
        demandDistance += consumer.demand * problem.distanceOf(c, consumer.facility);
```

```cpp
    score.soft = static_cast<double>(-(kSetupWeight * setupCost + kDistanceWeight * distance +
                                       kDemandDistanceWeight * demandDistance));
```

**3. What states a score at the defaults**, and changes with it

- `fl_test.cpp`: the hand-computed scores with a distance in them.
- `fl_plugin_test.cpp`: "named edits == the same assembly listed by hand", and the catalog row of step 3.
- `test_constraint_specs.py`, `test_solve.py` and `test_distance_weights.py`: the default rows, weights and expected scores.
- The tables, the score formula and the counts in [README.md](README.md), [python.md](python.md), `_core.pyi`, the C++ comments and the Python docstrings.
- The CP-SAT model, `external_solver.facility_location` in [external-solver](https://github.com/optimaru/external-solver): a plugin class in its `constraints.py` and its entry in `REGISTRY`. Then the published results of [`benchmarks/facility-location`](../../../benchmarks/facility-location) and `CHANGELOG.md`. Until the model has the constraint, the benchmark compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

from optimaru.facility_location.constraints import get_constraints

steps = 4_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    problem = build_problem()
    config = fl.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    fl.solve(problem, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  soft {problem.score.soft}")
```

Both lines end on the same soft score. Compare two rates only when that holds: then the solves made the same moves and the difference is the scoring.

Measured on the instance of step 1, 4 million steps (optimaru 0.20.0, one thread of an Apple M4 Max, median of five runs). The first three rows made the same moves, and so did the last three.

| Solve | Million steps per second |
| --- | --- |
| default, three constraints | 0.99 |
| picks, three constraints | 0.99 |
| picks, three + the example at weight 0 | 0.98 |
| picks, three + the example at weight 1 | 1.71 |
| picks, the same with the delta of step 4 | 2.63 |
| default, four constraints (step 5) | 2.66 |

**What it buys**: solve `build_problem()` with the same `time_limit_seconds` over several values of `random_seed`, with and without the constraint in `constraints`, and compare.

Against CP-SAT, after step 5 and with the constraint in the CP-SAT model: `uv run facility-location-compare --seconds 10 --workers 8` in `benchmarks/facility-location/cpsat` ([README](../../../benchmarks/facility-location/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fl/score/constraint/<subject>_cost.hpp` | new | | `delta_cost`, `sums_member_facts` | weight |
| `cpp/fl/constraints.hpp` | include, `emplace`, comment row | | | comment row |
| `_constraints/demand_distance_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/facility_location/cpp/fl_plugin_test.cpp` | | cases, counts, catalog row | | builder case, catalog row |
| `tests/facility_location/test_constraint_specs.py` | | lists, info row, cases | | default scores |
| `docs/use-cases/facility-location/README.md`, `python.md`, `_core.pyi` | | table row, lists | | defaults, formula |
| `cpp/fl/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/facility_location/cpp/fl_test.cpp`, `test_solve.py`, `test_distance_weights.py` | | | | expected scores |
| external-solver, `benchmarks/facility-location` | | | | the same constraint, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
