"""Compiled copies of a model's Python functions, made when the model is solved.

`_compiler` writes the functions as C++, `optimaru._native` compiles them, and before the engine is given
a copy its answers are compared with the Python function's. The Python function stays the reference:
whatever stands in the way of a copy, or makes it answer anything else, leaves the function in Python,
with the reason.
"""

from __future__ import annotations

import ctypes
import dataclasses
import hashlib
import itertools
import math
import os
import random
import reprlib
import shutil
import subprocess
import sys
import threading
import time
import warnings
from collections.abc import Callable, Iterable, Iterator, Sequence
from pathlib import Path
from typing import Any

from .._native import CompileError, CompilerNotFoundError, _cache, compile_library, open_library
from ._native_cost import Function, NativeCost, Shape, checked_native

__all__ = ["CompileReport", "CompiledFunction", "NotCompiledWarning", "compile_model", "confirm", "prepare"]

_INCLUDE = Path(__file__).resolve().parent / "cpp"
_FLAGS = (
    f"-I{_INCLUDE}",
    "-ffp-contract=off",  # a product is rounded before it is added to something, as in Python
    "-fno-builtin-pow",  # nor is x ** 2.0 made x * x, which can round to another number
)
#: The type of the C function of a kind (`cpp/modeling/cost_function.hpp`).
_INTS = ctypes.POINTER(ctypes.c_int)
_SIGNATURES = {
    "unit": ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, _INTS, ctypes.c_int, ctypes.c_int, ctypes.c_void_p),
    "global": ctypes.CFUNCTYPE(ctypes.c_double, _INTS, _INTS, ctypes.c_int, ctypes.c_int, ctypes.c_void_p),
    "distance": ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, ctypes.c_int, ctypes.c_void_p),
}
#: Two answers are the same up to so much, relative to their size: C++ adds up in its own order at times.
_TOLERANCE = 1e-9
#: A copy that leaves more than this share of the costs to Python is no copy.
_MOST_ASKED = 0.5
#: A solve that is over sooner than this is not worth a compiler: seconds, and steps.
_SHORTEST, _FEWEST = 0.3, 2000
#: The shares of its time that a solve gives to reading the data, and to waiting for the compiler, at most.
_READING, _WAITING = 0.3, 0.5
#: The seconds that a solve waits for the compiler, however long it runs.
_LONGEST = 600.0
#: The seconds that the copies of a model are compared for, at most: some thousand costs of each.
_COMPARING = 0.3
#: The name of a model's distance function in a report, after the keyword that gives it.
_DISTANCE = "distance="


class NotCompiledWarning(UserWarning):
    """A cost function runs in Python, which makes a solve many times slower, and this is the line that stopped
    its translation.

    ``native=False`` on the constraint says that it is meant to.
    """


@dataclasses.dataclass(frozen=True)
class CompiledFunction:
    """How one function of a model runs."""

    name: str
    native: NativeCost | None = None
    """The copy the engine calls; None: the Python function itself."""
    reason: str = ""
    """Why there is no copy."""
    file: str = ""
    line: int | None = None
    """The line that stopped it, in ``file``."""
    asked: float = 0.0
    """The share of the costs compared for which the copy had no answer and has Python asked."""

    def __str__(self) -> str:
        if self.native is not None:
            return "compiled" + (f" (Python is asked for {self.asked:.0%} of the costs)" if self.asked else "")
        place = f" ({Path(self.file).name}, line {self.line})" if self.line else ""
        return f"Python: {self.reason}{place}"


@dataclasses.dataclass(frozen=True)
class CompileReport:
    """How the functions of a model run, in the model's order: what `compile_report` returns."""

    functions: tuple[CompiledFunction, ...]
    source: Path | None = None
    """The C++ that was written, when some was."""
    obstacle: str = ""
    """What kept every function in Python, when it was none of theirs: there is no compiler, or it took too long."""

    def __getitem__(self, name: str) -> CompiledFunction:
        for function in self.functions:
            if function.name == name:
                return function
        raise KeyError(name)

    @property
    def natives(self) -> dict[str, NativeCost]:
        """The copies there are, by the name of the function."""
        return {function.name: function.native for function in self.functions if function.native is not None}

    def __str__(self) -> str:
        width = max((len(function.name) for function in self.functions), default=0)
        return "\n".join(f"{function.name:<{width}}  {function}" for function in self.functions)


# ---------------------------------------------------------------------------
# The library
# ---------------------------------------------------------------------------


