# Box sizing: adding a constraint, step by step

Add a constraint to box sizing in six steps, from a change in Python to one that every solve uses by default.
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

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names. Bin packing works the same way, and the draft pull request [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) shows all the files there.

The example is `looseFitCost`: the shipments that leave in a box less than half full.

## How an assignment is scored

- The score is kept per **unit**: one candidate box. Its **members** are the parcels that ship in it. A parcel without a box (`-1`) is in no unit and scores nothing.
- A change moves one parcel. The moves on the set of sizes (`CloseBoxMove`, `OpenBoxMove`, `SwapBoxMove`) move many parcels in one batch.
- Every solve searches on an assembly of the components in `cpp/bs/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/box_sizing/cpp/bs/score/calculation/score_calculator.cpp), scores a finished assignment with the same components, built from nothing. The tests compare the incremental score with it, and the default one with an independent scorer, [`bs_reference.hpp`](../../../tests/box_sizing/cpp/bs_reference.hpp).

## 1. Change a constraint that exists

```python
import optimaru.box_sizing as bs
from optimaru.box_sizing.constraints import BoxTypeCost, BoxWeightCost, VoidVolumeCost, get_constraints


def build_problem(parcel_count=1000, seed=2):
    """The demo warehouse with more parcel sizes: 24 candidate boxes, six box types."""
    return bs.generate_demo_data(seed=seed, parcel_count=parcel_count).to_core()


