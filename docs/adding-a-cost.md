# Adding a cost

A constraint is a named component that returns a **raw cost**: positive for a violation, `0` for
none. A reward returns `0` or less. The engine applies the level, the weight and the shaping
(`exponent`, `offset`, `clip`), which a caller can change per solve
([Constraints: names and knobs](constraints.md)).

The steps follow a vehicle routing cost,
[`latency_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/latency_cost.hpp).

In **bin packing** the build lists the constraints for you: write the component and the Python spec, and
skip step 3, step 4 and the list in step 5 ([its guide](use-cases/bin-packing/extending.md)).

## 1. Facts (only if the cost needs new input)

Add the field to `domain.hpp`, read it in `bindings.cpp`, and carry it through `to_core()` and
`from_core()` in `models.py`. Weights, seeds and time limits are not facts of the problem: they belong
to the constraint picks and the solver config.

## 2. The component

Most costs are a **unit constraint**: a function of one unit and its members.

| Shape | Unit | Members |
| --- | --- | --- |
| sequence | one list, such as a vehicle's route | its elements, in order |
| assignment | one value, such as an employee or a bin | the entities that have it, in no set order |

```cpp
#ifndef VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP
#define VRP_SCORE_CONSTRAINT_MY_RULE_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// What it measures. Per route: how the raw cost is computed.
struct MyRuleCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MyRuleCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("myRuleCost", weight, kDefaultLevel) {}

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;  // the list of unassigned visits is not a vehicle
        return 0;                            // the raw cost of route u with visits m
    }
};

}  // namespace vrp