class _Library:
    """The library made from one C++ text, on a thread of its own: a solve waits for it only so long."""

    def __init__(self, text: str) -> None:
        self.path = _cache() / f"costs-{hashlib.sha256(text.encode()).hexdigest()[:20]}.cpp"
        self.handle: ctypes.CDLL | None = None
        self.error: Exception | None = None
        self._text = text
        self._thread = threading.Thread(target=self._make, name="optimaru-compile", daemon=True)
        self._thread.start()

    def _make(self) -> None:
        try:
            if not self.path.exists():
                written = self.path.with_name(f".{self.path.name}-{os.getpid()}-{threading.get_ident()}")
                written.write_text(self._text, encoding="utf-8")
                written.replace(self.path)  # whole, for a compiler that another process has started
            self.handle = open_library(compile_library(self.path, _FLAGS))
        except Exception as error:
            self.error = error

    def wait(self, seconds: float) -> bool:
        """Whether it is made, or cannot be."""
        self._thread.join(None if math.isinf(seconds) else max(seconds, 0.0))
        return self.handle is not None or self.error is not None

    @property
    def lost(self) -> bool:
        """In a process forked while it was made: the thread stayed in the other one."""
        return not self._thread.is_alive() and self.handle is None and self.error is None


#: What this process has compiled, by the text. A library stays loaded until the process ends.
_libraries: dict[str, _Library] = {}
_libraries_lock = threading.Lock()


def _library(text: str) -> _Library:
    with _libraries_lock:  # two solves of one model at a time compile it once
        found = _libraries.get(text)
        if found is None or found.lost or isinstance(found.error, CompilerNotFoundError):
            found = _libraries[text] = _Library(text)
        return found


def _missing_tools() -> str | None:
    """Why no C++ can be compiled here, as far as it can be told without asking the compiler."""
    if sys.platform == "win32":
        return "functions are not compiled on Windows yet"
    if not (_INCLUDE / "modeling" / "cost_runtime.hpp").exists():
        return "this build of optimaru came without its C++ headers"
    if sys.platform == "darwin" and not os.environ.get("CXX") and shutil.which("c++") == "/usr/bin/c++":
        # This c++ is there without the developer tools too, and opens a window that offers them.
        if subprocess.run(["xcode-select", "-p"], capture_output=True).returncode != 0:
            return "there is no C++ compiler on this machine: xcode-select --install installs one"
    return None


# ---------------------------------------------------------------------------
# The comparison
# ---------------------------------------------------------------------------


def _units(model: Any, start: Any, rng: random.Random) -> Iterator[tuple[int, list[int]]]:
    """Units and members to compare on: those of `start`, then the smallest, then random ones of every size."""
    if start is not None:
        yield from ((unit, list(members)) for unit, members in enumerate(_members(model, start)) if members)
    units, items = model.units, model.items
    for unit in {0, units - 1}:
        yield unit, []
        yield from ((unit, [item]) for item in sorted({0, items - 1}) if items)
    usual = items / units
    while True:
        kind = rng.random()
        if kind < 0.1 or items < 2:
            size = rng.randint(0, min(2, items))
        elif kind < 0.97:
            size = min(items, 1 + int(rng.expovariate(1.0 / (1.5 * usual + 1.0))))
        else:
            size = min(items, 2000)
        yield rng.randrange(units), rng.sample(range(items), size)


def _members(model: Any, solution: Any) -> list[list[int]]:
    """The members of every unit of a solution, as the engine has it."""
    if model._shape == "lists":
        return solution[: model.units]
    members: list[list[int]] = [[] for _ in range(model.units)]
    for item, value in enumerate(solution):
        if 0 <= value < model.units:
            members[value].append(item)
    return members


def _solutions(model: Any, start: Any, rng: random.Random) -> Iterator[Any]:
    """Whole solutions to compare on, as the engine has them: `start`, then random ones."""
    units, items = model.units, model.items
    complete = start is not None and (model._shape == "lists" or all(value >= 0 for value in start))
    if complete:
        yield start
    while True:
        used = rng.randint(1, units)  # few units with many members, or many with few
        left_out = rng.choice([0.0, 0.1, 0.5]) if model.allow_unassigned else 0.0
        values = [-1 if rng.random() < left_out else rng.randrange(used) for _ in range(items)]
        if model._shape != "lists":
            yield values
            continue
        lists: list[list[int]] = [[] for _ in range(units)]
        for item in rng.sample(range(items), items):
            if values[item] >= 0:
                lists[values[item]].append(item)
        yield lists


