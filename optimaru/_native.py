"""Compiles a C++ source file of the caller to a shared library and loads it into this process.

`compile_library` runs this machine's C++ compiler and caches the result, `open_library` loads it. `optimaru.moves` and
`optimaru.modeling` build on them.

A library stays loaded until the process ends, because the objects it made run its code. A cached library is therefore
never overwritten: its file name is a hash of everything it was compiled from.
"""

import ctypes
import hashlib
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
from collections.abc import Iterable, Sequence
from pathlib import Path

__all__ = [
    "CACHE_VARIABLE",
    "CompileError",
    "CompilerNotFoundError",
    "compile_library",
    "open_library",
    "refuse_windows",
]

#: Where compiled libraries are kept; the default is ``optimaru/native`` in the user's cache directory.
CACHE_VARIABLE = "OPTIMARU_NATIVE_CACHE"

#: Before the caller's flags, which may take any of it back (``-O0``, ``-UNDEBUG``). Hidden visibility: a
#: library exports only what its source marks, so it shares no symbol with another library or an extension.
_COMPILE = ("-std=c++17", "-O3", "-DNDEBUG", "-fPIC", "-fvisibility=hidden", "-fvisibility-inlines-hidden")
#: A name the library uses and nobody defines is an error of the build and not of the load.
_LINK = ("-shared",) if sys.platform == "darwin" else ("-shared", "-Wl,--no-undefined")
_SUFFIX = ".dylib" if sys.platform == "darwin" else ".so"

#: The preprocessor's note of where the next lines are from: ``# 1 "/home/me/my_moves.cpp" 2``.
_MARKER = re.compile(r'^# \d+ "((?:[^"\\]|\\.)+)"', re.MULTILINE)

#: What the loader says of a library that is in order, and what helps.
_LOADER_HINTS = (
    (
        r"(?:GLIBCXX|CXXABI)_[\d.]+. not found",
        "this Python runs on an older C++ runtime than its compiler builds for: build with the compiler that comes "
        "with this environment ($CXX), or update the environment's libstdc++",
    ),
    (
        "failed to map segment|Operation not permitted",
        f"no program may run from that file system, it seems: name a directory on another one in ${CACHE_VARIABLE}",
    ),
)


class CompilerNotFoundError(RuntimeError):
    """There is no C++ compiler with the given name on this machine."""


class CompileError(RuntimeError):
    """The C++ compiler refused the source. ``command`` is the command that was run and ``output`` its messages."""

    def __init__(self, source: Path, command: Sequence[str], output: str) -> None:
        super().__init__(f"{source} does not compile:\n{output.strip()}\n\nThe command was: {shlex.join(command)}")
        self.command = list(command)
        self.output = output


def refuse_windows() -> None:
    """Raise NotImplementedError on Windows, where compiling is not supported yet. Every public function calls this
    first.
    """
    if sys.platform == "win32":
        raise NotImplementedError("C++ of your own is not supported on Windows yet")


def compile_library(
    source: Path,
    flags: Sequence[str],
    *,
    headers: Sequence[Path] = (),
    compiler: str | None = None,
    output: Path | None = None,
) -> Path:
    """Compile one C++ source file to a shared library and return the library's path in the cache.

    ``flags`` follow the source on the command line, so they can name libraries to link with. ``headers`` are include
    directories from ``flags`` whose headers must be used: ValueError when the compiler finds another copy first.
    ``compiler`` is a command (``"g++-14"``, ``"ccache clang++"``), by default ``$CXX`` or ``c++``. ``output`` is a file
    to copy the library to.

    The compiler runs only when the cache has no library for the hash of the preprocessed source, the command, the files
    named in the flags, the compiler and the target machine. A library given as ``-lm`` is not part of the hash, so name
    one that changes by its path.
    """
    refuse_windows()
    driver = shlex.split(compiler or os.environ.get("CXX") or "c++")
    version = _version(driver)
    source = source.resolve(strict=True)
    command = [*driver, *_COMPILE]
    if sys.platform == "darwin":  # the architecture of this process, which may run translated
        command += ["-arch", platform.machine()]
    # -w: nothing is linked here, so -Werror among the flags would make an unused library an error.
    text = _run(source, [*command, "-E", str(source), *flags, "-w"])
    _refuse_other_copies(_files_in(text), headers)
    # The predefined macros differ between machines (-march=native) and environments (macOS's deployment
    # target).
    macros = _run(source, [*command, *flags, "-w", "-dM", "-E", "-x", "c++", os.devnull])
    command += [*_LINK, str(source), *flags]
    digest = hashlib.sha256()
    for part in (*command, version, macros, text):
        digest.update(part.encode() + b"\0")
    for flag in flags:
        if os.path.isfile(flag):  # an object file or a static library
            digest.update(hashlib.sha256(Path(flag).read_bytes()).digest())
    library = _cache() / f"{source.stem}-{digest.hexdigest()[:20]}" / f"{source.stem}{_SUFFIX}"
    if not library.exists():
        with tempfile.TemporaryDirectory(dir=library.parent.parent, prefix=".") as scratch:
            made = Path(scratch, "made")
            made.mkdir()
            _run(source, [*command, "-o", str(made / library.name)])
            try:
                made.rename(library.parent)  # whole, and never over one that is there
            except OSError:
                # Another process may have been faster and loaded its own already. Or the library was removed
                # from the cache and what lay beside it was left.
                if not library.exists():
                    os.replace(made / library.name, library)
    if output is not None:
        _copy(library, output.expanduser().absolute())
    _entries.add(library)
    return library


