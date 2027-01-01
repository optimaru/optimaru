"""Builds the `optimaru` wheel: the Python package in optimaru/ with one pybind11 extension per use case,
`optimaru.<use case>._core`, and the modeling layer's, `optimaru.modeling._engine`.

Every extension compiles its use case's cpp/bindings.cpp and the C++ sources under cpp/<ns>/ against the
header-only engine (core/optimaru/).

    pip install .            # local build
    uv sync                  # editable build into .venv (extensions built in place)
    python -m build          # sdist + wheel (what the release workflow does)

OPTIMARU_USE_CASES=knapsack,vehicle_routing builds only those extensions; `modeling` in the list builds the
modeling layer's. Leave it unset for a release build.
"""

import os
import platform
import runpy
import shutil
import sys
from pathlib import Path

# Before pybind11.setup_helpers: on Python 3.12+ setuptools provides the distutils shim it imports.
import setuptools
from pybind11.setup_helpers import ParallelCompile, Pybind11Extension, build_ext
from setuptools.command.build_py import build_py

HERE = os.path.dirname(os.path.abspath(__file__))
ENGINE_INCLUDE = "core"

# optimaru/_headers.py, by its path: there is no package to import it from yet.
HEADERS = runpy.run_path(str(Path(HERE, "optimaru", "_headers.py")))
# scripts/catalog.py: the lists of constraints and moves, written from their files.
CATALOG = runpy.run_path(str(Path(HERE, "scripts", "catalog.py")))
# Whether the wheel carries the headers a move library is compiled against (optimaru/moves.py). Not where none
# can be loaded: on Windows, and in the prebuilt musl Linux wheels (cibuildwheel sets the variable), which bring
# a C++ runtime of their own.
PREBUILT_FOR_MUSL = (
    sys.platform == "linux" and platform.libc_ver()[0] != "glibc" and os.environ.get("CIBUILDWHEEL") == "1"
)
SHIPS_HEADERS = sys.platform != "win32" and not PREBUILT_FOR_MUSL
MODEL_HEADERS = ["cpp/*/model/*.hpp", "cpp/modeling/*.hpp"]
# Every use case: a subpackage optimaru/<use case>/ with a _core.pyi stub and its C++ in cpp/.
USE_CASES = sorted(p.parent.name for p in Path(HERE, "optimaru").glob("*/_core.pyi"))
# The generic modeling layer, optimaru/modeling/: no use case (no _core.pyi), but one extension of its own.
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


def catalog_headers(name):
    """Where the build writes the lists of constraints and moves of a use case that has a _catalog.py."""
    return f"build/catalog/{name}"


def pybind11_extension(name, module, sources, tree, model):
    """`optimaru.<name>.<module>`, from `sources` and the headers in `tree`. The id of the engine's headers and
    those in `model` is compiled in; a move library must have the same one (optimaru/moves.py).
    """
    engine, tree, model = Path(HERE, ENGINE_INCLUDE, "optimaru"), Path(HERE, tree), Path(HERE, model)
    return Pybind11Extension(
        f"optimaru.{name}.{module}",
        sources=sources,
        # A changed header rebuilds the extension in a kept build directory, as a changed source does.
        depends=[str(header.relative_to(HERE)) for root in (engine, tree) for header in sorted(root.rglob("*.hpp"))],
        include_dirs=[f"optimaru/{name}/cpp", ENGINE_INCLUDE, catalog_headers(name)],
        define_macros=[("OPTIMARU_HEADERS_ID", HEADERS["headers_id"](name, [engine, model]))],
        cxx_std=17,
    )


def modeling_extension():
    cpp = f"optimaru/{MODELING}/cpp"
    tree = f"{cpp}/modeling"
    return pybind11_extension(MODELING, "_engine", [f"{cpp}/bindings.cpp"], tree, tree)


def sources(name):
    """bindings.cpp and every .cpp under cpp/<ns>/. cpp/main.cpp, the demo, is not compiled."""
    cpp = f"optimaru/{name}/cpp"
    # The directory that holds solver.hpp, so that a stray directory beside it does not get in the way.
    trees = sorted(p.parent for p in Path(HERE, cpp).glob("*/solver.hpp"))
    if len(trees) != 1:
        found = [p.name for p in trees]
        raise SystemExit(f"{cpp}: expected one <ns>/ directory with a solver.hpp, found {found}")
    (tree,) = trees
    src = sorted(p.relative_to(Path(HERE, cpp)).as_posix() for p in tree.rglob("*.cpp"))
    return [f"{cpp}/bindings.cpp", *(f"{cpp}/{file}" for file in src)], f"{cpp}/{tree.name}"


def extension(name):
    files, tree = sources(name)
    return pybind11_extension(name, "_core", files, tree, f"{tree}/model")


class build_ext_for_these_headers(build_ext):
    """Rebuilds an extension that a kept build directory has for other headers: `depends` does not see a deleted
    one.
    """

    def run(self):
        if self.inplace or self.editable_mode:
            CATALOG["update_python"](Path(HERE, "optimaru"))
        super().run()

    def build_extension(self, ext):
        name = ext.name.split(".")[-2]
        if Path(HERE, "optimaru", name, "_catalog.py").is_file():
            written = CATALOG["write_headers"](Path(HERE, f"optimaru/{name}/cpp"), Path(HERE, catalog_headers(name)))
            ext.depends = [*ext.depends, *map(str, written)]
        built = Path(self.get_ext_fullpath(ext.name))
        headers_id = dict(ext.define_macros)["OPTIMARU_HEADERS_ID"]
        if built.is_file() and headers_id.encode() not in built.read_bytes():
            built.unlink()
        super().build_extension(ext)


class build_py_with_headers(build_py):
    """Puts the engine's headers into the wheel, as optimaru/_include/optimaru/, for move libraries. An editable
    install reads core/ itself.
    """

    def _headers(self):
        if self.editable_mode or not SHIPS_HEADERS:
            return
        engine = Path(HERE, ENGINE_INCLUDE)
        for header in HEADERS["headers"](engine):
            yield str(header), str(Path(self.build_lib, "optimaru", "_include", header.relative_to(engine)))

    def run(self):
        if not self.editable_mode:  # a build directory that is kept has the headers of the build before
            package = Path(self.build_lib, "optimaru")
            for old in (package / "_include", *package.glob("*/cpp")):
                shutil.rmtree(old, ignore_errors=True)
        super().run()
        for header, copy in self._headers():
            self.mkpath(str(Path(copy).parent))
            self.copy_file(header, copy, preserve_mode=False)

    def get_outputs(self, include_bytecode=True):
        return super().get_outputs(include_bytecode) + [copy for _, copy in self._headers()]


# Compile every extension's translation units in parallel.
ParallelCompile("OPTIMARU_BUILD_JOBS", default=0).install()

packages = setuptools.find_packages(HERE, include=["optimaru", "optimaru.*"])

setuptools.setup(
    packages=packages,
    # Of a use case's C++ its model alone.
    package_data={pkg: ["*.pyi", "py.typed", *(MODEL_HEADERS if SHIPS_HEADERS else [])] for pkg in packages},
    ext_modules=[extension(name) for name in selected_use_cases()]
    + ([modeling_extension()] if not wanted_names() or MODELING in wanted_names() else []),
    cmdclass={"build_ext": build_ext_for_these_headers, "build_py": build_py_with_headers},
)