def _questions(model: Any, function: Function, start: Any, rng: random.Random) -> Iterator[tuple[tuple, tuple]]:
    """Arguments to compare on: what the Python function gets, and what its copy gets."""

    def ints(values: Sequence[int]) -> ctypes.Array:
        return (ctypes.c_int * max(len(values), 1))(*values)

    def scenario() -> tuple[int, tuple]:
        number = rng.randrange(len(model.scenarios)) if function.scenario else 0
        return number, (model.scenarios[number],) if function.scenario else ()

    if function.kind == "distance":
        while True:
            a, b = rng.randrange(model.items), rng.randrange(model.items)
            yield (a, b), (a, b)
    if function.kind == "unit":
        for unit, members in _units(model, start, rng):
            number, given = scenario()
            yield (unit, members, *given), (unit, ints(members), len(members), number)
    for solution in _solutions(model, start, rng):
        number, given = scenario()
        if model._shape == "lists":
            lists = solution[: model.units]
            starts = [0, *itertools.accumulate(map(len, lists))]
            flat = ints(list(itertools.chain.from_iterable(lists)))
            yield (lists, *given), (flat, ints(starts), len(lists), number)
        else:
            values = [None if value < 0 or value >= model.units else value for value in solution]
            codes = [-1 if value is None else value for value in values]
            yield (values, *given), (ints(codes), None, len(codes), number)


def _cost(call: Callable[..., Any], arguments: Iterable[Any]) -> float | None:
    """What Python answers; None where that is no cost (`checked_cost` in cost_function.hpp)."""
    fresh = (list(argument) if isinstance(argument, list) else argument for argument in arguments)
    try:
        value = float(call(*fresh))
    except Exception:
        return None
    return value if math.isfinite(value) else None


def _same(a: float, b: float) -> bool:
    return a == b or abs(a - b) <= _TOLERANCE * max(1.0, abs(a), abs(b))


@dataclasses.dataclass
class _Comparison:
    asked: float = 0.0
    difference: str = ""


def _compare(
    model: Any, function: Function, native: NativeCost, start: Any, seconds: float, least: int = 20
) -> _Comparison:
    """The copy against the Python function, for so long, and on `least` costs at least."""
    copy = _SIGNATURES[function.kind](native.address)
    rng = random.Random(0)
    end = time.perf_counter() + seconds
    answered = asked = 0
    if function.kind == "distance" and not model.items:
        return _Comparison()
    for count, (arguments, given) in enumerate(_questions(model, function, start, rng)):
        if count >= least and time.perf_counter() > end:
            break
        cost, value = _cost(function.call, arguments), copy(*given, native.data)
        answered += cost is not None
        if math.isfinite(value) and (cost is None or not _same(cost, value)):
            arguments, cost, value = _smallest(function, copy, native.data, arguments, given, cost, value)
            shown = ", ".join(map(reprlib.repr, arguments))
            said = "raises, or has no cost" if cost is None else f"is {cost!r}"
            return _Comparison(difference=f"fn({shown}) {said} and the copy's answer is {value!r}")
        asked += cost is not None and not math.isfinite(value)
    return _Comparison(asked=asked / answered if answered else 0.0)


def _smallest(
    function: Function,
    copy: Any,
    data: int,
    arguments: tuple,
    given: tuple,
    cost: float | None,
    value: float,
) -> tuple[tuple, float | None, float]:
    """The same difference with as few members as it goes."""
    if function.kind != "unit":
        return arguments, cost, value
    unit, members, *scenario = arguments
    i = 0
    for _ in range(500):
        if i >= len(members):
            break
        fewer = members[:i] + members[i + 1 :]
        want = _cost(function.call, (unit, fewer, *scenario))
        got = copy(unit, (ctypes.c_int * max(len(fewer), 1))(*fewer), len(fewer), given[3], data)
        if math.isfinite(got) and (want is None or not _same(want, got)):
            members, cost, value = fewer, want, got
        else:
            i += 1
    return (unit, members, *scenario), cost, value


# ---------------------------------------------------------------------------
# A model
# ---------------------------------------------------------------------------


def _functions(model: Any) -> list[tuple[str, Function, Any]]:
    """The functions of a model: name, function, and what its ``native=`` says (None for batch=True)."""
    found = [
        (c.name, Function(c.fn, c.scope, c.per_scenario), None if c.batch else c.native) for c in model.constraints
    ]
    native = checked_native(model.native_distance, "native_distance")  # it can have been set since
    if model.distance is not None:
        found.append((_DISTANCE, Function(model.distance, "distance"), native))
    elif isinstance(native, NativeCost):
        raise ValueError("native_distance is the compiled copy of distance, and the model has no distance")
    for name, function, native in found:
        form = getattr(native, "form", None)
        if form not in (None, function.kind):  # called with other arguments, it would read where nothing is
            raise ValueError(
                f"{name}: {native.name} is the copy of a {form} function, and this is a {function.kind} one"
            )
    return found


