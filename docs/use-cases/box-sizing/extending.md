# Box sizing: adding a constraint, step by step

Add a constraint to box sizing in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its eight constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, four checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `looseFitCost`: the shipments that leave in a box less than half full.

## How an assignment is scored

- The score is kept per **unit**: one candidate box. Its **members** are the parcels that ship in it. A parcel without a box (`-1`) is in no unit and scores nothing.
- A change moves one parcel. The moves on the set of sizes (`CloseBoxMove`, `OpenBoxMove`, `SwapBoxMove`) move many parcels in one batch.
- Every solve searches on an assembly of the components in `cpp/bs/score/constraint/`: the default one, `defaultConstraints()`, or the ones you pass as `constraints=`.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/box_sizing/cpp/bs/score/calculation/score_calculator.cpp): the default constraints written out by hand. `bs_plugin_test` checks that both give the same score.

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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick its base in [`score/constraint/common.hpp`](../../../optimaru/box_sizing/cpp/bs/score/constraint/common.hpp):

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

// Soft, off by default (weight 0): looseFitCost -- the shipments that leave
// in a box less than half full: the ones that need filler, and that a customer
// notices. Raw cost per box = over its parcels, the quantity of those whose
// volume is below half the box's; 0 = every shipment fills at least half of
// its box.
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

**2. The assembly**, `cpp/bs/constraints.hpp`: include the header, add its row to the comment that lists the set, and add one line to `defaultConstraints()`, after `ShippingCost`:

```cpp
    assembly.emplace<LooseFitCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score.

**3. The Python spec**, `optimaru/box_sizing/_constraints/loose_fit_cost.py`:

```python
from ..._constraint import Constraint


