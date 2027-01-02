# Scripts

Where the repository's scripts are and how to run them. They are placed by use:

| Place | What |
| --- | --- |
| `scripts/` | what a build, CI or the docs build runs (here and in the homepage repository) |
| `scripts/local/` | tools a person runs on a dev machine (CI does not call them) |

Benchmark runners are not here: each comparison is a `uv` project under `benchmarks/<slug>/`
with its own README. The commands below are written for the repository root. `tests/test_layout.py`
checks that every script under `scripts/` has a heading here, in the section of its folder, and that
every heading names a script that exists.

## CI and the docs build (`scripts/`)

### `catalog.py`: the lists of constraints and moves

Writes what follows from the constraints and moves of every use case: `_catalog.py` (spec classes, default
instances, `__all__`), the moves' switches in `_core.pyi`, a row in the guide for a constraint or move it does not
name yet, and the C++ headers `<ns>/catalog/constraints.hpp` and `moves.hpp`. `uv sync` runs it, so you rarely have to;
a wheel build and CMake write the C++ headers only. `--check` writes nothing and exits 1 when a committed file is out
of date: `wheels.yml` runs it before a release.

```bash
python3 scripts/catalog.py
python3 scripts/catalog.py --check
```

### `check_license_headers.py`: the license header of every engine header

Every file under `core/optimaru/` must start with the SPDX line and the origin notice (CI's
`lint` job). Prints the count, or lists each file without the header and exits 1.

```bash
python3 scripts/check_license_headers.py
```

### `check_sdist.py`: what the source distribution carries

Checks that an sdist holds every file a wheel build needs (build files, the package, the engine
headers, every use case's C++) and no tests. The list comes from `git ls-files`, so a file type
`MANIFEST.in` misses fails here and not at release time. CI's `package` job runs it on the sdist
it builds.

```bash
uvx --from build pyproject-build --sdist -o dist .
python3 scripts/check_sdist.py dist/optimaru-*.tar.gz
```

### `check_move_library.py`: a move library built against an installed optimaru

Compiles `examples/moves/knapsack_moves.cpp` and `tests/moves/any_solution.cpp` with this machine's compiler
(`$CXX`, or `c++`) against the headers in the installed package, and solves a small knapsack with each
(docs/move-libraries.md). The second counts what its move did, and the script fails when that is nothing.
CI's `package` job runs it on the wheel it builds, and `wheels.yml` on the release's own wheels before they
are published, with every compiler a job has.

```bash
uv run --no-project --with wheelhouse/optimaru-*.whl python scripts/check_move_library.py
```

### `lcov_merge_instances.py`: C++ functions counted once per place in the source

gcovr writes a function record for every compiled function, so a header-only template counts once
per type it was instantiated with. This script merges the records that start on the same source
line into one function, covered when any of them ran, recounts the totals and writes the paths
relative to the repository root. CI's `coverage (C++)` job runs it on gcovr's output
(docs/testing.md, "Coverage").

```bash
python3 scripts/lcov_merge_instances.py coverage/cpp.info   # rewrites the file in place
```

### `gen_docs_pages.py`, `llms_txt.py`, `mkdocs_hooks.py`: parts of the MkDocs build

Not run by hand: `mkdocs.yml` loads them on every `mkdocs build` / `mkdocs serve`.

- `gen_docs_pages.py` (a mkdocs-gen-files script) writes the API reference pages and the
  navigation (`SUMMARY.md`), and calls `llms_txt.py`.
- `llms_txt.py` holds the page list of the site (a new page under `docs/` needs a line in
  `site_pages` or `CLOSING_PAGES`) and writes `llms.txt` and `llms-full.txt` (llmstxt.org).
  `tests/scripts/test_llms_txt.py` imports it.
- `mkdocs_hooks.py` rewrites the guides' GitHub-style relative links for the site, gives every
  page its own `<title>` (its heading) and meta description (its first paragraph of prose), and
  leaves the navigation file's page out of the site, its sitemap and its search.

```bash
uv run --no-project --with-requirements docs/requirements.txt mkdocs build --strict
uv run --no-project --with-requirements docs/requirements.txt mkdocs serve
```

### `build_versioned_docs.py`: the versioned documentation site

Builds the working tree as `dev` and the newest tag of every minor since 0.4 (from `git archive`),
writes `versions.json` for the version menu, copies the newest release to `latest/` and leaves a
redirect at every old unversioned address. The pages of `dev` and of the older releases get a robots
`noindex` and lose their sitemap, so search engines index the newest release only; the
newest release's sitemap is copied to the root (`sitemap.xml`), the folder its pages sit under. It needs the release tags (`git fetch --tags`).
`docs.yml` publishes its output; the homepage repository's CI and deploy run it from an engine
checkout for `/engine-docs/`, so this path is part of that interface.

```bash
# The published build
uv run --no-project --with-requirements docs/requirements.txt \
    python scripts/build_versioned_docs.py --strict --out site --site-url https://optimaru.github.io/optimaru/

# A quick local look at dev only, two builds at a time
uv run --no-project --with-requirements docs/requirements.txt \
    python scripts/build_versioned_docs.py --no-releases --jobs 2 --out /tmp/site --site-url http://localhost:8000/
python3 -m http.server -d /tmp/site 8000
```

Options: `--out` (emptied first), `--site-url` (ending in `/`), `--no-index` (every page `noindex`
and no sitemaps, for a copy that should not be indexed; neither published copy uses it), `--strict` (for `dev`), `--jobs` (builds at a time),
`--no-releases` (`dev` only).

## Local only (`scripts/local/`)

### `publish_benchmarks.py`: benchmark results into the READMEs and the homepage

Reads what the benchmark harnesses wrote into a results directory and regenerates every README
results block (between `<!-- results:start -->` and `<!-- results:end -->`) of each data set it
has results for, and, with `--homepage`, the homepage repository's
`src/data/generated/benchmarks.json`. Every file in the directory is optional: a data set
without one keeps its text. The file names each harness writes are in the script's docstring.
`tests/scripts/test_publish_benchmarks.py` covers it (CI runs that test).

The script takes the arguments and goes through the kinds of results; what it does with each is in
the package beside it, `scripts/local/publishing/`:

- `publishing/harness_results.py`: reading the result files, and the checks before one is published;
- `publishing/comparisons.py`: the use cases compared with CP-SAT by the shared runner (`compare/`);
- `publishing/routing.py`: CVRPLIB and the VRPTW series;
- `publishing/li_lim.py`: pickup and delivery on the Li & Lim instances;
- `publishing/public_sets.py`: RCPSP, bin packing, QAPLIB and SALBP-1;
- `publishing/budgets.py`: the engine alone at several time budgets (`budgets/`);
- `publishing/tables.py`: number texts, cells, footers and README blocks that these share;
- `publishing/homepage_files.py`: the homepage's data file.

Put one machine's results in a directory; `--machine` / `--machine-ko` name that machine.
`--seconds` (default 30) and `--workers` (default 8) must equal what the harnesses ran with: a
result that records another budget or worker count is refused. `--ortools` (default `9.15`) is the
CP-SAT version written into the homepage data with `--workers`.

```bash
# Comparison and public-set results, READMEs only
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "<the same in Korean>"

# The same, and the homepage data file of a sibling checkout
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "<the same in Korean>" \
    --homepage ../homepage

# Time-budget tables (results/budgets/<set>.<seconds>s.json) need the engine they measured
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "<the same in Korean>" \
    --engine "optimaru 0.18.5" --side-by-side 10 --homepage ../homepage
```