def prepare(model: Any, compile: bool | None, config: Any, start: Any) -> CompileReport:
    """How the functions of a model run in the solve that begins: ``compile`` and ``config`` are its."""
    if compile is not None and not isinstance(compile, bool):
        raise TypeError(f"compile must be True, False or None (where it is worth it), not {compile!r}")
    stop, starts = config.stop, config.run.parallel_solver_count
    seconds = stop.time_limit_seconds
    needed = compile is True or compile is None and starts > 1
    worth = compile is None and seconds >= _SHORTEST and not 0 < stop.step_limit < _FEWEST
    began = time.perf_counter()
    report = compile_model(model, automatic=needed or worth, start=start, seconds=math.inf if needed else seconds)
    left = _left_in_python(model, report)
    if needed:
        if not compile:  # the starts share what a distance in Python has answered before they begin
            left = [function for function in left if function.name != _DISTANCE]
        if left:
            what = "compile=True" if compile else f"parallel_solver_count={starts}"
            raise ValueError(
                f"{what} takes a model whose functions are all compiled, and these are not:\n"
                + "\n".join(f"- {function.name}: {function}" for function in left)
            )
        # The solve has waited for the compiler however long it took: its time limit begins now.
        waited = time.perf_counter() - began
        config._set_started_at_ns(config._started_at_ns() + int(waited * 1e9))
    elif worth and left:
        _warn(left, report.obstacle)
    for function in report.functions:
        if function.native is None and function.name in _copies(model):
            _say(f"{function.name}: {function.reason}. Python is used", RuntimeWarning)
    return report


def _copies(model: Any) -> dict[str, NativeCost]:
    """The copies that the caller gave."""
    return {
        name: native
        for name, _, native in _functions(model)
        if not (native is None or native is False or native == "auto")
    }


def _left_in_python(model: Any, report: CompileReport) -> list[CompiledFunction]:
    """The functions without a copy that nobody said should have none."""
    automatic = {name for name, _, native in _functions(model) if native == "auto"}
    return [function for function in report.functions if function.native is None and function.name in automatic]


def compile_model(model: Any, *, automatic: bool = True, start: Any = None, seconds: float = math.inf) -> CompileReport:
    """The copies of a model's functions, the caller's (``native=``) and compiled ones, compared with Python.

    ``automatic``: whether to compile. ``start`` is the initial solution as the engine has it. It takes no
    longer than ``seconds``, apart from the Python calls of the comparison: a copy that is not there by then is
    not used.
    """
    began = time.perf_counter()
    functions, copies = _functions(model), _copies(model)
    found: dict[str, CompiledFunction] = {}
    todo = []
    for name, function, native in functions:
        if name in copies:
            found[name] = CompiledFunction(name, copies[name])
        elif native is None:
            found[name] = CompiledFunction(name, reason="a batch=True function has no copy")
        elif native is False or not automatic:
            found[name] = CompiledFunction(
                name, reason="native=False" if native is False else "nothing is compiled for this solve"
            )
        else:
            todo.append((name, function))
    source, obstacle = None, ""
    if todo:
        made, source, obstacle = _compiled(model, todo, began, seconds)
        found.update(made)
    share = min(0.05 * seconds, _COMPARING) / max(len(functions), 1)
    for name, function, _ in functions:
        row = found[name]
        if row.native is None:
            continue
        compared = _compare(model, function, row.native, start, share)
        file = getattr(getattr(function.call, "__code__", None), "co_filename", "")
        line = getattr(getattr(function.call, "__code__", None), "co_firstlineno", None)
        if compared.difference:
            found[name] = CompiledFunction(name, None, f"its copy is wrong: {compared.difference}", file, line)
        elif compared.asked > _MOST_ASKED:
            reason = f"its copy has no answer for {compared.asked:.0%} of the costs (ints past 64 bits, or exceptions)"
            found[name] = CompiledFunction(name, None, reason, file, line)
        else:
            found[name] = dataclasses.replace(row, asked=compared.asked)
    return CompileReport(tuple(found[name] for name, _, _ in functions), source, obstacle)


