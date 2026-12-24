"""Moves of your own in C++, for an installed optimaru.

A move library is a C++ source file with moves for one use case. `build` compiles it with
this machine's C++ compiler, against the headers this package ships, and loads it; a
``SolverConfig`` gives its moves a share of the steps::

    from optimaru import knapsack, moves

    config = knapsack.SolverConfig()
    config.custom_moves.libraries = [moves.build("my_moves.cpp")]
    config.custom_moves.library_share = 0.2  # one step in five tries one of its moves
    solution = knapsack.solve(problem, config=config)

`build` compiles only when something changed. A program that runs where there is no
compiler ships the library that ``build(..., output=...)`` wrote and gives its path to
`load`. The guide is ``docs/move-libraries.md``: how a move is written, what it promises and how
it is checked.
"""

import ctypes
import importlib
import re
from collections.abc import Iterable, Sequence
from pathlib import Path
from typing import NamedTuple

from ._headers import headers_id
from ._native import CompileError, CompilerNotFoundError, compile_library, open_library, refuse_windows

__all__ = [
    "CompileError",
    "CompilerNotFoundError",
    "MoveLibrary",
    "build",
    "compile_flags",
    "load",
]


class _Model(NamedTuple):
    """What the moves of a use case are written for: a solution type and the header that has it."""

    header: str
    solution: str


#: Every use case, and the modeling layer: what its move libraries include and name. The headers of one
#: use case share their top directory, by which `_use_case_of` tells it.
_MODELS: dict[str, tuple[_Model, ...]] = {
    "assembly_line_balancing": (_Model("alb/model/domain.hpp", "alb::AssemblyLineBalancingProblem"),),
    "bed_allocation": (_Model("ba/model/domain.hpp", "ba::BedPlan"),),
    "bin_packing": (_Model("bp/model/domain.hpp", "bp::BinPackingProblem"),),
    "box_sizing": (_Model("bs/model/domain.hpp", "bs::BoxSizingProblem"),),
    "conference_scheduling": (_Model("cs/model/domain.hpp", "cs::ConferenceSchedule"),),
    "container_loading": (_Model("cl/model/domain.hpp", "cl::ContainerLoadingProblem"),),
    "employee_scheduling": (_Model("es/model/domain.hpp", "es::EmployeeSchedule"),),
    "facility_location": (_Model("fl/model/domain.hpp", "fl::FacilityLocationProblem"),),
    "flight_crew_scheduling": (_Model("fcs/model/domain.hpp", "fcs::FlightCrewSchedule"),),
    "food_packaging": (_Model("fp/model/domain.hpp", "fp::PackagingSchedule"),),
    "knapsack": (_Model("ks/model/domain.hpp", "ks::KnapsackProblem"),),
    "maintenance_scheduling": (_Model("mnt/model/domain.hpp", "mnt::MaintenanceSchedule"),),
    "max_cut": (_Model("mc/model/domain.hpp", "mc::MaxCutProblem"),),
    "meeting_scheduling": (_Model("ms/model/domain.hpp", "ms::MeetingSchedule"),),
    "modeling": (
        _Model("modeling/model.hpp", "modeling::AssignmentSolution"),
        _Model("modeling/model.hpp", "modeling::ListSolution"),
    ),
    "order_picking": (_Model("op/model/domain.hpp", "op::OrderPickingSolution"),),
    "pickup_delivery": (_Model("pdp/model/domain.hpp", "pdp::PdpRoutePlan"),),
    "project_job_scheduling": (_Model("pjs/model/domain.hpp", "pjs::ProjectJobSchedule"),),
    "quadratic_assignment": (_Model("qap/model/domain.hpp", "qap::QuadraticAssignmentProblem"),),
    "school_timetabling": (
        _Model("st/model/canonical_domain.hpp", "st::canon::Timetable"),
        _Model("st/model/domain.hpp", "st::Timetable"),  # optimaru.school_timetabling.quickstart
    ),
    "semiconductor_scheduling": (_Model("fab/model/domain.hpp", "fab::SemiconductorSchedule"),),
    "sports_league_scheduling": (_Model("sls/model/domain.hpp", "sls::LeagueSchedule"),),
    "task_assigning": (_Model("ta/model/domain.hpp", "ta::TaskAssigningSolution"),),
    "tournament_scheduling": (_Model("ts/model/domain.hpp", "ts::TournamentSchedule"),),
    "vehicle_routing": (_Model("vrp/model/domain.hpp", "vrp::VehicleRoutePlan"),),
}


class _Descriptor(ctypes.Structure):
    """The first fields of ``optimaru::MoveLibrary`` (core/optimaru/move/custom/move_library.hpp)."""

    _fields_ = [
        ("magic", ctypes.c_uint32),
        ("version", ctypes.c_uint32),
        ("build", ctypes.c_char_p),
        ("source", ctypes.c_char_p),
        ("solution", ctypes.c_char_p),
    ]


