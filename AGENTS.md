# Agent instructions

## Language and names

- This repository is public. Write everything in English: code, comments, docs, commits, PR text, reviews. The one exception is the Korean label and description of each constraint (`label_ko`, `description_ko` in `_constraints/`), which are data for a Korean UI.
- Do not name third-party vendors or competitors, or their menus and manual terms, in code, docs, sample data or UI text. Use neutral terms and fictional names. Exceptions:
  - the OR-Tools comparisons in `benchmarks/`, and guides, docstrings and comments that refer to the CP-SAT models and their results
  - the download URL of a public benchmark archive
  - the Timefold attribution `NOTICE` requires, and the bundled runtime libraries in `THIRD-PARTY-LICENSES`
  - by the owner's wish: the "Open in Colab" links, and the Claude Code marketplace and MCP Registry entries with the text about them

## Working

- Open a PR for every change, read the claude-review comment, apply the reasonable suggestions, and merge it yourself once the latest review has nothing important left. Do not wait to ask. Releases are the owner's.
- Changing `version` in `pyproject.toml` publishes to PyPI on merge. Never change it unless the owner asks for a release.
- The draft PRs #376 (a cost) and #377 (a move) are the worked examples the docs link to: never merge or close them. When a change breaks one, merge `main` into its branch and fix it.
- Say in the PR when others have to follow:
  - optimaru.com: public API, defaults, constraint names, counts, install commands or benchmark results changed (its `check:docs` compares its data with the installed `optimaru`).
  - the Enterprise edition: a header moved, or an Enterprise constraint changed.
  - the API's server: what the package sends to the API changed (see "The optimaru API").
  - every repository of ours that pins `optimaru`: a name moved out of `_constraint.py`, `_enterprise_constraint.py`, `_scoring.py`, `_solve.py`, `_models.py` or `_api.py`. These modules are private, but our own repositories import from them (the API's server: `require_costs` and `apply_solver_parameters`) and change the import when they raise the pin.

## Build, test, format

1. Python, from the root: `uv sync && uv run pytest -q`. For one use case, `export OPTIMARU_USE_CASES=<use case>` first and keep it exported; the contract tests then skip the others. uv rebuilds when C++ under `optimaru/` or a header under `core/` changes; `uv sync --reinstall-package optimaru` forces it.
2. C++: `cmake -B build && cmake --build build -j && ctest --test-dir build`. `-DOPTIMARU_USE_CASES=<use case>` (or `none`) narrows it.
3. After a change to threads, ownership or index arithmetic in `core/`, run the C++ tests with `-DOPTIMARU_SANITIZE=address,undefined` and with `=thread` ([Sanitizers](docs/testing.md#sanitizers)).
4. Format: `uv run ruff check --fix . && uv run ruff format .` and `git ls-files -z '*.cpp' '*.hpp' | xargs -0 uv run clang-format -i`. Guides and notebooks keep their hand layout.
5. `python3 scripts/check_license_headers.py`

- The only ruff configuration is the root `pyproject.toml`. A new benchmark package whose name does not end in `_cpsat` goes into its `known-first-party` list.
- Coverage: CI fails below the `min-lines` / `min-functions` floors in `ci.yml`. Raise them when coverage goes up, never lower them to pass ([Coverage](docs/testing.md#coverage)).
- The tests never solve on the optimaru API: `tests/conftest.py` sets a key aside, and `tests/test_api.py` uses a local stand-in.
- A test's solve ends by steps: `step_limited(<package>, steps)` of `tests/_settings.py`, `config.step_limit` in C++. It ends by time only where the test is about time.
- macOS: if a native build fails to link with the default SDK, point `SDKROOT` at an older one (`ls /Library/Developer/CommandLineTools/SDKs/`), for both the cmake and the `uv sync` builds.

## Layout

`tests/test_layout.py` checks most of this section.

- The engine is header-only in `core/optimaru/`, one folder per step of a solve ([map](docs/architecture.md#engine-layout)), with no domain code. Python tests and C++ tests mirror the package in `tests/`.
- A use case is a subpackage `optimaru/<use case>/`. Its `cpp/` holds only `CMakeLists.txt`, `bindings.cpp`, `main.cpp` (the demo) and `<ns>/`, named after its C++ namespace, with each header beside its `.cpp`.
- Inside `<ns>/` files go by role, under the engine's folder names. Nothing sits loose in `score/` or `move/`:
  - `solver.hpp`, `solver.cpp`, `constraints.hpp` at the top; `model/` for the domain, demo data and travel times
  - `score/calculation/` for the checks, lookups and the full recompute; `score/constraint/` for the components
  - `move/custom/` for its moves (`add_move_operator`); `move/strategies/ruin_recreate/ruin/` for its ruins (`add_ruin_operator`)
  - `construct/` and `accept/` where it has its own
- One class per file for constraints and moves:
  - Python: `scripts/catalog.py` writes the spec class of a constraint from its header, with the English text as the Korean one too. A class with parameters or Korean texts is a module of `_constraints/` named in snake_case, helpers in `_constraints/_common.py`. `constraints.py` stays the public module: it takes the classes and their instances from `_catalog.py`, holds `get_constraints()` and `score()`, and calls `adopt_spec_classes(globals())`.
  - Nobody keeps a list of constraints or moves by hand. `scripts/catalog.py` writes `_catalog.py`, the moves of `_core.pyi` and the missing rows of a guide's tables, which are committed, and the C++ lists `<ns>/catalog/*.hpp`, which every build writes. A contributor may leave the written files out of a pull request: CI writes its own, a maintainer commits them, and a release stops when they are out of date. It takes `*_cost.hpp` and `*_cost.py` as constraints and `*_move.hpp` as moves, each named after its class; other files there are helpers. The order is that of the file names. Do not add such a list to code, tests or docs, apart from the tables of a guide.
  - A new constraint at weight 0, or a move that is off, must pass all tests without a change to an existing one.
  - An independent scorer checks the default score on random plans: `tests/<use case>/reference_*.py`, or `tests/<use case>/cpp/<ns>_reference.hpp` where there is none in Python. It never calls a component. A constraint that becomes on by default goes there too.
  - C++: one component, move or ruin per header; constraint bases in `score/constraint/common.hpp`. Exception: `pdp/move/custom/request_moves.cpp` keeps its three moves (they share a workspace on the hottest path).
- A header that moves leaves no forwarding header. The same PR updates every include and lists old → new in `CHANGELOG.md` and `docs/moved-headers.md`.
- `setup.py` builds every subpackage with a `_core.pyi` from `cpp/bindings.cpp` and every `.cpp` under `cpp/<ns>/`. A new source file needs only a line in the use case's `CMakeLists.txt`.
- A C++ bench is `benchmarks/<slug>/cpp/<ns>_quality_bench.cpp`, built through `OPTIMARU_BENCHMARKS_DIR`. It generates no data: Python writes the token file it reads. JSON samples for tests go in `tests/<use case>/fixtures/`.
- Python that several use cases need is written once, next to the subpackages: `_constraint.py`, `_enterprise_constraint.py`, `_scoring.py`, `_solve.py`, `_models.py`, `_config.py`, `_api.py`, and `mcp/`, whose tools read the use cases only through their public functions. Use them instead of copying.
- `optimaru/modeling/` is not a use case (`_engine.pyi`, not `_core.pyi`), so the use-case lists leave it out. `OPTIMARU_USE_CASES=modeling` builds it alone.

## A new use case

`tests/test_layout.py`, `tests/test_api.py`, `tests/test_moves.py`, `tests/test_mcp.py` and `tests/test_placements_contract.py` fail until all of this is there:

1. `optimaru/<use case>/` with `_core.pyi` and `cpp/`, `tests/<use case>/`, `docs/use-cases/<slug>/`, `benchmarks/<slug>/`.
2. Its name in `__all__` of `optimaru/__init__.py`, in `tests/_problems.py` and in the use-case dropdown of `.github/ISSUE_TEMPLATE/move-or-constraint.yml`. CI and the root `CMakeLists.txt` find it by its `_core.pyi`.
3. `recommend_placements` and `explain_placements` (`core/optimaru/python/placement_binding.hpp`, keyed by its ids).
4. `#include` of `<ns>/ext/moves.hpp` behind `__has_include` in its solver file (moves a build adds, below).
5. Its solution type and model header in `_MODELS` of `optimaru/moves.py` and in the tables of `docs/move-libraries.md`.
6. A decorator of `optimaru/_api.py` on `solve` and `solve_request` (`model_solve`, or `request_solve` with `compiled_solve`), and its row in the matching table of `tests/_api_server.py`.
7. A family in `_FAMILIES` of `optimaru/mcp/__init__.py`. A request whose `model_input` has no `to_core()` defines its own.

## Rules in the code

- **Random draws** in `core/` and in a use case's C++ use no `std::` distribution, `std::shuffle` or `std::sample`: their numbers differ between standard libraries. `core/optimaru/utils/random.hpp` has the helpers to use instead. Never put two draws in the arguments of one call: compilers evaluate them in different orders. C++ tests may draw as they like.
- **Solver settings** live in groups (`optimaru/_config.py`). A setting is bound under its public path, `.def_readwrite("perturbation.min_ruin_fraction", ...)`, in the use case's `bindings.cpp`, or in `core/optimaru/python/config_binding.hpp` when every use case has it. Error texts, docs and tests use the same path. Its line goes in the `_core.pyi`, or in `optimaru/_settings.pyi`, which every stub extends, when every use case has it. The C++ `Solver::Config` has flat names of its own.
- **Moves a build adds**: every use case's solver file includes `<ns>/ext/moves.hpp` behind `__has_include` (`tests/test_layout.py`). A build implements `optimaru::MoveExtension<Solution>` in that header ([docs/build-extensions.md](docs/build-extensions.md#a-builds-own-moves)). This repository has no such header.
- **Move libraries** (`optimaru/moves.py`, `core/optimaru/move/custom/move_library.hpp`, [guide](docs/move-libraries.md)):
  - A library and an extension share objects by layout, so both carry the id of the headers they were compiled against. `optimaru/_headers.py` lists them (the engine's but for `python/`, `testing/` and `ext/`, and the use case's `model/` or all of `modeling/`), and `setup.py` puts the same ones into the wheel: keep the two equal. After a change to one of those headers, rebuild the extension before `moves.build` works. A model header includes no other header.
  - A library is compiled with `OPTIMARU_CHECK_WRITES` and the extensions are not. Per-step checks on a caller's move stand behind `kChecksWrites` or `ScoreChecks::Full`, so the engine's own moves pay nothing.
  - Raise `kMoveLibraryVersion` and `_VERSION` in `moves.py` when the first fields of `MoveLibrary` or their meaning change.
  - Its settings are in `LOCAL_SETTINGS` of `optimaru/_config.py`: never in a dict or JSON of the settings, and refused on the API.
- **The modeling compiler** (`optimaru/modeling/_compiler/`, `_compiled.py`, [docs/modeling.md](docs/modeling.md)):
  - The Python function is the reference. What has no exact translation raises `Refused` with the line; what C++ cannot answer as Python would (an exception, an int past 64 bits) returns NaN, and the engine asks Python.
  - Before the solve, call nothing in Python that does more than answer (`effects.py`).
  - A change comes with a function in `tests/modeling/cost_functions/`, which `test_compiler.py` compiles and compares. CI's lowest and highest Python both count, because `sum` and the order of sets differ. The package does not import numpy.
  - Costs in C++ (`_cost_library.py`, `cost_library.hpp`) and the C signatures in `cost_function.hpp` are an interface: libraries built earlier are loaded with them.
- **Enterprise constraints** (`EnterpriseConstraint` in `optimaru/_enterprise_constraint.py`) are declared like a use case's own specs (a class per file in `_constraints/`, a ready-made instance in `_catalog.py`) and listed by `enterprise_constraints()`, but this engine never scores them: no C++ component, not in `get_constraints()` or `constraint_info()`, and a local pick raises `EnterpriseOnlyError`. Their name, parameters, level and descriptions are an interface the Enterprise edition solves.

## The optimaru API

- `optimaru/_api.py` sends the Python call as it is: the first argument and the keywords of `solve` / `solve_request`. A change to those signatures, to a request or problem model, to `Constraint` or to `SolverConfig` names changes what is sent.
- `tests/_api_server.py` reads it back as the server does: keep the two the same.
- The docs here describe the setting. How to get a key is the site's to say.

## The MCP server's listings

`tests/test_mcp_listing.py` keeps them in step.

- After each optimaru release, once it is on PyPI, open a PR for `plugins/optimaru/`:
  1. Raise the pin in its `pyproject.toml` and widen `requires-python` to the Pythons the release has wheels for.
  2. Run `uv lock --upgrade` there.
  3. Update the Python range and use-case count in its `README.md`.
  4. Raise the plugin's `version`.
- The plugin runs `server.py` with `uv run --frozen`. The directory's review wants no package launcher, no `[build-system]` or `[tool]` table, and a `README.md` of at least 40 words in each plugin folder saying what it runs, sends and fetches.
- Users get a change to a `plugin.json` only when its `version` goes up: raise it with every change there, the use-case count in its description included. It is not the package's version.
- `plugins/optimaru-cloud/` points at the hosted MCP server. When its address or credential header changes, change `plugin.json`, its `README.md`, `HOSTED` in the test and `docs/ai-assistants.md` together.
- `server.json` (MCP Registry) is published by `wheels.yml`, which writes the version in: a release does not edit it. The registry needs the `mcp-name:` line in `docs/pypi.md`. A new environment variable of the server goes into `server.json`; renaming the script or the `mcp` extra changes both files.

## Docs

- Update docs in the same PR as the code:

  | Change | Update |
  | --- | --- |
  | a use case | its guide (`README.md`, `python.md`), `_core.pyi`, docstrings, notebook, and `benchmarks/<slug>/` where they describe it |
  | its bases, calculators, tests or bench commands | `docs/use-cases/<slug>/extending.md` |
  | engine or packaging | `README.md`, `docs/pypi.md`, the page in `docs/` that describes it, `CHANGELOG.md` |
  | a new or newly derived directory | the lists in `NOTICE` |

- Before finishing, grep the docs for every name you touched and check each hit against the code. Run the README examples your change affects.
- Constraint tables (Python name, C++ component, default level and weight, flippability, rewards) must equal `<package>.constraint_info()`.
- Enterprise tables in the guides and the list in `docs/constraints.md` must equal `enterprise_constraints()`, and so must the counts in `docs/pypi.md` and `CHANGELOG.md` (`tests/test_enterprise_constraints.py`).
- Counts, CLI flags and defaults in docs must equal the code. The one rounded count is that of all constraints ("more than 300"), so that a new constraint leaves `README.md` and `docs/pypi.md` alone. Update this file too when a change makes it wrong.
- `extending.md` of a use case names the version its snippets were compiled and its figures measured on. A solver change does not oblige you to measure again, but a figure you change is measured, and the version moves with it. `tests/test_layout.py` checks the tests it names; the rest is yours to read. It says constraint, never rule.
- `docs/extending-step-by-step.md` copies code from `examples/extending/tutorial.cpp` and `docs/move-libraries.md` from `examples/moves/` (`tests/test_tutorial.py` checks). The step-by-step guide's figures are its program's `--measure` output on the version it names.
- `docs/assets/how-it-solves-light.png` and `-dark.png` are captures of the optimaru.com flowchart: capture them again when its steps change.
- `README.md` is for someone who sees optimaru for the first time: what it is, a first solve, links. Keep it under 160 lines; details go to a page in `docs/`, and nothing about building wheels or releasing goes in.
- The demo and the notebook of every use case are linked from the table in `docs/use-cases/README.md` (`https://app.optimaru.com/demos/<slug>/`).
- Site: `uv run --no-project --with-requirements docs/requirements.txt mkdocs build --strict`.
  - A new page under `docs/` needs a line in `site_pages` or `CLOSING_PAGES` of `scripts/llms_txt.py`, which the navigation and `llms.txt` are both made from (`tests/scripts/test_llms_txt.py`).
  - Docstrings and `_core.pyi` render as Markdown: put bracketed index expressions in backticks.
  - `scripts/build_versioned_docs.py` builds `main` and the newest tag of every minor since 0.4, so `docs/requirements.txt` has to stay able to build the old ones. Old tags are built as they are, except for links that name the tag and the banner (`overrides/main.html`, `overrides/partials/javascripts/outdated.html`). The homepage's workflows run it: do not move it.
- `scripts/` holds only what a build, CI or the docs build runs, `scripts/local/` what a person runs. `scripts/README.md` has a heading for each.

## Benchmarks

- Each comparison is a `uv` project (`benchmarks/<slug>/cpsat`, `benchmarks/vehicle-routing`) that installs `optimaru` from this checkout. Run its smoke tests there with `uv run pytest -q`. Keep pytest in the `dev` dependency group.
- Do not commit downloaded instances (they go to the package's ignored `.cache/`) or raw results.
- Names: package `<use case>_cpsat`, command `<slug>-compare`. A runner on a public archive is `<use case>_cpsat/public_benchmark.py`, command `<slug>-public-bench`, with its protocol and results in `cpsat/PUBLIC_BENCHMARKS.md` (bin packing: the benchmark README). The writer of a C++ bench's instances is `<use case>_cpsat/dump_instances.py`, command `<slug>-dump-instances`. School timetabling also has `school-timetabling-quickstart-compare` and `school-timetabling-partial-compare`. There is no loose `bench/` package.
- Most CP-SAT models and their parity tests live in [external-solver](https://github.com/optimaru/external-solver), which is frozen: a new default constraint gets no CP-SAT side there, and its PR says that the benchmark compares two objectives. Links to its files use the tag the projects pin (`tag` in `[tool.uv.sources]`): bump them together. These keep a model of their own here, and the projects of box sizing and container loading do not install external-solver:
  - school timetabling: `school_timetabling_cpsat/model`
  - box sizing: `box_sizing_cpsat/model.py`
  - pickup and delivery: `pickup_delivery_cpsat/model`, because external-solver is frozen at the 0.5 routing input
  - container loading: `container_loading_cpsat/model.py`. It places items freely where the engine decodes loading orders, so `container_loading_cpsat/evaluator` scores both from their positions.