def _compiled(
    model: Any, todo: list[tuple[str, Function]], began: float, seconds: float
) -> tuple[dict[str, CompiledFunction], Path | None, str]:
    """The functions translated, compiled and loaded; the C++ file; and what kept all of them in Python."""
    from ._compiler import translate, where  # when it is needed: `import optimaru.modeling` is short without it

    found: dict[str, CompiledFunction] = {}

    def none(obstacle: str, source: Path | None = None) -> tuple[dict[str, CompiledFunction], Path | None, str]:
        return {**{name: CompiledFunction(name, reason=obstacle) for name, _ in todo}, **found}, source, obstacle

    missing = _missing_tools()
    if missing:
        return none(missing)
    shape = Shape(model.units, model.items, model._shape == "lists", model.allow_unassigned, model.scenarios)
    made = translate([function for _, function in todo], shape, began + _READING * seconds)
    for (name, function), refused in zip(todo, made.refused):
        if refused is not None:
            file = getattr(getattr(function.call, "__code__", None), "co_filename", "")
            found[name] = CompiledFunction(name, None, refused.message, file, where(refused))
    if len(found) == len(todo):
        return found, None, ""
    try:
        library = _library(made.text)
    except OSError as error:  # no place for it
        return none(str(error))
    if not library.wait(min(began + _WAITING * seconds - time.perf_counter(), _LONGEST)):
        return none(
            "the compiler takes longer than this solve waits for it; the next solve has what it makes", library.path
        )
    if library.handle is None:
        if isinstance(library.error, CompileError):
            return none(
                f"the C++ written for this model does not compile, a fault of optimaru's: {library.path}", library.path
            )
        return none(str(library.error), library.path)
    block = made.data.block()
    keep = (library.handle, block, list(made.slots.values()))
    for (name, _), function in zip(todo, made.names):
        if function is not None:
            address = ctypes.cast(library.handle[function], ctypes.c_void_p).value
            found[name] = CompiledFunction(name, NativeCost(name, address, block.buffer_info()[0], keep))
    return found, library.path, ""


# ---------------------------------------------------------------------------
# After the solve, and what is said
# ---------------------------------------------------------------------------


def confirm(model: Any, report: CompileReport, solution: Any, seconds: float = 0.2) -> bool:
    """Whether the copies give the solution the costs that the Python functions do; a warning where one does not."""
    end = time.perf_counter() + seconds
    for name, function, _ in _functions(model):
        native = report[name].native
        if native is None or name == _DISTANCE:
            continue
        copy = _SIGNATURES[function.kind](native.address)
        if function.kind == "unit":
            count = sum(map(bool, _members(model, solution)))
        else:
            count = 1
        for arguments, given in itertools.islice(_questions(model, function, solution, random.Random(0)), count):
            cost, value = _cost(function.call, arguments), copy(*given, native.data)
            if cost is not None and math.isfinite(value) and not _same(cost, value):
                shown = ", ".join(map(reprlib.repr, arguments))
                _say(
                    f"{name}: fn({shown}) is {cost!r}, and its compiled copy says {value!r}: the search went by the "
                    "copy. Solve with compile=False, or native=False on the constraint",
                    RuntimeWarning,
                )
                return False
            if time.perf_counter() > end:
                break
    return True


#: The warnings there were. Python's own list of them is emptied by every change of a filter, which
#: `translate` makes for a while.
_said: set[tuple[str, str, int]] = set()


def _say(message: str, category: type[Warning], file: str = "", line: int = 0) -> None:
    """A warning at a line of the caller's: this one, or where the solve was called."""
    if not file:
        frame = sys._getframe(1)
        while frame.f_back is not None and frame.f_globals.get("__name__", "").partition(".")[0] in (
            "optimaru",
            "contextlib",
        ):
            frame = frame.f_back
        file, line = frame.f_code.co_filename, frame.f_lineno
    if (message, file, line) not in _said or _each_time(message, category):
        _said.add((message, file, line))
        warnings.warn_explicit(message, category, file, line)


def _each_time(message: str, category: type[Warning]) -> bool:
    """Whether the filters ask for a warning each time, or for an exception, and not for the first one of a line."""
    for action, text, kind, _, _ in warnings.filters:
        if issubclass(category, kind) and (text is None or text.match(message)):
            return action in ("always", "all", "error")
    return False


def _warn(functions: Sequence[CompiledFunction], obstacle: str) -> None:
    """Says that these stay in Python, at the lines that keep them there."""
    if obstacle and sys.platform != "win32":  # where nothing can be done about it
        _say(
            f"the functions of this model run in Python, many times slower than compiled: {obstacle}",
            NotCompiledWarning,
        )
    for function in functions:
        if function.reason != obstacle:
            message = f"`{function.name}` runs in Python, many times slower than compiled: {function.reason}"
            _say(message, NotCompiledWarning, function.file if function.line else "", function.line or 0)