#: kMoveLibraryMagic and kMoveLibraryVersion there.
_MAGIC, _VERSION = 0x314C4D4F, 1

#: The file names of C++ sources, which `build` takes and `load` does not.
_SOURCES = {".cpp", ".cc", ".cxx", ".c++", ".c", ".hpp", ".h"}

#: Every library loaded, by the address of its descriptor, which is what a compiled SolverConfig holds.
_loaded: dict[int, "MoveLibrary"] = {}


class MoveLibrary:
    """A loaded move library: what `build` and `load` return and ``config.custom_moves.libraries`` takes.

    It stays loaded until the process ends, and a library is one object however often it is
    loaded, built or copied, whatever becomes of its file.
    """

    __slots__ = ("_address", "handle", "path", "solution")

    path: Path
    """The file it was loaded from."""
    solution: str
    """The solution type its moves are for, as its source names it: ``"ks::KnapsackProblem"``."""
    handle: ctypes.CDLL
    """The library itself, for functions of your own that the source exports
    (``extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT``): a parameter to set, a counter to read."""

    def __init__(self, path: Path, handle: ctypes.CDLL, address: int, solution: str) -> None:
        self.path = path
        self.handle = handle
        self.solution = solution
        self._address = address

    def __repr__(self) -> str:
        return f"<MoveLibrary {self.path} for {self.solution}>"

    def __reduce__(self):  # a copy, or the library in another process
        return _restore, (str(self.path),)


def _restore(path: str) -> MoveLibrary:
    """The library that this process has from ``path`` (it is a forked one, or this is a copy), or the file there."""
    return next((library for library in _loaded.values() if str(library.path) == path), None) or load(path)


def load(path: str | Path) -> MoveLibrary:
    """Load a move library that was built before, on this machine or on one like it.

    It has to come from the same version of this package, for the same kind of machine: a
    ``SolverConfig`` refuses any other when it is given one. Loading a library runs code in it, so
    load only files you trust. Raises ValueError when the file is not a move library, OSError when it
    cannot be loaded, and RuntimeError when this process has loaded another library from there.
    """
    path = Path(path).expanduser()
    if path.suffix.lower() in _SOURCES:
        raise ValueError(f"{path} is C++ source: optimaru.moves.build compiles it and loads the library")
    path = path.resolve(strict=True)
    handle = open_library(path)
    try:
        describe = handle.optimaru_move_library
    except AttributeError:
        raise ValueError(f"{path} is not a move library: its source has no OPTIMARU_MOVE_LIBRARY") from None
    describe.restype = ctypes.POINTER(_Descriptor)
    descriptor = describe().contents
    if (descriptor.magic, descriptor.version) != (_MAGIC, _VERSION):
        raise ValueError(f"{path} was built with another version of optimaru: build it again")
    address = ctypes.addressof(descriptor)
    return _loaded.setdefault(address, MoveLibrary(path, handle, address, descriptor.solution.decode()))


def build(
    source: str | Path,
    *,
    use_case: str | None = None,
    output: str | Path | None = None,
    compiler: str | None = None,
    flags: Sequence[str] = (),
) -> MoveLibrary:
    """Compile a move library from its C++ source and load it.

    ``use_case`` is the use case whose moves they are (``"knapsack"``, or ``"modeling"`` for a
    model of `optimaru.modeling`), read from the model header the source includes when it is
    not given. The library is kept in a cache of this user (`optimaru/native` in the
    system's cache directory, or ``$OPTIMARU_NATIVE_CACHE``) and compiled again only when the source,
    a header, a flag or the compiler changes. ``output`` is a file to copy it to as well, for a
    program that takes it with `load`.

    ``compiler`` is the compiler's command, by default ``$CXX`` or ``c++``. ``flags`` follow this
    package's own (``-std=c++17 -O3 -DNDEBUG`` and the include directories) and the source, so they
    can add to them (``-I``, ``-march=native``, ``-lm``) or take them back (``-O0 -g -UNDEBUG`` to
    debug). Name a library that you rebuild by its file (``build/libmine.a``) and not by ``-l``: what is
    in the file counts as part of the source.

    Raises `CompileError` with the compiler's messages, `CompilerNotFoundError`, ValueError
    when the use case cannot be told from the source or another copy of the headers gets in the
    way, RuntimeError when the headers are not the ones the installed optimaru was built from, and
    NotImplementedError where optimaru takes no library: on Windows, and as the prebuilt wheel for musl Linux.
    """
    source = Path(source).expanduser()
    use_case = use_case or _use_case_of(source)
    path = compile_library(
        source,
        [*compile_flags(use_case), *flags],
        headers=_include_directories(use_case),
        compiler=compiler,
        output=None if output is None else Path(output),
    )
    library = load(path)
    _config_of(use_case)().custom_moves.libraries = [library]  # refused here and not in the first solve
    return library


