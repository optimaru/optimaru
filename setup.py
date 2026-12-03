"""Builds the `optimaru` wheel: the Python package in optimaru/, one pybind11
extension, `optimaru.<use case>._core`, per use case, and the generic modeling
layer's extension, `optimaru.modeling._engine`.

Every extension compiles its use case's bindings (optimaru/<use case>/cpp/bindings.cpp)
and the C++ sources under optimaru/<use case>/cpp/<ns>/ (cpp/main.cpp, the demo, is left out)
against the header-only engine (core/optimaru/).

    pip install .            # local build
    uv sync                  # editable build into .venv (extensions built in place)
    python -m build          # sdist + wheel (what the release workflow does)

OPTIMARU_USE_CASES=knapsack,vehicle_routing builds only those extensions; CI uses
it to test one use case per job. `modeling` in the list builds the modeling layer's
extension (it is built with every use case when the variable is unset). Leave it
unset for a release build.
"""

import os
from pathlib import Path

# setuptools must be imported before pybind11.setup_helpers: on Python 3.12+
# it provides the distutils shim that pybind11's helpers still import.
import setuptools
from pybind11.setup_helpers import ParallelCompile, Pybind11Extension, build_ext

HERE = os.path.dirname(os.path.abspath(__file__))
ENGINE_INCLUDE = "core"

# Every use case: a subpackage optimaru/<use case>/ with a _core.pyi stub and its C++ in cpp/.
USE_CASES = sorted(p.parent.name for p in Path(HERE, "optimaru").glob("*/_core.pyi"))
# The generic modeling layer, optimaru/modeling/: not a use case (no _core.pyi), one
# extension of its own, optimaru.modeling._engine, built from cpp/bindings.cpp (its C++ is
# header-only, in cpp/modeling/).
MODELING = "modeling"


def wanted_names():
    wanted = os.environ.get("OPTIMARU_USE_CASES", "").replace(",", " ").split()
    unknown = sorted(set(wanted) - set(USE_CASES) - {MODELING})
    if unknown:
        known = sorted([*USE_CASES, MODELING])
        raise SystemExit(f"OPTIMARU_USE_CASES: unknown use case(s) {unknown}; known: {known}")
    return wanted


def selected_use_cases():
    wanted = wanted_names()
    return [name for name in USE_CASES if not wanted or name in wanted]


def modeling_extension():
    cpp = f"optimaru/{MODELING}/cpp"
    return Pybind11Extension(
        f"optimaru.{MODELING}._engine",
        sources=[f"{cpp}/bindings.cpp"],
        include_dirs=[cpp, ENGINE_INCLUDE],
        cxx_std=17,
    )


def sources(name):
    """bindings.cpp and every .cpp under cpp/<ns>/, the use case's one source tree (headers
    and sources side by side): the same core library the use case's CMakeLists.txt builds.
    cpp/main.cpp, the demo, sits outside that tree and is not compiled."""
    cpp = f"optimaru/{name}/cpp"
    # The tree is the directory that holds solver.hpp, so a stray directory beside it (an
    # in-tree build, leftovers of an older checkout) does not get in the way.
    trees = sorted(p.parent for p in Path(HERE, cpp).glob("*/solver.hpp"))
    if len(trees) != 1:
        found = [p.name for p in trees]
        raise SystemExit(f"{cpp}: expected one <ns>/ directory with a solver.hpp, found {found}")
    (tree,) = trees
    src = sorted(p.relative_to(Path(HERE, cpp)).as_posix() for p in tree.rglob("*.cpp"))
    return [f"{cpp}/bindings.cpp", *(f"{cpp}/{file}" for file in src)]


def extension(name):
    cpp = f"optimaru/{name}/cpp"
    return Pybind11Extension(
        f"optimaru.{name}._core",
        sources=sources(name),
        include_dirs=[cpp, ENGINE_INCLUDE],
        cxx_std=17,
    )


# Compile every extension's translation units in parallel.
ParallelCompile("OPTIMARU_BUILD_JOBS", default=0).install()

packages = setuptools.find_packages(HERE, include=["optimaru", "optimaru.*"])

setuptools.setup(
    packages=packages,
    package_data={pkg: ["*.pyi", "py.typed"] for pkg in packages},
    ext_modules=[extension(name) for name in selected_use_cases()]
    + ([modeling_extension()] if not wanted_names() or MODELING in wanted_names() else []),
    cmdclass={"build_ext": build_ext},
)
