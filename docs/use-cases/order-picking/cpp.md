# Order picking (C++)

The C++ is in [`optimaru/order_picking/cpp/`](../../../optimaru/order_picking/cpp), on the header-only engine (`core/optimaru`). The paths below are relative to it. The C++ tests are in [`tests/order_picking/cpp/`](../../../tests/order_picking/cpp).

Derived from the Timefold Quickstarts `order-picking` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)).

| File | What it holds |
|---|---|
| `op/model/domain.hpp` | the problem, `Warehouse`, `calculateDistance(warehouse, start, end)` and the `optimaru::SolutionTraits` (**sequence** shape: a trolley's `pickTaskIndices` is the decision) |
| `op/model/layout.hpp` | `makeGridWarehouse` and `makeNamedWarehouse`, which check their numbers; `checkLayout`; `ActiveDistances`, the distance table a solve reads (on a grid up to 2,048 distinct locations; beyond that distances are computed) |
| `op/model/demo_data.cpp` | the demo warehouse (seed 37: 37 products, 8 orders, 5 trolleys of 4 buckets of 48,000 cm3) |
| `op/score/constraint/` | one component per constraint. `trolley_loads.hpp` holds `TrolleyLoads`, the walk and the orders of every trolley, which the four read together |
| `op/constraints.hpp` | `defaultConstraints()`: the default set, which is also the `constraint_info()` catalog |
| `op/score/calculation/score_calculator.hpp` | the full recompute, the reference the components are checked against; the derived fields of a pick task |
| `op/move/custom/order_consolidate_move.hpp` | `OrderConsolidateMove` |
| `op/solver.hpp`, `op/solver.cpp` | the engine setup and its settings (`Solver::Config`) |
| `main.cpp` | the demo |

`Solver::solve(solution, calculator)` solves with an assembly of your own. It runs one start: `parallel_solver_count` does not apply.

## Build and run

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=order_picking
cmake --build build -j4
./build/order_picking/op_test         # scores by hand, previews, layouts, a fully checked solve
./build/order_picking/op_plugin_test  # the default assembly against the full recompute, the catalog
./build/order_picking/op_demo         # 10 s solve of the demo warehouse
```
