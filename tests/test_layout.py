"""Every list of use cases agrees with the subpackages.

A use case is a subpackage optimaru/<use case>/ with a _core.pyi stub (setup.py
builds exactly those). CI reads that list off the repository; the lists that are
still written by hand are checked here, so a new use case cannot be left out of
one of them.
"""

from __future__ import annotations

import ast
import re
import subprocess
import tomllib
from pathlib import Path

import pytest

import optimaru
from optimaru import _config

ROOT = Path(__file__).resolve().parent.parent
USE_CASES = {path.parent.name for path in (ROOT / "optimaru").glob("*/_core.pyi")}


def test_every_subpackage_is_a_use_case():
    assert len(USE_CASES) == 24
    assert all((ROOT / "optimaru" / name / "cpp" / "CMakeLists.txt").is_file() for name in USE_CASES)
    assert all((ROOT / "tests" / name).is_dir() for name in USE_CASES)


def test_cpp_draws_are_portable():
    """A seeded solve gives the same result on Linux (libstdc++) and macOS (libc++). The std::
    distributions and std::shuffle are implementation-defined, so the engine and the use cases
    draw through optimaru/utils/random.hpp (random_index, random_int, random_unit, random_real,
    random_bool, random_normal, random_shuffle) instead. The C++ tests may draw their own
    random cases however they like: they check properties, not seeded results."""
    tracked = subprocess.run(["git", "ls-files", "core", "optimaru"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    banned = re.compile(r"std::(\w+_distribution|shuffle|sample|generate_canonical)\b")
    hits = []
    for path in tracked.stdout.splitlines():
        if not path.endswith((".cpp", ".hpp")) or path == "core/optimaru/utils/random.hpp":
            continue
        for number, line in enumerate((ROOT / path).read_text().splitlines(), 1):
            code = line.split("//", 1)[0]
            if banned.search(code):
                hits.append(f"{path}:{number}")
    assert not hits, f"draw through optimaru/utils/random.hpp instead: {hits}"
    # Two draws in one call's arguments come in the compiler's order. A rough check, line by
    # line: two draws on one line of code, which is how such a call usually looks.
    draw = re.compile(r"\brandom_\w+\(|\.next_\w+\(|\brng\(\)")
    doubled = []
    for path in tracked.stdout.splitlines():
        if not path.endswith((".cpp", ".hpp")) or path == "core/optimaru/utils/random.hpp":
            continue
        for number, line in enumerate((ROOT / path).read_text().splitlines(), 1):
            if len(draw.findall(line.split("//", 1)[0])) >= 2:
                doubled.append(f"{path}:{number}")
    assert not doubled, f"two draws on one line: draw them in two statements: {doubled}"


def test_the_readme_stays_short():
    """It is for someone new to optimaru; details go to a page under docs/ (AGENTS.md)."""
    assert len((ROOT / "README.md").read_text(encoding="utf-8").splitlines()) < 160


def test_the_engine_top_level_holds_the_solver_and_folders():
    """core/optimaru/ keeps the solver, its settings and its config at the top; everything
    else is in a folder per step of a solve (construct/, solution/, stop/, perturbation/, move/,
    score/, accept/) or beside the loop (select/, analysis/, python/, utils/, testing/), as
    docs/architecture.md shows. A folder is added or moved here on purpose only."""
    tracked = subprocess.run(["git", "ls-files", "core/optimaru"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    top = {path.split("/")[2] for path in tracked.stdout.splitlines() if path.count("/") == 2}
    assert top == {"solver.hpp", "settings.hpp", "solver_config.hpp"}, top
    folders = {path.split("/")[2] for path in tracked.stdout.splitlines() if path.count("/") > 2}
    steps = {"construct", "solution", "stop", "perturbation", "move", "score", "accept"}
    beside = {"select", "analysis", "python", "utils", "testing"}
    assert folders == steps | beside, folders


def test_a_use_case_keeps_only_its_sources_under_cpp():
    """What the extension and the core library build from. The C++ tests are in
    tests/<use case>/cpp/ and a C++ bench is in benchmarks/<slug>/cpp/. All four entries are
    required: setup.py compiles cpp/bindings.cpp and every .cpp of the one directory there,
    cpp/<ns>/ (headers and sources side by side, included as "<ns>/..."); main.cpp is the demo.

    Inside cpp/<ns>/ every use case files by role, under the folder names the engine uses in
    core/optimaru/: the entry points (solver, constraints.hpp) at the top, model/ (the
    domain and its data: the use case's own folder, read by the engine through
    SolutionTraits in its solution/), score/calculation/ (the monolithic calculators and what
    only they read) and score/constraint/ (one component per file), and, where the use case
    has its own, construct/, move/custom/ (its moves, registered with add_move_operator),
    move/strategies/ruin_recreate/ruin/ (its ruins, registered with add_ruin_operator) and
    accept/. No file sits loose in score/ or move/."""
    tracked = subprocess.run(["git", "ls-files", "optimaru"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    entries = {name: set() for name in USE_CASES}
    trees = {name: set() for name in USE_CASES}
    for path in tracked.stdout.splitlines():
        parts = path.split("/")
        if len(parts) > 3 and parts[1] in USE_CASES and parts[2] == "cpp":
            entries[parts[1]].add(parts[3])
            if len(parts) > 4:
                trees[parts[1]].add("/".join(parts[4:]))
    top_level = {"solver.hpp", "solver.cpp", "constraints.hpp"}
    # School timetabling has a second entry point next to solver: the canonical model's own
    # solver and constraint assembly.
    canonical = {"canonical_solver.hpp", "canonical_solver.cpp", "canonical_constraints.hpp"}
    roles = {"model", "score", "construct", "move", "accept"}
    # Each role folder's allowed subfolder paths (a prefix of every file under it).
    nested = {
        "score": ("score/calculation/", "score/constraint/"),
        "move": ("move/custom/", "move/strategies/ruin_recreate/ruin/"),
    }
    for name in sorted(USE_CASES):
        extra = entries[name] - {"CMakeLists.txt", "bindings.cpp", "main.cpp"}
        assert len(extra) == 1, (name, extra)
        (namespace,) = extra
        assert entries[name] == {"CMakeLists.txt", "bindings.cpp", "main.cpp", namespace}, name
        files = {path for path in trees[name] if "/" not in path}
        folders = {path.split("/")[0] for path in trees[name] if "/" in path}
        assert {"solver.hpp", "solver.cpp"} <= files, name
        assert files <= top_level | (canonical if name == "school_timetabling" else set()), (name, files)
        assert {"model", "score"} <= folders <= roles, (name, folders)
        misplaced = sorted(
            path
            for path in trees[name]
            if path.split("/")[0] in nested and not path.startswith(nested[path.split("/")[0]])
        )
        assert not misplaced, (name, misplaced)
        assert any(path.startswith("score/calculation/") for path in trees[name]), name
        assert any(path.startswith("score/constraint/") for path in trees[name]), name
        assert "model/domain.hpp" in trees[name], name
        # setup.py compiles every .cpp of the tree; the core libraries of CMakeLists.txt list
        # them by hand. They are the same files.
        cmake = (ROOT / "optimaru" / name / "cpp" / "CMakeLists.txt").read_text()
        libraries = re.findall(r"add_library\(\w+([^)]*)\)", cmake)
        listed = {token for block in libraries for token in block.split() if token.endswith(".cpp")}
        compiled = {f"{namespace}/{path}" for path in trees[name] if path.endswith(".cpp")}
        assert listed == compiled, name


def test_the_package_lists_every_use_case():
    assert set(optimaru.__all__) == USE_CASES


def test_the_contract_tests_solve_every_use_case():
    """tests/test_solve_contract.py solves one small problem per use case."""
    from ._problems import SMALL_PROBLEMS

    assert set(SMALL_PROBLEMS) == USE_CASES


def test_cmake_builds_every_use_case():
    text = (ROOT / "CMakeLists.txt").read_text()
    block = re.search(r"set\(OPTIMARU_ALL_USE_CASES\s+([^)]*)\)", text)
    assert block, "CMakeLists.txt: no OPTIMARU_ALL_USE_CASES"
    assert set(block.group(1).split()) == USE_CASES


def test_the_idea_issue_template_offers_every_use_case():
    text = (ROOT / ".github" / "ISSUE_TEMPLATE" / "move-or-constraint.yml").read_text()
    block = re.search(r"id: use-case\n.*?options:\n(.*?)\n    validations:", text, re.S)
    assert block, "move-or-constraint.yml: no use-case dropdown"
    options = {m.group(1) for m in re.finditer(r"^\s*- (\S+)$", block.group(1), re.M)}
    options -= {"several", "the engine"}
    assert options == USE_CASES, f"move-or-constraint.yml: differs in {sorted(options ^ USE_CASES)}"


def test_the_solver_marks_every_step_of_how_it_solves():
    """docs/how-it-solves.md numbers the steps of Solver::run; the loop marks each with a
    "How it solves, <n>" comment (a range like 6-8 counts for each), in the doc's order, so
    neither can drop or move one without the other."""
    steps = [int(n) for n in re.findall(r"^### (\d+)\. ", (ROOT / "docs" / "how-it-solves.md").read_text(), re.M)]
    assert steps == list(range(1, len(steps) + 1)), f"how-it-solves.md numbers its steps {steps}"
    marked = []
    for first, last in re.findall(
        r"How it solves, (\d+)(?:-(\d+))?", (ROOT / "core" / "optimaru" / "solver.hpp").read_text()
    ):
        marked += range(int(first), int(last or first) + 1)
    assert marked == steps, f"solver.hpp marks the steps {marked} in this order, the doc has {steps}"


def test_ci_reads_the_use_cases_off_the_repository():
    """ci.yml lists no use case by hand: its `use-cases` job globs the same stubs as USE_CASES
    above, and the three matrices take their lists from that job."""
    text = (ROOT / ".github" / "workflows" / "ci.yml").read_text()
    assert "for stub in optimaru/*/_core.pyi" in text
    assert text.count("fromJSON(needs.use-cases.outputs.names)") == 2
    assert text.count("fromJSON(needs.use-cases.outputs.benchmarks)") == 1
    # The one use case the CP-SAT matrix leaves out, as test_every_cpsat_benchmark_is_a_project does.
    assert 'select(. != "vehicle-routing")' in text
    assert not any(re.search(rf"^\s+- {name}$", text, re.M) for name in USE_CASES)


def test_every_cpsat_benchmark_is_a_project():
    """What the `benchmark-cpsat` matrix runs for each use case but vehicle routing (which has
    the OR-Tools Routing comparison in benchmarks/vehicle-routing itself)."""
    for name in USE_CASES - {"vehicle_routing"}:
        slug = name.replace("_", "-")
        project = ROOT / "benchmarks" / slug / "cpsat" / "pyproject.toml"
        assert project.is_file() or (ROOT / "benchmarks" / slug / "pyproject.toml").is_file(), slug


def test_every_benchmark_project_is_packaged_and_pins_one_external_solver():
    """uv installs a project, and so its `[project.scripts]` and its package for `uv run pytest`,
    only when it has a `[build-system]` table: without one `uv run <slug>-compare` cannot spawn,
    and CI does not notice, because it runs `python -m` from the project directory. The CP-SAT
    library is pinned by tag in every project that uses it (every use case but vehicle routing,
    compared with OR-Tools Routing, and school timetabling, box sizing and container loading,
    which keep their models here): one tag, moved in all of them, and the links into the library follow it. pytest is in the `dev`
    dependency group, which a plain `uv sync` installs (an extra or another group is not)."""
    slugs = {name.replace("_", "-") for name in USE_CASES}
    projects = {slug: ROOT / "benchmarks" / slug / "cpsat" / "pyproject.toml" for slug in slugs - {"vehicle-routing"}}
    projects["vehicle-routing"] = ROOT / "benchmarks" / "vehicle-routing" / "pyproject.toml"
    projects["cpsat-common"] = ROOT / "benchmarks" / "cpsat-common" / "pyproject.toml"
    tags = {}
    for slug, project in sorted(projects.items()):
        data = tomllib.loads(project.read_text())
        assert "build-system" in data, f"{slug}: uv will not install the package or its [project.scripts]"
        groups = data.get("dependency-groups", {})
        assert set(groups) == {"dev"}, f"{slug}: one dependency group, dev, which a plain uv sync installs"
        assert any(entry.startswith("pytest") for entry in groups["dev"]), f"{slug}: no pytest in the dev group"
        assert "optional-dependencies" not in data["project"], f"{slug}: test tools go in [dependency-groups]"
        source = data.get("tool", {}).get("uv", {}).get("sources", {}).get("external-solver")
        if source is not None:
            assert set(source) == {"git", "tag"}, f"{slug}: external-solver is pinned by tag, not {source}"
            tags[slug] = source["tag"]
    assert set(tags) == slugs - {"vehicle-routing", "school-timetabling", "box-sizing", "container-loading"}
    assert len(set(tags.values())) == 1, f"the benchmark projects pin different external-solver tags: {tags}"
    (tag,) = set(tags.values())
    tracked = subprocess.run(["git", "ls-files", "*.md"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    stale = {}
    for name in tracked.stdout.split():
        found = set(re.findall(r"optimaru/external-solver/blob/(v[\w.]+)/", (ROOT / name).read_text()))
        if found - {tag}:
            stale[name] = sorted(found - {tag})
    assert not stale, f"links into external-solver that are not on {tag}: {stale}"


def test_a_comparison_runner_is_named_after_its_use_case():
    """`benchmarks/<slug>/cpsat/<use case>_cpsat/benchmark.py`, run as `uv run <slug>-compare`;
    no loose scripts beside the project (school timetabling's tracks are a package too)."""
    runners = sorted((ROOT / "benchmarks").glob("*/cpsat/*/benchmark.py"))
    assert runners
    for runner in runners:
        project = runner.parents[1]
        slug = project.parent.name
        assert runner.parent.name == f"{slug.replace('-', '_')}_cpsat", runner
        scripts = tomllib.loads((project / "pyproject.toml").read_text())["project"].get("scripts", {})
        entry = f"{runner.parent.name}.benchmark:main"
        assert scripts.get(f"{slug}-compare") == entry, f"{slug}: no `{slug}-compare = {entry!r}`"
    assert (
        ROOT / "benchmarks" / "school-timetabling" / "cpsat" / "school_timetabling_cpsat" / "benchmark.py"
    ) in runners
    loose = sorted(path.name for path in (ROOT / "benchmarks" / "school-timetabling").glob("*.py"))
    assert not loose, f"school timetabling's scripts belong in school_timetabling_cpsat: {loose}"
    assert not (ROOT / "benchmarks" / "school-timetabling" / "pyproject.toml").exists()


def test_a_cpp_bench_generates_no_data():
    """Benchmark instances are built in Python (the comparison's `benchmark.py`, school
    timetabling's `gen_quickstart.py`) and written to a token file the C++ bench reads: by
    `benchmarks/<slug>/dump_instances.py`, or by the generator itself. A bench that drew or
    assembled its own instances would solve other problems than the comparison does, and
    `std::shuffle` and the `std::` distributions give another instance per standard library."""
    benches = sorted((ROOT / "benchmarks").glob("*/cpp/*_quality_bench.cpp"))
    assert len(benches) == 4
    for bench in benches:
        text = bench.read_text()
        for banned in ("<random>", "utils/random.hpp", "demo_data.hpp"):
            assert banned not in text, f"{bench.relative_to(ROOT)} includes {banned}: generate the data in Python"
        assert "std::ifstream" in text, bench
        slug = bench.parents[1].name
        package = ROOT / "benchmarks" / slug / "cpsat" / f"{slug.replace('-', '_')}_cpsat"
        writers = [ROOT / "benchmarks" / slug / "dump_instances.py", package / "gen_quickstart.py"]
        naming = [path for path in writers if path.is_file() and bench.name in path.read_text()]
        assert naming, f"no Python writer names {bench.name}"


def test_a_public_benchmark_runner_is_a_module_of_its_comparison_package():
    """A runner on a public instance archive is `<use case>_cpsat/public_benchmark.py`, run as
    `uv run <slug>-public-bench` from `benchmarks/<slug>/cpsat`; no loose `bench/` package
    beside the project (vehicle-routing's `bench/` is its ignored output directory)."""
    # Tracked files only: a checkout that ran the old runners still has an ignored
    # `benchmarks/<slug>/bench/.cache/`, and vehicle-routing's `bench/` is ignored output.
    tracked = subprocess.run(["git", "ls-files", "benchmarks"], cwd=ROOT, capture_output=True, text=True)
    parts = [path.split("/") for path in tracked.stdout.splitlines()]
    loose = sorted({"/".join(path[:3]) for path in parts if len(path) > 3 and path[2] == "bench"})
    assert not loose, f"move these into their comparison package: {loose}"
    runners = sorted((ROOT / "benchmarks").glob("*/cpsat/*/public_benchmark.py"))
    assert runners
    for runner in runners:
        project = runner.parents[1]
        slug = project.parent.name
        scripts = tomllib.loads((project / "pyproject.toml").read_text())["project"].get("scripts", {})
        entry = f"{runner.parent.name}.public_benchmark:main"
        assert scripts.get(f"{slug}-public-bench") == entry, f"{slug}: no `{slug}-public-bench = {entry!r}`"


def test_every_use_case_has_a_guide_and_a_benchmark():
    for name in USE_CASES:
        slug = name.replace("_", "-")
        assert (ROOT / "docs" / "use-cases" / slug / "README.md").is_file(), slug
        assert (ROOT / "docs" / "use-cases" / slug / "extending.md").is_file(), slug
        assert (ROOT / "benchmarks" / slug).is_dir(), slug


DEMO_FUNCTION = "generate_demo_data"

# The names the demo functions had before 0.5.1. Each stays an alias of `generate_demo_data` in
# the modules that had it (tests/test_demo_data_names.py checks they are the same object). An alias
# that is removed leaves this table too.
FORMER_DEMO_NAMES = {
    "meeting_scheduling": "demo_data",
    "order_picking": "build_demo_data",
    "tournament_scheduling": "demo_data",
}

_DEMO_LIKE = re.compile(r"^(?!_)[a-z0-9_]*(demo|sample|example)[a-z0-9_]*$")


def _python_names(path: Path) -> tuple[dict[str, str | None], list[str] | None]:
    """The public top-level names a module or stub defines or imports, each with the name it is an
    alias of (`old = new`) or None, and its `__all__` (None when it has none)."""
    names: dict[str, str | None] = {}
    listed = None
    for node in ast.parse(path.read_text()).body:
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            names[node.name] = None
        elif isinstance(node, ast.ImportFrom):
            names.update((alias.asname or alias.name, None) for alias in node.names)
        elif isinstance(node, (ast.Assign, ast.AnnAssign)):
            targets = node.targets if isinstance(node, ast.Assign) else [node.target]
            if len(targets) != 1 or not isinstance(targets[0], ast.Name):
                continue
            if targets[0].id == "__all__":
                listed = [element.value for element in node.value.elts]
            else:
                names[targets[0].id] = node.value.id if isinstance(node.value, ast.Name) else None
    return names, listed


def _binding_names(path: Path) -> dict[str, str | None]:
    """The functions a bindings.cpp registers (`m.def("name"`) and its aliases
    (`m.attr("old") = m.attr("new")`)."""
    text = path.read_text()
    names: dict[str, str | None] = dict.fromkeys(re.findall(r'm\.def\(\s*"(\w+)"', text))
    names.update(re.findall(r'm\.attr\("(\w+)"\)\s*=\s*m\.attr\("(\w+)"\)', text))
    return names


def test_a_demo_instance_is_offered_as_generate_demo_data():
    """Every public function of a use case that builds its demo (or sample, or example) instance
    is called `generate_demo_data`, in the package, its `demo`, `models` and `_core` modules and in
    what the bindings register. The one other name allowed is the use case's name before 0.5.1, as
    a plain alias of `generate_demo_data` next to it, left out of `__all__`. Read off the source, so
    it needs no compiled extension."""
    offering = set()
    for name in sorted(USE_CASES):
        package = ROOT / "optimaru" / name
        former = FORMER_DEMO_NAMES.get(name)
        modules = {
            path.name: _python_names(path)
            for path in (package / file for file in ("__init__.py", "demo.py", "models.py", "_core.pyi"))
            if path.is_file()
        }
        modules["cpp/bindings.cpp"] = (_binding_names(package / "cpp" / "bindings.cpp"), None)
        for module, (names, listed) in modules.items():
            demo_names = {n for n in names if _DEMO_LIKE.match(n)}
            if DEMO_FUNCTION in demo_names:
                offering.add(name)
            strays = demo_names - {DEMO_FUNCTION, former}
            assert not strays, (
                f"{name}/{module}: {sorted(strays)} looks like the function that builds a demo instance, which is "
                f"called {DEMO_FUNCTION} in every use case. Rename it; if it is something else (a helper that only "
                f"has demo, sample or example in its name), narrow _DEMO_LIKE instead."
            )
            if former in demo_names:
                assert DEMO_FUNCTION in names, f"{name}/{module}: {former} without {DEMO_FUNCTION}"
                assert names[former] in (None, DEMO_FUNCTION), f"{name}/{module}: {former} = {names[former]}"
                if names[former] is None:  # imported: it must be imported next to the new name
                    assert module == "__init__.py", f"{name}/{module}: {former} is not an alias of {DEMO_FUNCTION}"
            if listed is not None:
                assert former not in listed, f"{name}/{module}: __all__ lists the former name {former}"
                if DEMO_FUNCTION in names:
                    assert DEMO_FUNCTION in listed, f"{name}/{module}: __all__ does not list {DEMO_FUNCTION}"
    assert set(FORMER_DEMO_NAMES) <= offering, f"aliases without a demo function: {set(FORMER_DEMO_NAMES) - offering}"


_NUMBER_WORDS = (
    "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen "
    "seventeen eighteen nineteen twenty"
).split()
_TENS = {"twenty": 20, "thirty": 30, "forty": 40, "fifty": 50}


def _number(text: str) -> int | None:
    """`12`, `twelve` or `twenty-one` as a number."""
    text = text.lower()
    if text.isdigit():
        return int(text)
    if text in _NUMBER_WORDS:
        return _NUMBER_WORDS.index(text)
    tens, _, ones = text.partition("-")
    if tens in _TENS and (not ones or ones in _NUMBER_WORDS[1:10]):
        return _TENS[tens] + (_NUMBER_WORDS.index(ones) if ones else 0)
    return None


def _extending_guide(name: str) -> str:
    return (ROOT / "docs" / "use-cases" / name.replace("_", "-") / "extending.md").read_text()


def test_a_guide_states_the_number_of_constraints_its_use_case_has():
    """The first paragraph of docs/use-cases/<slug>/extending.md says "the model and its N
    constraints". N is what the specs module lists: `_DEFAULTS`, or employee scheduling's
    `SPEC_CLASSES`, which also holds the ones that are off by default. Read off the source, so
    it needs no compiled extension; a constraint added without the guide fails here."""
    for name in sorted(USE_CASES):
        opening = " ".join(" ".join(_extending_guide(name).split("\n")[:12]).split())
        stated = re.search(r"the model and its ([\w-]+) constraints are in", opening)
        assert stated, f"{name}: the guide's first paragraph does not say how many constraints the use case has"
        catalog = "SPEC_CLASSES" if name == "employee_scheduling" else "_DEFAULTS"
        listed = None
        for node in ast.parse((ROOT / "optimaru" / name / "constraints.py").read_text()).body:
            target = node.targets[0] if isinstance(node, ast.Assign) else getattr(node, "target", None)
            if getattr(target, "id", None) == catalog and isinstance(node.value, (ast.Tuple, ast.List)):
                listed = len(node.value.elts)
        assert listed is not None, f"{name}: no {catalog} tuple in constraints.py"
        assert _number(stated.group(1)) == listed, f"{name}: the guide says {stated.group(1)}, {catalog} lists {listed}"


def test_each_constraint_spec_class_has_a_file_of_its_own():
    """One spec class per file: `optimaru/<use case>/_constraints/<snake_case>.py` defines the one
    public class of that name, `_common.py` holds what several share (no public class), and
    `constraints.py` defines no class but imports each from its file. A new constraint is a new
    file and a line in `constraints.py`."""
    for name in sorted(USE_CASES):
        package = ROOT / "optimaru" / name / "_constraints"
        assert (package / "__init__.py").is_file(), name
        public = ast.parse((ROOT / "optimaru" / name / "constraints.py").read_text()).body
        assert not [node.name for node in public if isinstance(node, ast.ClassDef)], name
        imported = {
            alias.name: node.module
            for node in public
            if isinstance(node, ast.ImportFrom) and node.level == 1 and (node.module or "").startswith("_constraints.")
            for alias in node.names
        }
        modules = sorted(path for path in package.glob("*.py") if path.name != "__init__.py")
        assert modules, name
        for path in modules:
            classes = [node.name for node in ast.parse(path.read_text()).body if isinstance(node, ast.ClassDef)]
            if path.stem == "_common":
                assert all(cls.startswith("_") for cls in classes), (name, classes)
                continue
            assert len(classes) == 1, (name, path.name, classes)
            (cls,) = classes
            snake = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", cls)).lower()
            assert path.stem == snake, (name, path.name, cls)
            assert imported.get(cls) == f"_constraints.{path.stem}", f"{name}: constraints.py does not import {cls}"


def test_the_tests_a_guide_names_exist():
    """A guide names the checks a new constraint breaks, as `test_...` functions and as C++ test
    targets (`<ns>_plugin_test`). A renamed one would send the reader to nothing."""
    tracked = subprocess.run(["git", "ls-files", "*.py", "*CMakeLists.txt"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    functions, targets = set(), set()
    for path in tracked.stdout.splitlines():
        text = (ROOT / path).read_text()
        if path.endswith(".py"):
            functions.update(re.findall(r"^\s*def (test_\w+)", text, re.M))
        else:
            targets.update(re.findall(r"add_executable\((\w+)", text))
    for name in sorted(USE_CASES):
        guide = _extending_guide(name)
        cited_functions = set(re.findall(r"`(test_\w+)`", guide))
        cited_targets = set(re.findall(r"`(\w+_test)`", guide))
        assert not cited_functions - functions, f"{name}: no such test: {sorted(cited_functions - functions)}"
        assert not cited_targets - targets, f"{name}: no such C++ test target: {sorted(cited_targets - targets)}"


_POSITIONAL_PICK = re.compile(r"((get|list)_constraints|constraint_info)\(\)\s*\[")


def test_picks_select_defaults_by_name_not_by_position():
    """A slice or an index of the default list or the catalog names ("every default but the
    last", "the first five are unit constraints") silently picks another constraint once one is
    added to the catalog, which the extending guides teach. Tests, docs and docstrings select by
    name: ``[X() if spec.name == "x" else spec for spec in get_constraints()]``. It checks one line
    at a time for the direct form; a slice of a variable that holds the defaults is not seen."""
    tracked = subprocess.run(
        [
            "git",
            "ls-files",
            "README.md",
            "tests/*.py",
            "docs/*.md",
            "optimaru/*.py",
            "optimaru/*.pyi",
            "benchmarks/*.py",
            "benchmarks/*.md",
            "examples/*.ipynb",
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    hits = []
    for path in tracked.stdout.splitlines():
        for number, line in enumerate((ROOT / path).read_text().splitlines(), start=1):
            if _POSITIONAL_PICK.search(line):
                hits.append(f"{path}:{number}")
    assert not hits, f"defaults picked by position, select them by name: {hits}"


def test_ruff_is_configured_in_one_place():
    """The root pyproject.toml configures ruff for every directory, the benchmark projects
    included, so an import sorts the same way wherever ruff runs from."""
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True)
    if tracked.returncode != 0:
        pytest.skip("not a git checkout")
    strays = []
    for name in tracked.stdout.splitlines():
        path = ROOT / name
        if path.name in ("ruff.toml", ".ruff.toml"):
            strays.append(name)
        elif path.name == "pyproject.toml" and path.parent != ROOT and "[tool.ruff" in path.read_text():
            strays.append(name)
    assert not strays, f"ruff is configured in the root pyproject.toml only: {strays}"


def test_every_use_case_includes_the_build_s_own_moves():
    """docs/build-extensions.md ("A build's own moves"): every use case's solver file includes
    <ns>/ext/moves.hpp when a build has one, and only the core Solver calls the extensions."""
    for use_case in USE_CASES:
        solver_files = sorted((ROOT / "optimaru" / use_case / "cpp").glob("*/*solver.cpp"))
        if use_case == "school_timetabling":
            solver_files = [path for path in solver_files if path.name == "canonical_solver.cpp"]
        assert len(solver_files) == 1, (use_case, solver_files)
        (path,) = solver_files
        namespace = path.parts[-2]
        guard = f'#if __has_include("{namespace}/ext/moves.hpp")'
        text = path.read_text()
        assert text.count(f'{guard}\n#include "{namespace}/ext/moves.hpp"\n#endif') == 1, use_case
        assert "ext::register_moves" not in text, f"{use_case}: the core calls a build's moves"
    callers = sorted(
        str(path.relative_to(ROOT))
        for top in ("core", "optimaru")
        for path in (ROOT / top).rglob("*.[ch]pp")
        if "MoveExtensions<" in path.read_text()
    )
    assert callers == ["core/optimaru/move/custom/move_extension.hpp", "core/optimaru/solver.hpp"], callers


def test_scripts_readme_lists_every_script_in_the_section_of_its_folder():
    """scripts/ holds what CI and the docs build run, scripts/local/ what a person runs; the README says which."""
    text = (ROOT / "scripts" / "README.md").read_text()
    marker = "\n## Local only (`scripts/local/`)"
    assert marker in text, "scripts/README.md lost its 'Local only (`scripts/local/`)' section"
    local = text.index(marker)
    named = {}  # path under scripts/ -> where its heading is
    for match in re.finditer(r"^### (.+)$", text, re.MULTILINE):
        for name in re.findall(r"`([^`/]+\.py)`", match.group(1)):
            relative = f"local/{name}" if match.start() > local else name
            assert relative not in named, f"scripts/README.md has two headings for scripts/{relative}"
            named[relative] = match.start()
    scripts = {script.relative_to(ROOT / "scripts").as_posix() for script in (ROOT / "scripts").rglob("*.py")}
    # The modules of a script's package (scripts/local/publishing/) are listed below its heading instead.
    modules = {script for script in scripts if script.count("/") > script.startswith("local/")}
    unlisted = [module for module in modules if f"`{module.removeprefix('local/')}`" not in text]
    assert sorted(unlisted) == [], "modules of a script's package that scripts/README.md does not list"
    scripts -= modules
    assert sorted(scripts - named.keys()) == [], "scripts without a heading in their folder's section"
    assert sorted(named.keys() - scripts) == [], "headings of scripts that are not in that folder"


def test_settings_are_written_by_their_group():
    """`config.stop.step_limit`, never the compiled field's name (`SolverConfig.step_count_limit`): a
    SolverConfig refuses that, so a reader who copies it gets an AttributeError."""
    flat = "|".join(sorted(_config.FIELDS.keys() - set(_config.GROUPS)))
    written = re.compile(rf"\b(?:SolverConfig(?:\(\))?|config)\.(?:{flat})\b")
    files = [ROOT / "README.md", *(ROOT / "docs").rglob("*.md"), *(ROOT / "examples").rglob("*.ipynb")]
    files += (ROOT / "optimaru").rglob("*.py")
    files += (ROOT / "optimaru").rglob("*.pyi")
    hits = {f"{path.relative_to(ROOT)}: {hit}" for path in files for hit in written.findall(path.read_text("utf-8"))}
    assert sorted(hits) == [], "a flat field name: write <group>.<name> (FIELDS in optimaru/_config.py)"
