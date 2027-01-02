# Facility location: adding a constraint, step by step

Add a constraint to facility location in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `demandDistanceCost`: the meters between a consumer and its facility, times the consumer's demand. You do not need it in practice: a consumer's `distance_weight` does the same ([Model](README.md#model)). It is here because it is small.

## How an assignment is scored

- The score is kept per **unit**: one facility. Its **members** are the consumers assigned to it. A consumer without a facility (`-1`) is in no unit and scores nothing.
- A move changes one or two consumers, or all consumers of a facility that opens or closes. Only the facilities they leave and join are scored again.
- Every solve searches on an assembly of the components in `cpp/fl/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. The search is the same for both.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/facility_location/cpp/fl/score/calculation/score_calculator.cpp), scores a finished assignment with the same components, built from nothing. The tests compare the incremental score with it.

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

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Off by default (weight 0). Meters from each consumer to its facility, times its demand. Per
// facility: the sum over its consumers.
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

At weight 0 it changes no default score.

**2. The Python spec**, `optimaru/facility_location/_constraints/demand_distance_cost.py`:

```python
from ..._constraint import Constraint


class DemandDistanceCost(Constraint):
    """Meters from each consumer to its facility * its demand. Default: soft, weight 0 (off)."""

    name = "demand_distance_cost"
    label_en = "Demand-weighted distance"
    label_ko = "수요 가중 거리"
    description_en = (
        "For each assigned consumer: its demand times the distance in meters to its facility, summed. "
        "0 means all demand is served on the spot. Off by default (weight 0)."
    )
    description_ko = (
        "배정된 고객마다 수요에 담당 시설까지의 거리(m)를 곱해 더합니다. "
        "0이면 수요가 있는 고객이 모두 담당 시설과 같은 위치에 있습니다. "
        "기본 가중치가 0이라 가중치를 지정해야 점수에 반영됩니다."
    )
```

Build and use it (`build_problem` is from step 1):

```sh
export OPTIMARU_USE_CASES=facility_location
uv sync                                    # rebuilds optimaru.facility_location._core
```

The build also rewrites `optimaru/facility_location/_catalog.py`, which imports the class and makes its instance `demand_distance_cost`. Commit that file with yours.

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

`cost()` alone is correct, but takes a pass over the consumers of each facility a move touches. [Step 4](#4-make-it-cheaper-per-move) removes that pass.

## 3. Check it

**A test file of its own**, `tests/facility_location/test_demand_distance_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""demand_distance_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.facility_location as fl
from optimaru.facility_location.constraints import DemandDistanceCost, get_constraints, score

OTHERS = [spec for spec in get_constraints() if spec.name != "demand_distance_cost"]
METERS = [[0, 700], [200, 0], [300, 100]]  # [consumer][facility]


def problem_of(*assignment):
    """Consumers of demand 9, 3 and 5; two facilities with room for all."""
    here = fl.Location(0, 0)
    problem = fl.FacilityLocationProblem(
        [fl.Facility("A", here, 0, 100), fl.Facility("B", here, 0, 100)],
        [fl.Consumer(str(i), here, demand) for i, demand in enumerate((9, 3, 5))],
        distances=METERS,
    )
    problem.set_assignment(assignment)
    return problem


@pytest.mark.parametrize(
    ("assignment", "costs"),
    [
        ((0, 0, 0), [3 * 200 + 5 * 300, 0]),
        ((0, 1, 1), [0, 5 * 100]),
        ((0, 1, -1), [0, 0]),  # the third has no facility
    ],
)
def test_the_cost_by_hand(assignment, costs):
    assert fl.constraint_costs(problem_of(*assignment))["demand_distance_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    raw = fl.constraint_costs(problem_of(0, 1, 1))
    assert score(raw) == (0, -6 * 100)  # the distance alone
    assert score(raw, [*OTHERS, DemandDistanceCost(weight=2)]) == (0, -6 * 100 - 2 * 500)


def test_a_solve_keeps_the_score_right():
    config = fl.SolverConfig()
    config.stop.step_limit = 2_000
    problem = problem_of(-1, -1, -1)
    fl.solve(problem, config=config, constraints=[*OTHERS, DemandDistanceCost(weight=2)], full_assert=True)
    assert problem.assignment() == [0, 1, 1]
```

```sh
uv run pytest -q tests/facility_location tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=facility_location && cmake --build build -j
ctest --test-dir build --output-on-failure        # fl_test and fl_plugin_test
```

The other tests find the new constraint by themselves. `fl_plugin_test` walks at random with every constraint at a weight and compares the score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `fl.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/facility_location/reference_facility_location.py`, after your pull request.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
fl.solve(build_problem(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does: at weight 0 a wrong value scores the same and nothing fails.

## 4. Make it cheaper per move

When every constraint can say what a change would cost before it is made (a **preview**), the engine writes only the changes it keeps.

| The constraint is | Use | A change of one consumer | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per consumer, a fact of the problem | `FlUnitConstraint` with `delta_cost()` and `sums_member_facts()` | two numbers of a table that all such constraints share | [`distance_from_facility_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/distance_from_facility_cost.hpp) |
| a function of the demand a facility carries | `optimaru::LoadConstraint`: the context `FacilityLoads` keeps the demand of every facility | four calls of `load_cost()`, previewed | [`facility_capacity_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/facility_capacity_cost.hpp) |
| a step (is anybody there) | `FlUnitConstraint` with `delta_cost()` and `cost_is_constant_time()` | two reads, previewed | [`facility_setup_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/facility_setup_cost.hpp) |
| any other function of one facility | `FlUnitConstraint` with `cost()` alone | a pass over the consumers of both facilities, and no previews for the whole solve | step 2 |
| a statistic across facilities | `optimaru::MemberChangeGlobalConstraint<FacilityLocationProblem>`: your own totals in `on_member_changed()`, previews from `change_preview_cost()` and `batch_preview_cost()` | what your update costs | sports league scheduling's [`repeat_match_on_next_day_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/repeat_match_on_next_day_cost.hpp) |

The example is the first row:

```cpp
    bool sums_member_facts() const override { return true; }
    double delta_cost(const FacilityLocationProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(problem.consumers[entity].demand *
                                   problem.distanceOf(entity, unit));
    }
```

- `delta_cost()` is exactly `cost(with the consumer) - cost(without it)`. The `full_assert` solve of step 3 checks it, and a seeded solve ends on the same score as before.
- With `sums_member_facts()` it reads the problem's facts only, not where anybody is now: the engine looks every term up once, when a solve starts.
- [Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

With the constraint at weight 1, in million steps per second (0.20.0):

| Instance | `cost()` alone | with the delta |
| --- | --- | --- |
| 600 consumers, 80 facilities, 4 million steps | 1.71 | 2.63 |
| 3,000 consumers, 20 facilities, 1 million steps | 0.08 | 0.13 |

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `fl_test.cpp`, `fl_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off.
- The independent scorer, `tests/facility_location/reference_facility_location.py`, which the tests compare the default score with.
- The tables and the score formula in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/facility-location`](../../../benchmarks/facility-location) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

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

Both lines end on the same soft score. Compare two rates only when that holds: then the solves made the same moves.

Measured on the instance of step 1, 4 million steps (optimaru 0.20.0, one thread of an Apple M4 Max, median of five runs). The first three rows made the same moves, and so did the last three.

| Solve | Million steps per second |
| --- | --- |
| default | 0.99 |
| picks, the default constraints | 0.99 |
| picks, the defaults + the example at weight 0 | 0.98 |
| picks, the defaults + the example at weight 1 | 1.71 |
| picks, the same with the delta of step 4 | 2.63 |
| default, with the example on (step 5) | 2.66 |

**What it buys**: solve `build_problem()` with the same `time_limit_seconds` over several values of `random_seed`, with and without the constraint in `constraints`, and compare.

Against CP-SAT, after step 5: `uv run facility-location-compare --seconds 10 --workers 8` in `benchmarks/facility-location/cpsat` ([README](../../../benchmarks/facility-location/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fl/score/constraint/<subject>_cost.hpp` | new | | `delta_cost`, `sums_member_facts` | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/facility_location/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/facility-location/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/facility_location/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/facility-location` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
