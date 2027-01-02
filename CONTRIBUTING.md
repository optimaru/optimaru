# Contributing to optimaru

Most contributions add a **constraint** or a **move** to one of the 24 use cases. Neither needs a change
to the engine. The quickest way in is to copy from a complete example:
[adding a cost](https://github.com/optimaru/optimaru/pull/376) (a constraint is a cost in the code) and
[adding a move](https://github.com/optimaru/optimaru/pull/377). Both are draft pull requests that stay
open as examples. They are for bin packing and look the same in every use case: you add files, and the
build writes the lists of constraints and moves from them.

Questions and ideas go to [Discussions](https://github.com/optimaru/optimaru/discussions), bugs to
[Issues](https://github.com/optimaru/optimaru/issues).

## Set up

You need a C++17 compiler, CMake and [uv](https://docs.astral.sh/uv/). `<uc>` is the use case you work
on, such as `vehicle_routing` or `bin_packing`.

```sh
git clone https://github.com/optimaru/optimaru && cd optimaru
export OPTIMARU_USE_CASES=<uc>           # build and test this one; unset builds all 24
uv sync
uv run pytest -q tests/<uc>

cmake -B build -DOPTIMARU_USE_CASES=<uc> && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## What goes where

| | What belongs there |
| --- | --- |
| `optimaru/<uc>/` | everything about one problem: its model, **its constraints, its moves**, its Python API. Use cases never include each other |
| `core/optimaru/` | the search engine all use cases run on. Nothing about one problem: no vehicles, shifts or bins |
| `tests/`, `docs/`, `examples/`, `benchmarks/` | the tests, guide, notebook and comparison of a use case, in the folder of its name |

- **A helper two use cases need** may already be in `core/optimaru/score/constraint/`. If not, one that
  knows nothing about either problem can go there.
- **Something only your problem needs** does not have to be here. A [move library](docs/move-libraries.md)
  loads your move into an installed optimaru, and [`optimaru.modeling`](docs/modeling.md) solves a
  problem you write in Python.

[Where things are](docs/architecture.md) has the full map.

## Add a constraint or a move

1. Learn the contracts on a small program: [Extending, step by step](docs/extending-step-by-step.md).
2. Follow the steps for your change: [a cost](docs/adding-a-cost.md) or
   [a move](docs/adding-a-move.md). Every use case also has a worked example in its own files,
   `docs/use-cases/<slug>/extending.md`.
3. Test it, and document it in the use case's guide.

A cost:

- returns the **raw** cost of one unit: positive for a violation, `0` for none. The engine applies the
  weight and the level.
- reads the problem's facts and the members it is given, not fields computed from the plan.
- is a whole number if it is hard.
- starts **opt-in** (`kDefaultWeight = 0.0`), so that no existing result changes.

A move:

- draws random numbers only from the `rng` it is given, through `optimaru/utils/random.hpp`, and
  never makes two draws in the arguments of one call: compilers evaluate them in different orders.
- leaves pinned entities alone, and leaves nothing out that was in the plan.
- changes the solution only through `propose()` or `ctx.editor`, and undoes itself exactly.
- comes with a comparison on and off, with the same seeds and time. If the default search does as well
  without it, leave it off by default.

Solve once with `ScoreChecks::Full` (Python: `full_assert=True`). It compares every incremental score
with a full recompute and catches most mistakes in either.

## Changing the engine

A change in `core/` affects every use case, so talk it through in
[Discussions](https://github.com/optimaru/optimaru/discussions) first.

- Run all tests: `ctest`, and `uv sync && uv run pytest -q` without `OPTIMARU_USE_CASES`.
- A refactor must not change a seeded solve: the same seed and step limit give the same score. Say in
  the pull request how you checked, and give timings for a change on the step loop or in
  `score/calculation/decomposed_objective.hpp`.
- Functions are snake_case and types PascalCase, in the namespace `optimaru::`. Use-case code is
  camelCase.

## AI-assisted contributions

They are welcome, including pull requests an agent wrote from start to finish. Much of optimaru was
written that way.

- Point your agent at [`AGENTS.md`](AGENTS.md), which has the rules, commands and layout.
- You answer for what you submit: read the diff, run the tests, and say what you ran and what it printed.
  Measure a claim about speed or quality; do not estimate it.

## Pull requests

- One constraint or one move per pull request, in English. It is two files: the C++ header and a test. `uv sync`
  changes a few more (`_catalog.py`, `_core.pyi`, the guide); you may leave those out. A maintainer adds them, with
  the line in `CHANGELOG.md`.
- For any other change, update the docs in the same pull request: the guide, the `_core.pyi` stubs, the
  notebook, and `CHANGELOG.md` for anything a user can see.
- Leave `version` in `pyproject.toml` alone.
- New files in `core/` start with the two header lines `scripts/check_license_headers.py` asks for.
- Format from the repository root (`pre-commit install` does it on every commit):

  ```sh
  uv run ruff check --fix . && uv run ruff format .
  git ls-files -z '*.cpp' '*.hpp' | xargs -0 uv run clang-format -i
  python3 scripts/check_license_headers.py
  ```

CI also measures coverage and runs the C++ tests with sanitizers:
[Testing](docs/testing.md) has the commands.

By contributing you agree that your contribution is licensed under the [Apache License 2.0](LICENSE).