#endif
```

**Names and defaults.** The struct is `<Subject>Cost`, its registry name the same with a lower-case
first letter, and Python derives `my_rule_cost` from that. Defaults are declared only as
`kDefaultWeight` and `kDefaultLevel`.

**Rules for every constraint:**

- `cost()` reads only its arguments and the problem's facts. Fields computed from the plan (arrival
  times, the score) are out of date while a move is tried. Build lookup tables in
  `on_reset(solution)`.
- It returns the same double for the same input, and does not read its own weight, level or shaping. A
  caller may pick one constraint twice, and the engine computes the raw cost once for both.
- A hard cost is a whole number: the engine rounds it per unit.
- A reward sets `reward = true;` in the constructor. It cannot be hard.
- If the raw cost of a non-reward can be negative on some data, override
  `raw_cost_can_be_negative(solution)`. The solve then refuses it on a hard level
  (`SignedCostLevelError`).
- `level_flippable = false;` keeps callers from changing the level.

**Choose a base class.** Each use case's `score/constraint/common.hpp` has its own unit base. The
engine's bases and helpers are in [`score/constraint/`](../core/optimaru/score/constraint):

| The cost | Use | Example |
| --- | --- | --- |
| depends on one unit | `UnitConstraint` (`unit_constraint.hpp`) | vehicle routing's above |
| depends on a unit's load (demand over capacity) | `LoadConstraint` with `UnitLoads` (`unit_loads.hpp`): write `load_cost(solution, unit, load)`. A unit without members costs 0 and is not asked | [`facility_capacity_cost.hpp`](../optimaru/facility_location/cpp/fl/score/constraint/facility_capacity_cost.hpp) |
| belongs to no single unit (a count, a balance) | `GlobalConstraint` (`global_constraint.hpp`): keep totals in `reset()` and `on_unit_changed()`, return them in `cost()` | [`mandatory_items_cost.hpp`](../optimaru/knapsack/cpp/ks/score/constraint/mandatory_items_cost.hpp) |
| the same, kept from joins and leaves (assignment) | `MemberChangeGlobalConstraint`: write `on_member_changed()`, exactly reversible | [`cut_weight_cost.hpp`](../optimaru/max_cut/cpp/mc/score/constraint/cut_weight_cost.hpp) |
| shares its totals with other constraints | `ContextGlobalConstraint` with a `ResetOnceContext` (`context_global.hpp`) | [`occupancy.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/occupancy.hpp) |
| counts members that overlap on a resource over time | `OccupancyGrid` (`occupancy_grid.hpp`): `join()` and `leave()` return the pairs made or broken | bed allocation's `NightOccupancy` |
| charges an uneven spread | `unfairness_from_aggregates` (`fairness.hpp`), on the sum and the sum of squares; six significant figures | [`shift_count_imbalance_cost.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/shift_count_imbalance_cost.hpp) |
| charges runs of consecutive positions | `RunRows` (`run_rows.hpp`): `change()`, `preview_move()` | `TeamSideRunConstraint` in [`sls/.../common.hpp`](../optimaru/sports_league_scheduling/cpp/sls/score/constraint/common.hpp) |
| measures distances on the globe | `haversine_meters()`, `smallest_enclosing_radius()` (`geo.hpp`) | [`max_route_radius_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/max_route_radius_cost.hpp) |
| keeps a group in one list (sequence) | `GroupPlacement` (`group_placement.hpp`) | [`visit_group_cost.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/visit_group_cost.hpp) |

**A shared context.** The context derives from `optimaru::ResetOnceContext`, names its key in `kKey`,
and rebuilds in `reset_once(solution)` or `reset_once(solution, members_per_unit)` behind
`claim_reset()`. A `ContextGlobalConstraint<Solution, Context>` only writes `cost()` from `context()`. A
unit constraint binds the context with `optimaru::shared_context_as<Context>()`. The solver reaches it
with `DecomposedObjective::shared_context<Context>()`, which returns `nullptr` when no global uses it.

**Make it faster.** All of these are optional. Each one is a promise the engine relies on, and
`ScoreChecks::Full` compares the deltas and previews with the applied score.

Assignment shape:

| Override | What you promise | What you gain |
| --- | --- | --- |
| `supports_delta()`, `delta_cost()` | exactly `cost(with the entity) - cost(without it)`; skip the entity itself if it is in the members | a change does not evaluate the whole unit |
| `cost_is_constant_time()` | `cost()` does not loop over the members | a move of many entities asks `cost()` once per unit |
| `sums_member_facts()` | the cost is a sum of one term per member, `delta_cost()` is that term, and it never reads the plan | one table for all such constraints, so ten cost a move what one does. Not used with shaping, for a hard term that is not whole, or above 2^21 entity-unit pairs (50 MB per start). Example: `PerStayConstraint` in [`ba/.../common.hpp`](../optimaru/bed_allocation/cpp/ba/score/constraint/common.hpp) |
| `supports_change_preview()`; a global also writes `change_preview_cost(solution, entity, from_unit, to_unit)` | the delta does not read the entity's own assignment, which still holds the old value | rejected changes are never written. Example: `DayOverlapConstraint` in [`mnt/.../common.hpp`](../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp) |
| `supports_batch_preview()`; `batch_delta_cost(solution, unit, members, batch)`, or for a global `batch_preview_cost(solution, moves, count)` | the default adds up `delta_cost()`: right only when the members' deltas do not depend on each other | the same for swaps and `BatchMove`s |
| `on_member_moved()` (global) | the same result as the leave and the join | one pass per move. Example: [`flow_distance_cost.hpp`](../optimaru/quadratic_assignment/cpp/qap/score/constraint/flow_distance_cost.hpp) |
| `raw_source()` (global) | the address of an `int64` total that is always current, with sign 1 or -1; not a total refreshed in `cost()` | the score is summed without calling the globals. With the context's `preview_moves(moves, count)`, previews are too. Example: [`lesson_pairs.hpp`](../optimaru/school_timetabling/cpp/st/score/constraint/quickstart/lesson_pairs.hpp) |
| `violation_source()` | the violated places, kept in a `ViolatedKeys` ([`violation_source.hpp`](../core/optimaru/score/constraint/violation_source.hpp)) | guided moves find an entity behind a hard violation (`violating_entity(rng)`) |

Previews are all or nothing: one constraint with a non-zero weight that does not support them makes the
engine apply and undo each trial. So does a compiled delta group (employee scheduling), for batches
only.

Sequence shape:

| Override | What you promise | What you gain |
| --- | --- | --- |
| `supports_piecewise_preview()`, `piecewise_cost()` | the cost of a list given as pieces of the current lists | a trial does not build the list |
| `supports_preview()` and its preview methods (global) | the cost after the previewed lists | one global without it makes the engine apply and undo every trial |
| `tells_alike_lists_apart()` returns false | the cost reads nothing of a list that the traits' `lists_alike(solution, a, b)` does not compare, such as its id | only one empty list of each kind is tried. All constraints must agree |
| `preview_term()`; for a global `preview_part_term()` or `costs_nothing()` | the cost is a whole-number term of a shared context | one call per list for all of them. Contract: [`shared_constraint_context.hpp`](../core/optimaru/score/constraint/shared_constraint_context.hpp); example: [`route_sums.hpp`](../optimaru/vehicle_routing/cpp/vrp/score/constraint/route_sums.hpp) |

A context that prices candidate lists keeps each answer in a `PreviewSlots<T>`
([`trolley_loads.hpp`](../optimaru/order_picking/cpp/op/score/constraint/trolley_loads.hpp)).

Either shape:

| Override | What you promise |
| --- | --- |
| `scoped_units()` | the listed units are the only ones that can cost anything |
| `reported_units()` | the units `constraint_costs()` reports. List the wider set here when `scoped_units()` leaves out units whose cost is always 0: with `clip=False` an offset is charged on every unit |
| `idle_at_weight_zero()` (global) | only this `cost()` reads its totals, and `reset()` rebuilds all of them. At weight 0 it is then sent no changes |
| `hears_member_changes()` (context), `notified_through_context()` (global) | the context is told each change once, and the global reads only the context |

Employee scheduling can also describe a rule to a move that builds a worker's row day by day:
`DescribesRow` in
[`row_rules.hpp`](../optimaru/employee_scheduling/cpp/es/score/constraint/row_rules.hpp). No move in
this repository reads it.

## 3. Add it to the assembly

Include the header in `constraints.hpp` and add one line to `defaultConstraints()`, in catalog order:

```cpp
assembly.emplace<MyRuleCost>();
```

Python can pick what this assembly holds. The [exceptions](extending.md#where-things-are) are employee
scheduling's second catalog, `disruption_cost`, which every use case builds from its pick, and
[a build's own constraints](build-extensions.md#constraints-beyond-the-default-assembly).

| Kind | `kDefaultWeight` | Effect |
| --- | --- | --- |
| Opt-in (right for most new constraints) | `0.0` | scores nothing until a caller gives it a weight. A unit constraint at weight 0 costs a move nothing. Skip step 4 |
| On by default | above 0 | changes every default solve and the published scores. Do step 4 |

A C++ caller edits the assembly by name: `weight()`, `soft()`, `drop()`, all in
[`constraint_assembly.hpp`](../core/optimaru/score/constraint/constraint_assembly.hpp). A constraint may be
added several times with `add_instance()`; `add_repeats()` adds instances of one component that differ only
in their settings, and computes the raw cost once. A name held several times is edited per instance
(`weight(name, instance, w)`, `drop_all(name)`), and its name alone throws. A reward (raw cost <= 0) never
goes to the hard level.

## 4. The full recompute (on-by-default costs only)

`score_calculator.cpp` computes the score of a finished plan from nothing, and `<ns>_plugin_test`
compares the default assembly with it, bit for bit. Add the raw cost there, multiplied by the
component's `kDefaultWeight` (read the constant, do not copy the number). The test fails until both
sides match.

Vehicle routing's covers only its core constraints, but its tests still compare the default assembly
with it, so a new default cost that charges those plans goes there too
([its guide](use-cases/vehicle-routing/extending.md)). For the rest of the change, see
[Turn it on by default](use-cases/bed-allocation/extending.md#5-turn-it-on-by-default) in bed
allocation's guide.

## 5. The Python spec

One class per file, in `optimaru/<uc>/_constraints/my_rule_cost.py`:

```python
from ..._constraint import Constraint


class MyRuleCost(Constraint):
    """What it measures. Default: soft, weight 0 (off)."""

    name = "my_rule_cost"
    label_en = "My constraint"
    label_ko = "..."
    description_en = "What one unit of cost is; what 0 means."
    description_ko = "..."
```

In `optimaru/<uc>/constraints.py` (bin packing: nothing, the build writes `_catalog.py`, which you commit):

1. import the class;
2. add an instance, `my_rule_cost = MyRuleCost()`;
3. put it in `_DEFAULTS`, at the same position as in `defaultConstraints()`;
4. add both names to `__all__`, which is sorted.

The spec holds no level or weight: they come from `constraint_info()`.

## 6. Tests

- **C++** (`<ns>_plugin_test.cpp`): one case calculated by hand, one that costs 0, and random moves
  under `ScoreChecks::Full` with the constraint picked. Pick it twice in one of them.
- **Python** (`tests/<uc>/test_constraint_specs.py`): update the expected `list_constraints()` and
  `constraint_info()`. Pick the constraint, change its weight and level, and check that
  `constraints.score(constraint_costs(...), picks)` equals the solver's score.
  `tests/test_constraints_contract.py` already checks what all use cases share.
- **Reference scorer**: seven use cases have an independent one in Python,
  `tests/<uc>/reference_<uc>.py`. A maintainer adds the cost there after your pull request.

## 7. Docs and the CP-SAT comparison

- Add the constraint to the table in `docs/use-cases/<slug>/README.md`. It must equal
  `constraint_info()`.
- Update `_core.pyi` and the use case's notebook in `examples/` if they list constraints.
- Most CP-SAT models are in [external-solver](https://github.com/optimaru/external-solver), which is
  frozen, so a new cost has no CP-SAT side there. If the cost is on by default, say so in the pull
  request: `benchmarks/<slug>/` then compares two different objectives. The models of box sizing,
  container loading, pickup and delivery, and school timetabling are in this repository, in
  `benchmarks/<slug>/cpsat`: add the cost there.
