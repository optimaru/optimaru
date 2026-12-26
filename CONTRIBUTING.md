# Contributing to optimaru

Most contributions add a **move** or a **constraint** to one of the 24 use
cases. Neither needs a change to the engine: both plug in from the use case.
This page is the short version. To learn the contracts on code that builds in seconds, start with
[`docs/extending-step-by-step.md`](docs/extending-step-by-step.md): one small program
([`examples/extending/tutorial.cpp`](examples/extending/tutorial.cpp)) takes a constraint from the
easiest way to write it (one plain function) to the fastest, then adds a move, and checks every
step. [`docs/extending.md`](docs/extending.md) is the full reference, with real use-case code to
copy from.

Two draft pull requests show a complete change each, file by file:
[Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) and [Example of adding a move](https://github.com/optimaru/optimaru/pull/377). They stay open as
examples and are not merged.

A question, or an idea you want to talk through before writing code, goes to
[GitHub Discussions](https://github.com/optimaru/optimaru/discussions); bugs go to the
[issues](https://github.com/optimaru/optimaru/issues).

## Set up

```sh
git clone https://github.com/optimaru/optimaru && cd optimaru
export OPTIMARU_USE_CASES=<uc>           # build and test one use case
uv sync                                  # builds optimaru.<uc>._core in place
uv run pytest -q tests/<uc>

cmake -B build -DOPTIMARU_USE_CASES=<uc> && cmake --build build -j
ctest --test-dir build --output-on-failure   # the engine tests and <uc>'s C++ tests
```

`<uc>` is the subpackage name, such as `vehicle_routing` or `bin_packing`. Leave
`OPTIMARU_USE_CASES` unset to build all 24, and keep it exported while you test:
uv rebuilds when it changes, and the three contract tests
(`tests/test_solve_contract.py`, `tests/test_solver_config_contract.py`,
`tests/test_constraints_contract.py`) and `tests/test_api.py` skip only the use cases it
leaves out.
You need a C++17 compiler, CMake and uv.

## What goes where

Three places, and most changes need only the second:

| | What belongs there | What does not |
| --- | --- | --- |
| `core/optimaru/` | the search engine: the step loop, acceptance, ruin and recreate, the built-in moves, the scoring machinery. All 24 use cases run on it | anything about one problem. No vehicles, shifts or bins in `core/` |
| `optimaru/<use case>/` | everything about one problem: its model, **its constraints, its moves**, its Python API | code of another use case: they never include each other |
| `tests/`, `docs/`, `examples/`, `benchmarks/` | the tests, guide, notebook and comparison of that use case, in the folder of its name | other solvers, except in `benchmarks/` |

So, for what you want to add:

- **A constraint or a move** goes into its use case: `score/constraint/` or `move/custom/` in
  `optimaru/<use case>/cpp/<ns>/`. Nothing in `core/` changes.
- **The same helper in two use cases** (counting overlaps, fairness, runs in a row): look in
  `core/optimaru/score/constraint/` first, it may be there. If not, a helper that knows nothing about
  either problem can go there.
- **A change to `core/`** touches every use case's results and speed. Talk it through in
  [Discussions](https://github.com/optimaru/optimaru/discussions) first, then see
  [Changing the engine](#changing-the-engine).
- **Something only your problem needs** does not have to be here: a [move library](docs/move-libraries.md)
  loads your move into an installed optimaru, and [`optimaru.modeling`](docs/modeling.md) takes a whole
  problem of your own in Python.

## Rules a cost and a move keep

A cost:

- returns the **raw** cost of one unit: positive for a violation, `0` for none. It does not read its own
  weight or level; the engine applies them.
- reads the problem's facts and the members it is given, not fields computed from the plan.
- is a whole number if it is hard.
- starts **opt-in** (`kDefaultWeight = 0.0`), so that no existing result changes.

A move:

- draws random numbers only from the `rng` it is given, through `optimaru/utils/random.hpp`.
- leaves pinned entities alone, and leaves nothing out that was in the plan.
- changes the solution only through `propose()` or `ctx.editor`, and undoes itself exactly.
- comes with a comparison: the same seeds and budget, with the move on and off. If the default search does
  as well without it, leave it off by default.

`ScoreChecks::Full` (Python: `full_assert=True`) catches most mistakes in either: it compares every
incremental score with a full recompute.

## AI-assisted contributions

They are welcome, and so are pull requests an agent wrote from start to finish. optimaru is built that way
itself: much of the engine, its tests and its docs was written with AI coding agents, and the commits say so in
their `Co-Authored-By` lines.

- Point your agent at [`AGENTS.md`](AGENTS.md): it holds this repository's rules, commands and layout.
  This page and the two example pull requests are the rest it needs.
- Every change is judged the same way, whoever wrote it: is it right, is it tested, does it follow the layout.
- You answer for what you submit. Read the diff, run the tests, and put in the description what you ran and
  what it printed. Measure a claim about speed or quality; do not estimate it.
- One constraint or one move per pull request.

## Where things are

| You want to change | Look in |
| --- | --- |
| The search itself (step loop, acceptors, built-in moves, ruin and recreate) | `core/optimaru/solver.hpp` (the step loop, `Solver::run`) and its parts: `core/optimaru/move/` (the move table, strategies with ruin and recreate, small moves, custom-move plugin points, adaptive selection), `core/optimaru/perturbation/`, `core/optimaru/accept/`; header-only engine, no domain code |
| One use case's model, constraints, moves | `optimaru/<uc>/cpp/<ns>/` (`model/`, `score/constraint/`, `move/custom/`; each header next to its source) |
| What Python sees | `optimaru/<uc>/cpp/bindings.cpp`, `_core.pyi`, `constraints.py` (with one spec class per file in `_constraints/`), `models.py` |
| Tests | `tests/<uc>/` (pytest), `tests/<uc>/cpp/` (C++), `tests/engine/` |
| Guides | `docs/use-cases/<slug>/`, `docs/extending.md` |

The README has the full [repository layout](README.md#repository-layout) and
[engine layout](README.md#engine-layout). To find a part of the search by what it
does, [`docs/how-it-solves.md`](docs/how-it-solves.md) follows one solve through the
code step by step, with the file, the settings and the way to extend each step.

To propose a move or a constraint before writing it, open an issue with the
"Move or constraint idea" template.

## Add a constraint

A constraint is one named cost component. Callers pick it, reweight it and move
it between hard, medium and soft per solve.

1. **Write the component**: `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`,
   a struct `<Subject>Cost` with `kDefaultWeight`, `kDefaultLevel` and a
   `cost(solution, unit, members)` that returns the raw cost of one unit
   (a route, an employee, a bin), computed from scratch. `0` means no violation.
   That is enough for a correct constraint: the engine re-costs only the units a
   move touched. Make it faster later, if it is worth it (`delta_cost()`, or a
   global with aggregates: steps 4 to 6 of the step-by-step guide).
2. **Add it to the default set**: include it in `constraints.hpp` and
   `emplace` it in `defaultConstraints()`. Start with `kDefaultWeight = 0.0`
   (opt-in): default solves and published scores stay as they are.
3. **Expose it to Python**: a spec class in a file of its own,
   `optimaru/<uc>/_constraints/<subject>_cost.py` (name, labels, descriptions), and in
   `optimaru/<uc>/constraints.py` its import and its default instance in `_DEFAULTS`.
4. **Test it**: a hand-calculated case in `tests/<uc>/cpp/<ns>_plugin_test.cpp`,
   and the catalog rows in `tests/<uc>/test_constraint_specs.py`.
5. **Document it**: the constraint tables in `docs/use-cases/<slug>/`.

Full steps, including on-by-default costs and global constraints:
[Adding a cost](docs/extending.md#adding-a-cost). The same steps on one worked
example per use case, with that use case's base classes, tests and measurements:
`docs/use-cases/<slug>/extending.md`.

## Add a move

Check first whether reweighting the built-in moves (`MoveMix`) does the job.
A domain move is for a step they cannot express, such as "empty the lightest
bin".

1. **Write the operator**: an `optimaru::MoveOperator<Solution>` with
   `apply()` (do one random move through `ctx.editor`) and `undo_last()`
   (revert it exactly).
2. **Register it**: `engine.add_move_operator(std::make_unique<MyMove>())` in
   the use case's `registerMoves()` in `optimaru/<uc>/cpp/<ns>/solver.cpp`. The
   use case's moves get their share of the steps (`config.custom_moves.share`),
   each an equal part of it as an entry of the step's move table (a second
   argument gives a move another weight).
3. **Expose a switch**: a `Solver::Config` field, bound in `bindings.cpp`, given
   its row in the `custom_moves` group of `FIELDS` in `optimaru/_config.py` and
   declared in `_core.pyi`, so the move can be turned off for comparison
   (`config.custom_moves.<name> = False`).
4. **Test it**: a solve with `ScoreChecks::Full`, which compares every
   incremental score with a full recompute, and evidence that the move helps
   (same seeds and budget, on and off).

Full steps, plus custom ruins and construction heuristics:
[Adding a move](docs/extending.md#adding-a-move). A move for one problem does not have to be in this
repository: [Moves of your own in C++](docs/move-libraries.md) loads it into an installed optimaru.

## Changing the engine

The engine is used by every use case, so a change there has to keep all of
them correct and as fast as before.

- Run the engine tests (`ctest`) and every use case's tests (`uv sync && uv run
  pytest -q`) before opening the PR.
- A refactor must not change what a seeded solve does: the same seed and step
  limit give the same score before and after. Say in the PR how you checked,
  and include timings for a change on the step loop or in
  `score/calculation/decomposed_objective.hpp`.
- Engine code is snake_case functions and PascalCase types, in the flat
  `optimaru::` namespace. Use-case code keeps its own style (camelCase).

## Coverage

CI's `coverage (C++)` and `coverage (Python)` jobs measure line and function coverage, and the
`coverage` job writes both as rows of one table in the run's summary (the Summary page of the
workflow run). It fails when the total falls below the floors set in `ci.yml` (`min-lines`,
`min-functions`): raise them when coverage goes up, never lower them to make a PR pass.

- **C++**: the engine tests and every use case's C++ tests (`ctest`), built with `--coverage` at
  `-O0`, counted over `core/` and `optimaru/*/cpp/` (tests, demos and benches are not counted).
  A template counts once per place in the source, covered when any of its instances ran
  (`scripts/lcov_merge_instances.py`); a template no test instantiates is not compiled and so not
  counted at all. The C++ the Python tests run through the extensions is not counted: those are
  Release builds.
- **Python**: the whole `pytest` suite with every extension built, counted over the package's
  Python (`optimaru/`; `[tool.coverage]` in `pyproject.toml`).

Locally (gcovr from PyPI; on macOS, add `--gcov-executable "xcrun llvm-cov gcov"`):

```sh
cmake -B build-cov -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=--coverage -fprofile-update=atomic -O0" -DCMAKE_EXE_LINKER_FLAGS=--coverage
cmake --build build-cov -j && ctest --test-dir build-cov
uvx gcovr --root . --filter core/ --filter optimaru/ --lcov coverage/cpp.info --txt-summary build-cov
python3 scripts/lcov_merge_instances.py coverage/cpp.info

uv sync && uv run pytest -q --cov --cov-report=lcov:coverage/python.info --cov-report=term
```

## Sanitizers

CI's `sanitizers` jobs build the engine tests and every use case's C++ tests twice, with the
address and undefined-behaviour sanitizers and with the thread sanitizer, and run them: a read
of freed memory, an out-of-range index, a signed overflow or two threads racing on one variable
fails the test that did it, where a plain build may pass by luck. Locally (one build directory
per kind; the two cannot be combined):

```sh
cmake -B build-asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOPTIMARU_SANITIZE=address,undefined
cmake --build build-asan -j && ctest --test-dir build-asan -j4

cmake -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOPTIMARU_SANITIZE=thread
cmake --build build-tsan -j && ctest --test-dir build-tsan -j4
```

`-DOPTIMARU_USE_CASES=<use case>` (or `none`) narrows either build. The tests run several times
slower than in a Release build. The Python extensions are not built with sanitizers.

## Pull requests

- Everything is in English: code, comments, docs, commit messages.
- Keep docs in step with the code in the same PR: the use case's guide, the
  `_core.pyi` stubs, its notebook in `examples/`, and `CHANGELOG.md` for
  anything a user can see.
- Do not change `version` in `pyproject.toml`; a version bump publishes a
  release.
- New source files start with the SPDX header
  (`python3 scripts/check_license_headers.py` checks it).
- Format before you push; CI's `lint` job checks all three:

  ```sh
  uv run ruff check --fix . && uv run ruff format .                 # Python
  git ls-files -z '*.cpp' '*.hpp' | xargs -0 uv run clang-format -i # C++ (.clang-format)
  ```

  Run them at the repository root, also for a benchmark project: the root
  `pyproject.toml` is the only ruff configuration. `uv sync` installs both
  tools at the versions `uv.lock` pins, and
  `pre-commit install` runs them on every commit if you use
  [pre-commit](https://pre-commit.com). Guides (`*.md`) and notebooks keep
  their hand layout: the formatter skips them.

By contributing you agree that your contribution is licensed under the
[Apache License 2.0](LICENSE).