problem = build_problem()
changed = {
    "box_weight_cost": BoxWeightCost(level="soft", weight=1000),   # hard by default
    "void_volume_cost": VoidVolumeCost(exponent=1.1),              # shaped per box (default: linear)
    "box_type_cost": BoxTypeCost(weight=5_000_000),                # off by default: 5 litres per size
}
picks = [changed.get(spec.name, spec) for spec in get_constraints()]   # one you leave out is not scored
bs.solve(problem, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished assignment with other picks:

```python
from optimaru.box_sizing.constraints import score

raw = bs.constraint_costs(problem, picks)  # raw cost of every constraint: per box, or one count
print(score(raw, picks))                   # the score those picks give this assignment
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base in [`score/constraint/common.hpp`](../../../optimaru/box_sizing/cpp/bs/score/constraint/common.hpp) by what the constraint is:

| The constraint is | Base | You write |
| --- | --- | --- |
| a sum over a box's parcels of one number per parcel and box | `detail::PerParcelConstraint` | `term(problem, parcel, box)` |
| another function of one box and its parcels (a clamp on a total, a count) | `BsUnitConstraint` | `cost(problem, unit, members)` |
| a number over the boxes in use | `detail::BoxTypeCount` | `cost()`, from the count it keeps |
| any other statistic across boxes | `BsGlobalConstraint` | `reset()`, `on_unit_changed()`, `cost()` |

**1. The component**, `optimaru/box_sizing/cpp/bs/score/constraint/loose_fit_cost.hpp`:

```cpp
#ifndef BS_SCORE_CONSTRAINT_LOOSE_FIT_COST_HPP
#define BS_SCORE_CONSTRAINT_LOOSE_FIT_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// Off by default (weight 0). Shipments in a box less than half full. Per box: the summed quantity
// of its parcels whose volume is below half the box's.
struct LooseFitCost final : detail::PerParcelConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LooseFitCost(double weight = kDefaultWeight)
        : PerParcelConstraint("looseFitCost", weight, kDefaultLevel) {}
    double term(const BoxSizingProblem& problem, int parcel, int box) const override {
        const bool loose = 2 * problem.parcelVolume[parcel] < problem.boxVolume[box];
        return loose ? static_cast<double>(problem.parcels[parcel].quantity) : 0.0;
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_LOOSE_FIT_COST_HPP
```

Rules for the component:

- The name is the struct name with a lower-case first letter. Python derives `loose_fit_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: a hard cost is rounded per box.
- `problem.parcelVolume`, `problem.boxVolume` and the sorted sides are built once by `ScoreCalculator::prepare()`.
- A number that callers set, such as the half here, belongs on the problem: a field in `model/domain.hpp`, read in `bindings.cpp`, carried by `models.py`, with a row in `parameter_uses()`.

**2. The Python spec**, `optimaru/box_sizing/_constraints/loose_fit_cost.py`:

```python
from ..._constraint import Constraint


class LooseFitCost(Constraint):
    """Shipments in a box less than half full. Default: soft, weight 0 (off)."""

    name = "loose_fit_cost"
    label_en = "Loose fit"
    label_ko = "헐거운 포장"
    description_en = (
        "For each box, over the parcels that ship in it: the quantity of those whose volume is below half "
        "the box's. 0 means every shipment fills at least half of its box. Off by default (weight 0)."
    )
    description_ko = (
        "상자마다 부피가 상자 절반보다 작은 화물의 수량을 더합니다. 0이면 모든 화물이 상자의 절반 이상을 "
        "채웁니다. 기본 가중치가 0이라 가중치를 지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score and costs a move nothing.

Build and use it:

```sh
export OPTIMARU_USE_CASES=box_sizing
uv sync                                    # rebuilds optimaru.box_sizing._core
```

The build also rewrites `optimaru/box_sizing/_catalog.py`, which imports the class and makes its instance `loose_fit_cost`. Commit that file with yours.

```python
from optimaru.box_sizing.constraints import LooseFitCost, get_constraints

LITRES = 1_000_000                         # mm3
picks = [                                  # a loose shipment counts as ten litres of air
    LooseFitCost(weight=10 * LITRES) if spec.name == "loose_fit_cost" else spec for spec in get_constraints()
]
config = bs.SolverConfig()
config.stop.step_limit = 200_000
config.run.random_seed = 1
problem = build_problem()
bs.solve(problem, config=config, constraints=picks)
print(sum(bs.constraint_costs(problem, picks)["loose_fit_cost"]["costs"]), problem.void_volume())
```

This leaves 2,615 of the 3,424 shipments loose and ships 20,976 litres of air. A default solve of the same length leaves 2,752 loose and ships 20,055 litres. At a tenth of the weight nothing changes.

The start and the moves do not price the new constraint; they only see the whole score. That is enough for a cost that mostly pulls the same way as the volume. For one that pulls another way, see [step 5](#5-turn-it-on-by-default), the prices.

## 3. Check it

**A test file of its own**, `tests/box_sizing/test_loose_fit_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""loose_fit_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.box_sizing as bs
from optimaru.box_sizing.constraints import LooseFitCost, get_constraints

from .._settings import step_limited


def problem(boxes):
    """B0 holds 6,000,000 and B1 24,000,000. `loose` (1,000,000, x4), `half` (3,000,000) and `flat` (12,000,000, x7)."""
    return bs.BoxSizingProblem(
        [bs.Box("B0", 300, 200, 100), bs.Box("B1", 400, 300, 200)],
        [
            bs.Parcel(name, *sides, quantity=quantity, box=box)
            for (name, sides, quantity), box in zip(
                [("loose", (100, 100, 100), 4), ("half", (300, 100, 100), 1), ("flat", (400, 300, 100), 7)], boxes
            )
        ],
    )


@pytest.mark.parametrize(
    ("boxes", "costs"),
    [
        ([0, 0, 1], [4, 0]),  # a parcel of exactly half its box is not loose
        ([1, 1, 1], [0, 5]),
        ([-1, 0, 1], [0, 0]),
    ],
)
def test_the_cost_by_hand(boxes, costs):
    assert bs.constraint_costs(problem(boxes), [LooseFitCost(weight=5)])["loose_fit_cost"]["costs"] == costs


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "loose_fit_cost"]
    picks = [*others, LooseFitCost(weight=10_000_000)]
    solved = bs.solve(problem([-1] * 3), config=step_limited(bs, 2_000), constraints=picks, full_assert=True)
    # 4 loose ones and the air: 4 x 5,000,000 + 3,000,000 + 7 x 12,000,000.
    assert (solved.score.hard, solved.score.soft) == (0, -(4 * 10_000_000 + 107_000_000))
```

```sh
uv run pytest -q tests/box_sizing tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=box_sizing && cmake --build build -j
ctest --test-dir build --output-on-failure        # bs_test and bs_plugin_test
```

The other tests find the new constraint by themselves. `bs_plugin_test` walks at random with every constraint at a weight and compares each box's cost with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `bs.constraint_info()`, and a line to `CHANGELOG.md`.

**On a problem of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
config = bs.SolverConfig()
config.stop.step_limit = 5_000
bs.solve(build_problem(200), config=config, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

A step costs something, per constraint, for every box that parcels leave or join:

| The constraint is | Use | Per step | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per parcel | `detail::PerParcelConstraint`: `term()` | one pass over the parcels of each touched box, when the step ends | [`void_volume_cost.hpp`](../../../optimaru/box_sizing/cpp/bs/score/constraint/void_volume_cost.hpp) |
| another function of the whole box | `BsUnitConstraint` with `cost()` | the same | [`box_cost.hpp`](../../../optimaru/box_sizing/cpp/bs/score/constraint/box_cost.hpp) |
| the same sum, stating what one parcel adds | add `supports_delta()` and `delta_cost()` | one term per parcel that moves | none here; facility location's [`distance_from_facility_cost.hpp`](../../../optimaru/facility_location/cpp/fl/score/constraint/distance_from_facility_cost.hpp) |
| a statistic across boxes | `BsGlobalConstraint` with `on_member_changed()`: keep your own totals | what your update costs | `BoxTypeCount` in [`common.hpp`](../../../optimaru/box_sizing/cpp/bs/score/constraint/common.hpp) |

A delta for the example would be:

```cpp
    bool supports_delta() const override { return true; }
    double delta_cost(const BoxSizingProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return term(problem, entity, unit);
    }
```

It is exactly `cost(with the parcel) - cost(without it)`, which the `full_assert` solve of step 3 checks.

**Do not add a delta here.** It made the example 6% slower (119 to 112 thousand steps per second), and the default assembly too (163 to 151, on the checkout that added this use case). Most steps move hundreds of parcels in one batch. `cost()` is asked once per touched box; a delta is asked for every parcel, and again when the move is turned down.

- **Compute once per solve** what reads only facts: build it in `on_reset()`, after `PerParcelConstraint::on_reset(problem);`.
- **A unit constraint at weight 0 costs a move nothing.** A global still gets every change, unless it declares `idle_at_weight_zero()` as `BoxTypeCount` does.
- **Keep raw costs whole numbers.** Compute in `int64` and return `static_cast<double>` of the result.

[Adding a cost](../../adding-a-cost.md#2-the-component) says what each of these functions promises.

## 5. Turn it on by default

Do this when every solve should use the constraint.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 10000000.0;` (ten litres of air per loose shipment).

**2. The prices.** The start and the moves price a size in [`model/pricing.hpp`](../../../optimaru/box_sizing/cpp/bs/model/pricing.hpp):

- A cost that is one number per box is a term of `BoxRanking::unitPrice`.
- A cost that depends on the parcel too, such as this one, joins the group key and the group's price in `BoxRanking::of`, as `shippingCost` does (`perGroup`, `orderOf`, `priceOf`).
- Left out, the search still judges every step by the whole score.

**3. What states a score at the defaults** changes with it:

- Expected scores in the C++ and Python tests, and the optima of the small instances in `bs_test.cpp`.
- The independent scorer, `tests/box_sizing/cpp/bs_reference.hpp`, which `bs_plugin_test` compares the default score with on random assignments: add the cost there, written out without the component.
- The constraint table and the score formula in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings.
- The CP-SAT model of the benchmark, `benchmarks/box-sizing/cpsat/box_sizing_cpsat/model.py`: the same term in the price of a (group, box) pair, and a row in its tests. Without it the benchmark compares two objectives.
- The benchmark's published results, the figures of [Search](README.md#search) and `CHANGELOG.md`.

## 6. Measure

**Steps per second**: the same number of steps, one seed and one start, with `build_problem()` of step 1:

```python
import time

from optimaru.box_sizing.constraints import get_constraints

steps = 1_000_000
for label, picked in (("default path", None), ("assembly", get_constraints())):
    problem = build_problem()
    config = bs.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    config.run.parallel_solver_count = 1
    start = time.perf_counter()
    bs.solve(problem, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:14s} {steps / seconds / 1e3:6.1f} thousand steps/s  soft {problem.score.soft}")
```

Both lines end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree. Compare two rates only when both solves end on the same score: other constraints take other steps.

Measured on 1,000 parcel sizes and 24 boxes (optimaru 0.20.0, one thread of an Apple M4 Max, median of five runs), in thousand steps per second:

| Solve | Rate |
| --- | ---: |
| default path, the defaults | 140 |
| assembly, the defaults | 142 |
| assembly, the defaults and the example at weight 0 | 141 |
| assembly, the defaults and the example at ten litres | 119 |
| assembly, the same with the delta of step 4 | 112 |
| default path with the example (step 5) | 120 |
| assembly with the example (step 5) | 118 |

**What it buys**: solve `build_problem()` with the same `time_limit_seconds` and several seeds, with and without the constraint, and compare. After step 5, `uv run box-sizing-compare --seconds 10 --workers 8` in `benchmarks/box-sizing/cpsat` compares with CP-SAT ([README](../../../benchmarks/box-sizing/README.md)); it solves with the default constraints only.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/bs/score/constraint/<subject>_cost.hpp` | new | | a delta, if it pays | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/box_sizing/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/box-sizing/README.md`, `CHANGELOG.md` | | a row, a line | | defaults, formula |
| `cpp/bs/model/pricing.hpp` | | | | the price, if the start should follow it |
| `tests/box_sizing/cpp/bs_reference.hpp` | | | | the cost |
| the other tests in `tests/box_sizing/` | | | | expected scores |
| `benchmarks/box-sizing` | | | | the same term in the CP-SAT model, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