class LooseFitCost(Constraint):
    """The shipments that leave in a box less than half full. Opt-in: soft, weight 0."""

    name = "loose_fit_cost"
    label_en = "Loose fit"
    label_ko = "헐거운 포장"
    description_en = (
        "For each box, over the parcels that ship in it: the quantity of those whose volume is below half "
        "the box's. 0 means every shipment fills at least half of its box. Opt-in: the default weight is 0."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물 가운데 부피가 상자의 절반에 못 미치는 화물의 수량을 모두 더합니다. "
        "0이면 모든 출고가 상자의 절반 이상을 채웁니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
```

**4. Its default instance**, in `optimaru/box_sizing/constraints.py`: the import `from ._constraints.loose_fit_cost import LooseFitCost`, `loose_fit_cost = LooseFitCost()` with the other instances, that instance in `_DEFAULTS` after `shipping_cost` (the order of the catalog), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=box_sizing
uv sync                                    # rebuilds optimaru.box_sizing._core
```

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

The start and the moves do not price the new constraint; they only see the whole score. That is enough for a cost that mostly pulls the same way as the volume. For one that pulls another way, see [step 5](#5-put-it-on-the-default-path), the prices.

## 3. Check it

**A case worked out by hand**, in `verifyRawCostsByHand()` of `tests/box_sizing/cpp/bs_plugin_test.cpp`, with one case that costs and one that costs 0:

```cpp
    {
        // B0 holds 6,000,000 mm3. Four shipments of 1,000,000 fill a sixth of
        // it: loose. One of 3,000,000 fills half: not loose. In B1 (24,000,000)
        // seven shipments of 12,000,000 fill half.
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 4);
        addParcel(p, 300, 100, 100, 0, /*quantity*/ 1);
        addParcel(p, 400, 300, 100, 1, /*quantity*/ 7);
        check(rawCosts(p, "looseFitCost") == std::vector<double>{4.0, 0.0},
              "looseFitCost: four shipments fill less than half of B0; none in B1");
        p.parcels[0].box = -1;
        check(rawCosts(p, "looseFitCost") == std::vector<double>{0.0, 0.0},
              "looseFitCost: every shipment fills at least half of its box");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=box_sizing && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** Four checks fail until you add the ninth:

| File | What to add |
| --- | --- |
| `tests/box_sizing/cpp/bs_plugin_test.cpp`, `verifyCatalog()` | the count of 8, the row `rowIs<LooseFitCost>(rows[6], "looseFitCost", soft, 0.0, false)`, and the two globals one row down |
| `tests/box_sizing/test_constraint_specs.py` | `NAMES`; the row `("soft", 0.0, True, False, False)` in `test_constraint_info_reports_the_cpp_defaults`; the instance in `test_module_level_instances_keep_every_default` |
| [README.md](README.md) | the row in the constraint table, equal to `bs.constraint_info()` |
| `_core.pyi`, `examples/box-sizing.ipynb` | the docstrings of `list_constraints()` and `constraint_info()`; the notebook's output |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
config = bs.SolverConfig()
config.stop.step_limit = 5_000
bs.solve(build_problem(200), config=config, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same. To keep the check, add the constraint to the picks of `test_full_assert_solves_with_repeats_and_offsets`.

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
    // What one parcel adds to its box, whoever else is there.
    bool supports_delta() const override { return true; }
    double delta_cost(const BoxSizingProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return term(problem, entity, unit);
    }
```

`delta_cost()` must equal `cost(with the parcel) - cost(without it)` exactly. The `full_assert` solve of step 3 checks it.

**Do not add a delta here.** It made the example 6% slower (119 to 112 thousand steps per second), and the default assembly too (163 to 151, on the checkout that added this use case). Most steps move hundreds of parcels in one batch. `cost()` is asked once per touched box; a delta is asked for every parcel, and again when the move is turned down.

- **Compute once per solve** what reads only facts: build it in `on_reset()`, after `PerParcelConstraint::on_reset(problem);`.
- **A unit constraint at weight 0 costs a move nothing.** A global still gets every change, unless it declares `idle_at_weight_zero()` as `BoxTypeCount` does.
- **Keep raw costs whole numbers.** Compute in `int64` and return `static_cast<double>` of the result.

## 5. Put it on the default path

Do this when every solve should use the constraint. `bs_plugin_test` fails from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 10000000.0;` (ten litres of air per loose shipment).

**2. The term**, in `cpp/bs/score/calculation/score_calculator.cpp`. Include the header, keep the total per box, and add it after the box's cost. The recompute adds box by box in the order of the assembly, so that a fractional `cost` gives the same double on both:

```cpp
    std::vector<std::int64_t> looseOfBox(boxCount, 0);
    const LooseFitCost looseFit;
```

```cpp
        looseOfBox[box] += static_cast<std::int64_t>(looseFit.term(problem, p, box));
```

```cpp
        soft += LooseFitCost::kDefaultWeight * static_cast<double>(looseOfBox[b]);
```

A constraint over the boxes in use is counted the way `boxTypeLimitCost` is, from the boxes that hold a parcel or are required.

**3. The prices.** The start and the moves price a size in [`model/pricing.hpp`](../../../optimaru/box_sizing/cpp/bs/model/pricing.hpp):

- A cost that is one number per box is a term of `BoxRanking::unitPrice`.
- A cost that depends on the parcel too, such as this one, joins the group key and the group's price in `BoxRanking::of`, as `shippingCost` does (`perGroup`, `orderOf`, `priceOf`).
- Left out, the search still judges every step by the whole score.

**4. What states a score at the defaults**, and changes with it

- Expected scores in `bs_test.cpp` (the swap move's case and the optima of the small instances), `bs_plugin_test.cpp` (`verifyOverrides()`, the catalog row, `info()`), `test_models.py`, `test_initial_solution.py` and `test_solve.py`.
- The tables, the score formula and the counts in [README.md](README.md), [python.md](python.md), `constraints.py`, `__init__.py`, `_core.pyi`, `domain.hpp`, `score_calculator.hpp` and `common.hpp`.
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
| default path, eight constraints | 140 |
| assembly, eight constraints | 142 |
| assembly, eight + the example at weight 0 | 141 |
| assembly, eight + the example at ten litres | 119 |
| assembly, the same with the delta of step 4 | 112 |
| default path, nine constraints (step 5) | 120 |
| assembly, nine constraints (step 5) | 118 |

**What it buys**: solve `build_problem()` with the same `time_limit_seconds` and several seeds, with and without the constraint, and compare. After step 5, `uv run box-sizing-compare --seconds 10 --workers 8` in `benchmarks/box-sizing/cpsat` compares with CP-SAT ([README](../../../benchmarks/box-sizing/README.md)); it solves with the default constraints only.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/bs/score/constraint/<subject>_cost.hpp` | new | | a delta, if it pays | weight |
| `cpp/bs/constraints.hpp` | include, `emplace`, comment row | | | comment row |
| `_constraints/loose_fit_cost.py`, `constraints.py` | spec; import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/box_sizing/cpp/bs_plugin_test.cpp` | | cases, count, catalog row | | catalog row, expected scores |
| `tests/box_sizing/test_constraint_specs.py` | | lists, info row, cases with the constraint picked | | default scores |
| `docs/use-cases/box-sizing/README.md`, `python.md`, `_core.pyi` | | table row, lists | | defaults, formula |
| `cpp/bs/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/box_sizing/cpp/bs_test.cpp`, `tests/box_sizing/test_solve.py`, `test_models.py`, `test_initial_solution.py` | | | | expected scores |
| `benchmarks/box-sizing` | | | | the same term in the CP-SAT model, results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