def compile_flags(use_case: str) -> list[str]:
    """The compiler flags a move library of ``use_case`` needs, for a build system of your own.

    The include directories, the id of the headers in them, which the engine compares with its
    own, ``-DOPTIMARU_CHECK_WRITES``, with which a wrong index ends the solve with a message and
    not the process, hidden visibility, which keeps the library's classes apart from the engine's,
    and on Linux the layout of ``std::string`` and of the containers. The library is a shared one, in
    C++17 or later; `load` takes the result.

    Raises RuntimeError when the headers are not the ones the installed optimaru was built from, and
    NotImplementedError where optimaru takes no library, as `build` does.
    """
    refuse_windows()
    built = dict(part.split("=", 1) for part in _config_of(use_case)._move_library_build().split(";"))
    engine, model = _include_directories(use_case)
    flags = [f"-I{engine}", f"-I{model}", "-DOPTIMARU_CHECK_WRITES"]
    flags += ["-fvisibility=hidden", "-fvisibility-inlines-hidden"]
    if built["headers"] != "unset":
        found = headers_id(use_case, [engine / "optimaru", (model / _MODELS[use_case][0].header).parent])
        if found != built["headers"]:
            raise RuntimeError(
                f"the C++ headers in {engine} and {model} are not the ones optimaru.{use_case} was built from: "
                "install optimaru again (a checkout: uv sync --reinstall-package optimaru)"
            )
        flags.append(f"-DOPTIMARU_HEADERS_ID={found}")
    if "cxx11" in built:  # the layout of std::string in the standard library of the extension
        flags.append(f"-D_GLIBCXX_USE_CXX11_ABI={built['cxx11']}")
    if built.get("debug") == "1":  # and of its containers, in a debug build of the extension
        flags.append("-D_GLIBCXX_DEBUG")
    return flags


def _include_directories(use_case: str) -> tuple[Path, Path]:
    """Where the engine's headers are, and the use case's."""
    package = Path(__file__).resolve().parent
    engine = package / "_include"  # in a wheel; an editable install has the checkout's own
    if not engine.is_dir():
        engine = package.parent / "core"
        if not (engine / "optimaru").is_dir():  # setup.py, SHIPS_HEADERS
            raise NotImplementedError(
                "this optimaru has no C++ headers, since it could not load a move library: it is a prebuilt package "
                "with a C++ runtime of its own, as the wheel for musl Linux is. Install optimaru from source on this "
                "machine (pip install --no-binary optimaru optimaru)"
            )
    return engine, package / use_case / "cpp"


def _config_of(use_case: str) -> type:
    """The ``SolverConfig`` of a use case."""
    if use_case not in _MODELS:
        raise ValueError(f"no use case {use_case!r}; there are {', '.join(_MODELS)}")
    return importlib.import_module(f".{use_case}", __package__).SolverConfig


def _use_case_of(source: Path) -> str:
    """The use case whose model header ``source`` includes."""
    text = source.read_text(encoding="utf-8", errors="replace")
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.DOTALL)
    included = set(re.findall(r'^\s*#\s*include\s*["<](\w+)/', code, re.MULTILINE))
    found = [name for name, models in _MODELS.items() if models[0].header.partition("/")[0] in included]
    if len(found) == 1:
        return found[0]
    if found:
        raise ValueError(f"{source} includes the headers of {' and '.join(found)}: say which one with use_case=")
    raise ValueError(
        f"{source} includes no use case's model header, such as "
        f'#include "{_MODELS["knapsack"][0].header}" for knapsack: include it, or say which use case with use_case='
    )


def _addresses(libraries: Iterable[MoveLibrary]) -> list[int]:
    """What a compiled ``SolverConfig`` holds of these libraries (optimaru._config)."""
    if isinstance(libraries, (str, bytes)) or not isinstance(libraries, Iterable):
        raise TypeError(f"libraries takes a list of move libraries, not {type(libraries).__name__}")
    addresses = []
    for library in libraries:
        if not isinstance(library, MoveLibrary):
            raise TypeError(
                "libraries takes what optimaru.moves.build and optimaru.moves.load return, "
                f"not {type(library).__name__}"
            )
        if library._address in addresses:
            raise ValueError(f"libraries has {library.path} twice")
        addresses.append(library._address)
    return addresses


def _libraries(addresses: Iterable[int]) -> tuple[MoveLibrary, ...]:
    """The libraries of `_addresses`."""
    return tuple(_loaded[address] for address in addresses)
