# Food packaging: the C++ side

The C++ lives in [`optimaru/food_packaging/cpp/`](../../../optimaru/food_packaging/cpp), its tests in [`tests/food_packaging/cpp/`](../../../tests/food_packaging/cpp). How to use it is in the [guide](README.md), how to add a constraint in [extending.md](extending.md).

| File | What it holds |
|---|---|
| `fp/model/domain.hpp` | the problem, its `optimaru::SolutionTraits` (**sequence** shape; the pinned jobs at the head of a line are hidden from the engine) and the medium level (`kMediumFold`) |
| `fp/score/constraint/` | one component per constraint; `fp/constraints.hpp` assembles the default set |
| `fp/score/constraint/line_times.hpp` | `detail::LineTimes`, the walk of a line that the five constraints share |
| `fp/score/calculation/score_calculator.cpp` | the full recompute, the reference the components are checked against; also `prepare`, the derived job times and `analyze` |
| `fp/solver.cpp` | the engine setup, and the operators: `assignMissingOperators` before the search, `improveOperatorAssignment` after it |
| `fp/model/demo_data.cpp` | the demo plant, drawn with seed 37; Monday 00:00 is minute 0 |
| `main.cpp` | the demo; exits non-zero when hard 0 is not reached |

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=food_packaging
cmake --build build -j4
./build/food_packaging/fp_test && ./build/food_packaging/fp_plugin_test && ./build/food_packaging/fp_demo
```

`fp_demo` takes the seconds to run, 10 by default.

## Semantic notes

- `minStartTime`, `priority` and the work calendar (`fromMinute`, `toMinute`) are read by no constraint.
- The first job of a line starts producing at the line start, with a cleaning window of length zero.
- `operatorCleaningConflictCost` counts pairs on different lines only: the cleaning windows of one line never overlap.
- A score treats lines without an operator (`operator_index == -1`) as if they shared one. A solve gives every line an operator first.
- The pinned jobs of a line must be its first ones; `prepare` checks it. Pinning the jobs that have already started always fits.
