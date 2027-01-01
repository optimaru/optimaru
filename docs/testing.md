# Testing

How to run the tests, and the two checks CI adds to them.

## Tests

1. Python: `uv sync && uv run pytest`. For some use cases only, run
   `export OPTIMARU_USE_CASES=knapsack` first and keep it exported, then `uv run pytest tests/knapsack`.
2. C++, the engine alone (`none`), every use case (`all`, the default) or a list such as
   `knapsack,vehicle_routing`:

   ```sh
   cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build && ctest --test-dir build
   ```

Every use case runs the same contract tests (`tests/test_solve_contract.py`,
`tests/test_solver_config_contract.py`, `tests/test_constraints_contract.py`, `tests/test_api.py`). Six
that pin one value per entity also run `tests/test_pinned_contract.py`. These tests skip the use cases
`OPTIMARU_USE_CASES` leaves out. The engine tests compare every feature with brute force on two small
problems.

## Coverage

CI measures line and function coverage and fails below the floors in `ci.yml` (`min-lines`,
`min-functions`). Raise them when coverage goes up; never lower them to make a pull request pass.

- **C++** is counted over `core/` and `optimaru/*/cpp/`, from the C++ tests only and without the demo programs
  (`main.cpp`). A template counts once, covered when any of its instances ran. One that no test instantiates is
  not counted at all.
- **Python** is counted over `optimaru/`, from the whole `pytest` suite.

Locally (gcovr from PyPI; on macOS, add `--gcov-executable "xcrun llvm-cov gcov"`):

```sh
cmake -B build-cov -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=--coverage -fprofile-update=atomic -O0" -DCMAKE_EXE_LINKER_FLAGS=--coverage
cmake --build build-cov -j && ctest --test-dir build-cov
uvx gcovr --root . --filter core/ --filter optimaru/ --exclude '.*/main\.cpp' --lcov coverage/cpp.info --txt-summary build-cov
python3 scripts/lcov_merge_instances.py coverage/cpp.info

uv sync && uv run pytest -q --cov --cov-report=lcov:coverage/python.info --cov-report=term
```

## Sanitizers

CI also builds the C++ tests with the address and undefined-behaviour sanitizers, and again with the
thread sanitizer. They fail a test that reads freed memory, indexes out of range, overflows a signed
integer or races on a variable. Each kind needs its own build directory:

```sh
cmake -B build-asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOPTIMARU_SANITIZE=address,undefined
cmake --build build-asan -j && ctest --test-dir build-asan -j4

cmake -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOPTIMARU_SANITIZE=thread
cmake --build build-tsan -j && ctest --test-dir build-tsan -j4
```

`-DOPTIMARU_USE_CASES=<use case>` (or `none`) narrows either build.