def _copy(library: Path, output: Path) -> None:
    """Replace ``output`` with a new file. A process that has loaded the old one keeps it."""
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent, prefix=f".{output.stem}-") as scratch:
        os.replace(shutil.copyfile(library, Path(scratch, output.name)), output)


def _files_in(preprocessed: str) -> set[str]:
    """Return the files whose text is in ``preprocessed``. Their names are C strings there: a quote is escaped, and
    clang writes a non-ASCII byte as a backslash and three octal digits.
    """
    names = set(_MARKER.findall(preprocessed))
    return {os.fsdecode(name.encode().decode("unicode_escape").encode("latin-1")) for name in names}


def _refuse_other_copies(files: Iterable[str], headers: Sequence[Path]) -> None:
    """Raise ValueError when one of ``files`` is another copy of a header that the directories ``headers`` have."""
    homes = {inside.name: directory for directory in headers for inside in directory.iterdir() if inside.is_dir()}
    for file in map(Path, sorted(files)):
        for start, part in enumerate(file.parts):
            if part in homes:
                own = homes[part].joinpath(*file.parts[start:])
                if own.is_file() and not own.samefile(file):
                    raise ValueError(
                        f"the source includes {file} in place of {own}, which this optimaru was built from: "
                        "keep the source and its include directories away from other copies of the headers, or "
                        "rename the file if it is a header of your own"
                    )


def _version(driver: list[str]) -> str:
    """Return what the compiler prints for --version. Raises `CompilerNotFoundError` when it does not run: the ``c++``
    of macOS exists without the developer tools too, and then only asks for them.
    """
    said = ""
    if driver and shutil.which(driver[0]):
        done = _capture([*driver, "--version"])
        if done.returncode == 0:
            return done.stdout
        said = f" ({done.stderr.strip()})"
    raise CompilerNotFoundError(
        f"no C++ compiler {' '.join(driver)!r} on this machine{said}: install one (on macOS: xcode-select --install; "
        "on Linux: the distribution's g++ or clang package) or name yours in $CXX"
    )


def _run(source: Path, command: list[str]) -> str:
    """Run a compiler command and return its output. Raises `CompileError` when it fails."""
    done = _capture(command)
    if done.returncode != 0:
        raise CompileError(source, command, done.stderr or done.stdout or f"exit status {done.returncode}")
    return done.stdout


def _capture(command: list[str]) -> subprocess.CompletedProcess[str]:
    """Run ``command`` and capture its output. A byte that is not UTF-8 is kept as an escape, so two different sources
    stay different.
    """
    return subprocess.run(
        command, stdin=subprocess.DEVNULL, capture_output=True, encoding="utf-8", errors="backslashreplace"
    )


def _cache() -> Path:
    """Return the cache directory and create it when needed. Only this user may write to it, because the libraries in it
    are run.
    """
    if named := os.environ.get(CACHE_VARIABLE):
        directory = Path(named).expanduser().absolute()
    elif sys.platform == "darwin":
        directory = Path.home() / "Library" / "Caches" / "optimaru" / "native"
    else:
        directory = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "optimaru" / "native"
    try:
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    except OSError as error:
        raise OSError(
            f"no place to keep a compiled library ({error}): name a directory in ${CACHE_VARIABLE}"
        ) from error
    directory = directory.resolve()
    status = directory.stat()
    if status.st_uid != os.geteuid() or status.st_mode & 0o022:
        raise PermissionError(
            f"{directory} belongs to another user or can be written by others, and the libraries in it are run: "
            f"let only yourself write there (chmod go-w), or name a directory of your own in ${CACHE_VARIABLE}"
        )
    return directory


#: The libraries this process has loaded, by the hash of their content and by the path they were loaded from.
_opened: dict[bytes, ctypes.CDLL] = {}
_places: dict[Path, ctypes.CDLL] = {}
_opening = threading.Lock()
#: The paths in the cache that `compile_library` returned: they name what a library was made from.
_entries: set[Path] = set()


def open_library(path: Path) -> ctypes.CDLL:
    """Load the shared library at ``path``. A library this process has already loaded, from there or from a copy, is
    returned as it is.

    Raises OSError when it does not load, and RuntimeError when this process has loaded another library from ``path``,
    because the loader would return that one.
    """
    refuse_windows()
    path = path.resolve(strict=True)
    if path in _entries and path in _places:
        return _places[path]  # its file may be another by now, built again from the same after the cache was emptied
    content = hashlib.sha256(path.read_bytes()).digest()
    if content not in _opened:  # no lock for one that is there: a forked process may find it held
        with _opening:
            if content not in _opened:
                if path in _places:
                    raise RuntimeError(
                        f"{path} is not the library this process loaded from there, and a loaded library cannot be "
                        "replaced: give the new one another name, or start a new process"
                    )
                _opened[content] = _places[path] = _load(path)
    return _opened[content]


def _load(path: Path) -> ctypes.CDLL:
    try:
        return ctypes.CDLL(str(path))
    except OSError as error:
        for pattern, hint in _LOADER_HINTS:
            if re.search(pattern, str(error)):
                raise OSError(f"{error}: {hint}") from None
        raise
