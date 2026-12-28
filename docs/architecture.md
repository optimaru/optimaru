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
tests/                    mirrors the package; engine/ and <use case>/cpp/ are C++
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
| `accept/` | one file per acceptance rule |
| `analysis/` | read-only questions about a solution: recommend and explain placements |
| `utils/`, `python/`, `testing/` | shared helpers, pybind11 helpers, C++ test helpers |

Everything is in the flat namespace `optimaru::`, apart from the `python`, `testing` and `detail`
helpers. Functions and members are snake_case, types PascalCase.
