# Where things are

A map of the repository, for anyone reading or changing the code.

## Repository layout

```
core/optimaru/            the engine: header-only C++, no dependencies, no domain code
optimaru/                 the Python package
├── _*.py, moves.py       what the use cases share, the API client, move libraries
├── modeling/             a problem of your own in Python
├── mcp/                  the MCP server for AI assistants (pip install "optimaru[mcp]")
└── <use case>/           24 subpackages, e.g. vehicle_routing/
    ├── __init__.py, models.py, constraints.py, _constraints/   the Python API
    ├── _core.pyi         stubs of the extension
    └── cpp/              bindings.cpp, main.cpp (the demo) and <ns>/: model/, score/, move/
tests/                    mirrors the package and scripts/; engine/ and <use case>/cpp/ are C++
docs/                     the documentation site, one guide per use case in use-cases/<slug>/
examples/                 one notebook per use case; extending/ and moves/ for C++
benchmarks/<slug>/        the same problems against OR-Tools; competing solvers live only here
benchmarks/cpsat-common/  the comparison runner they share
CONTRIBUTING.md           how to contribute
setup.py, CMakeLists.txt  the wheel's extensions; the C++ build
```

## Engine layout

`core/optimaru/` has one folder per step of a solve. [How a solve runs, in the code](how-it-solves.md)
follows a solve through them.

| Path | What it holds |
| --- | --- |
| `solver.hpp`, `settings.hpp`, `solver_config.hpp` | `Solver` (construction, the step loop, parallel starts) and its settings |
| `construct/` | construction heuristics, and the portfolio that tries several |
| `solution/` | `SolutionTraits`, the editor every write goes through, snapshots, nearest neighbours |
| `stop/` | one file per stop criterion |
| `perturbation/` | when the search has stalled, and the kick it then gets |
| `move/` | `move_table.hpp` (the one draw per step), `small/`, `strategies/` with `ruin_recreate/`, and `custom/`, the plugin points for your own moves |
| `select/` | which ruin and repair to draw next, learned from how they did |
| `score/` | `Score` and its levels; `calculation/` (the incremental objective); `constraint/` (constraint bases, shaping, assembly, and helpers such as `UnitLoads` and `OccupancyGrid`) |
| `accept/` | one file per acceptance rule, and the adaptive price of a hard point |
| `analysis/` | read-only questions about a solution: recommend and explain placements |
| `utils/`, `python/`, `testing/` | shared helpers, pybind11 helpers, C++ test helpers |

Everything is in the flat namespace `optimaru::`, apart from the `python`, `testing` and `detail`
helpers. Functions and members are snake_case, types PascalCase.

## Layout of a use case

```
optimaru/<use case>/
├── __init__.py, models.py,          the Python API: solve, pydantic models,
│   constraints.py, _core.pyi        constraint specs, extension stubs
├── _constraints/                    the spec classes constraints.py lists, one per file
└── cpp/
    ├── bindings.cpp                 pybind11 module optimaru.<use case>._core
    ├── CMakeLists.txt               core library, demo and C++ tests
    ├── main.cpp                     the demo
    └── <ns>/                        the core library: each header with its source
        ├── solver.hpp, solver.cpp   domain Solver: Config -> engine wiring
        ├── constraints.hpp          default constraint assembly
        ├── model/domain.hpp         problem facts, decision variable, SolutionTraits
        ├── score/calculation/       the full (reference) score
        ├── score/constraint/        one component per constraint
        └── construct/, move/, accept/   where the use case has its own
tests/<use case>/                    test_*.py, and cpp/ with the C++ tests
docs/use-cases/<slug>/               its guide
```

The Python they share:

| File | What it holds |
| --- | --- |
| [`optimaru/_constraint.py`](../optimaru/_constraint.py) | the base class of the constraint specs, and what `constraints=` accepts |
| [`optimaru/_enterprise_constraint.py`](../optimaru/_enterprise_constraint.py) | the base class of the Enterprise constraints, and the error a local solve raises for one |
| [`optimaru/_scoring.py`](../optimaru/_scoring.py) | a score in plain Python, from raw costs |
| [`optimaru/_models.py`](../optimaru/_models.py) | the model base, the request fields, the checks of `with_initial_solution` |
| [`optimaru/_solve.py`](../optimaru/_solve.py) | the keyword overrides on a copy of the config, the solve of a problem model, and the solver call |
| [`optimaru/_config.py`](../optimaru/_config.py) | the solver settings in groups |
| [`optimaru/_settings.pyi`](../optimaru/_settings.pyi) | what every `_core.pyi` declares alike: the settings all use cases have, and `ConstraintInfo` |
| [`optimaru/_placements.py`](../optimaru/_placements.py) | `recommend_placements` and `explain_placements` |
| [`optimaru/_routing.py`](../optimaru/_routing.py) | depots and travel profiles, for vehicle routing and pickup-delivery |
| [`optimaru/moves.py`](../optimaru/moves.py) | move libraries: your own C++ moves for an installed optimaru |
| [`optimaru/_native.py`](../optimaru/_native.py) | compiles a C++ source file and loads it, for `moves.py` and `modeling` |
| [`optimaru/_headers.py`](../optimaru/_headers.py) | the headers a move library is compiled against, and their id |
| [`optimaru/_api.py`](../optimaru/_api.py) | where a solve runs: a decorator per case (`model_solve`, `request_solve`, `compiled_solve`). `tests/test_api.py` fails until a new use case has its own |

Seven use cases also have a reference scorer in plain Python, `tests/<use case>/reference_<use case>.py`, that the C++ costs are tested against: assembly line balancing, bin packing, container loading, knapsack, max-cut, quadratic assignment and semiconductor scheduling. Comparisons with other solvers are in [`benchmarks/`](../benchmarks), never in the package.

Build and test one use case, from the repository root:

```sh
cmake -B build -DOPTIMARU_USE_CASES=<use case> && cmake --build build -j
ctest --test-dir build

OPTIMARU_USE_CASES=<use case> uv sync      # builds only that extension, in place
uv run pytest -q tests/<use case>
```

## How the extensions are built

[`setup.py`](../setup.py) builds one extension per use case, `optimaru.<use case>._core`, from `optimaru/<use case>/cpp/bindings.cpp` and every `.cpp` under `cpp/<ns>/`. [The modeling layer](modeling.md) is one more, `optimaru.modeling._engine`.

- `uv sync` installs the package in editable mode and builds the extensions in place.
- `OPTIMARU_USE_CASES` (comma-separated, `modeling` included) limits the build.
- uv rebuilds when a `.cpp` or `.hpp` under `optimaru/`, a header under `core/`, `optimaru/_headers.py`, `setup.py`, `pyproject.toml` or `OPTIMARU_USE_CASES` changes. `uv sync --reinstall-package optimaru` forces it.
