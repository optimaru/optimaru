"""Cost functions of a model in C++: `build_costs` compiles and loads them, with the data they read.

::

    // costs.cpp
    OPTIMARU_COST(capacity, vehicle, visits, data) {
        double load = 0;
        for (int visit : visits) load += data.demand[visit];
        return std::max(0.0, load - data.capacity);
    }

    costs = om.build_costs("costs.cpp", data={"demand": demand, "capacity": 40})

    @model.constraint(level="hard", native=costs["capacity"])
    def capacity(vehicle, visits):
        return max(0, sum(demand[v] for v in visits) - 40)

``cpp/modeling/cost_library.hpp`` is the C++ side: the macros that make a cost and the arrays of its data.

**The data in C.** A cost gets the address of one struct. Its members are the entries of ``data=``, in
their order, each aligned as C does it:

- a bool, an int or a float is a ``bool`` (one byte), a ``long long`` or a ``double``;
- numbers, in a list, a tuple, a range or an array, are ``{const T* data; long long size;}``, which C++ reads
  as ``optimaru::Array<T>``;
- an array with two dimensions is ``{const T* data; long long rows; long long cols;}``, one row after the other:
  ``optimaru::Table<T>``;
- a list of rows, of any lengths, is ``{const T* data; const long long* starts; long long rows;}``, and row ``r`` is
  ``data[starts[r]]`` to ``data[starts[r + 1] - 1]``: ``optimaru::Rows<T>``.

``T`` is ``double`` when one of the numbers is a float, ``bool`` when all are bools, and ``long long``
otherwise. An array of numpy's has its own: float64, int64, bool, or int32, which is ``int``.

**A library that another tool made**, in any language, exports a cost under its plain name, as a C function of
one of these forms. `load_costs` gives it the same struct::

    // fn(unit, members), or fn(unit, members, scenario): the number of the scenario, 0 without a risk
    double cost(int unit, const int* members, int count, int scenario, const void* data);
    // scope="global": the value of each entity (-1: None) with starts NULL, or the lists, of which
    // list l is members[starts[l]] to members[starts[l + 1] - 1]
    double cost(const int* members, const int* starts, int count, int scenario, const void* data);
    // distance=
    double distance(int a, int b, const void* data);

It returns NaN where it has no answer, and the Python function is asked for that one. It can also export
``const char* optimaru_costs_layout(void)``, the types and names of the struct as C++ has them:
``"Array<long long> demand; long long capacity"``. The data is then compared with it, as it is for a library of
`build_costs`; without it the types are the caller's to get right.
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import re
import reprlib
import threading
from array import array
from collections.abc import Mapping, Sequence, Set
from itertools import accumulate, chain, pairwise
from pathlib import Path
from typing import Any, NamedTuple

from .._native import _cache, compile_library, open_library, refuse_windows
from ._native_cost import NativeCost

__all__ = ["CostLibrary", "build_costs", "load_costs"]


# ---------------------------------------------------------------------------
# The data
# ---------------------------------------------------------------------------


class _Array(ctypes.Structure):
    _fields_ = [("data", ctypes.c_void_p), ("size", ctypes.c_longlong)]


class _Table(ctypes.Structure):
    _fields_ = [("data", ctypes.c_void_p), ("rows", ctypes.c_longlong), ("cols", ctypes.c_longlong)]


class _Rows(ctypes.Structure):
    _fields_ = [("data", ctypes.c_void_p), ("starts", ctypes.c_void_p), ("rows", ctypes.c_longlong)]


#: The types of a number in C++, each of which holds the numbers of those before it, and their codes in `array`.
_NUMBERS = {"bool": "B", "int": "i", "long long": "q", "double": "d"}
#: The type of an array's numbers, by their format in the buffer protocol and their size in bytes.
_FORMATS = {
    ("?", 1): "bool",
    ("i", 4): "int",
    ("l", 4): "int",
    ("l", 8): "long long",
    ("q", 8): "long long",
    ("d", 8): "double",
}

#: What no member of the struct can be called: the words of C++, up to C++20, and the name of the struct.
_TAKEN = frozenset(
    """alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t char32_t class
    compl concept const consteval constexpr constinit const_cast continue co_await co_return co_yield decltype default
    delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long
    mutable namespace new noexcept not not_eq nullptr operator or or_eq private protected public register
    reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this
    thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while xor
    xor_eq Data""".split()
)

#: What to give in place of a value that is no number.
_INSTEAD = (
    (type(None), "a number that stands for it, such as -1"),
    (str, "a number for each name, such as its place in a list of them"),
    (Mapping, "a list with the value of 0 first, [d[i] for i in range(n)]"),
    (Set, "a list, sorted(...)"),
    (object, "a bool, an int or a float, a list of them, or a list of such lists"),
)


class _Entry(NamedTuple):
    """An entry of ``data=``, copied."""

    shape: str  #: the class it is in C++, Array, Table or Rows, and "" for a number
    number: str  #: one of `_NUMBERS`
    values: array  #: all its numbers, row after row
    starts: array = array("q")  #: where each row starts among them, and where the last one ends
    cols: int = 0

    @property
    def type(self) -> str:
        return f"{self.shape}<{self.number}>" if self.shape else self.number

    def as_type(self, wanted: str) -> _Entry | None:
        """The entry as the type a library was built for, None when that does not hold it.

        The type of a list follows from what is in it: floats can all happen to be whole numbers, and an
        empty list may be of any type. Rows of one length are also a table, and a table is also rows.
        """
        shape, _, number = wanted.rstrip(">").rpartition("<")
        numbers = list(_NUMBERS)
        if number not in numbers or (self.values and numbers.index(number) < numbers.index(self.number)):
            return None
        starts, cols = self.starts, self.cols
        if self.shape == "Array" and shape in ("Table", "Rows") and not self.values:
            starts = array("q", [0])
        elif (self.shape, shape) == ("Rows", "Table"):
            lengths = {end - start for start, end in pairwise(starts)}
            if len(lengths) != 1:
                return None
            (cols,) = lengths
        elif shape != self.shape and (self.shape, shape) != ("Table", "Rows"):
            return None
        return _Entry(shape, number, array(_NUMBERS[number], self.values), starts, cols)

    def in_c(self) -> Any:
        """The member of the struct, which points into this entry."""
        address, size = self.values.buffer_info()
        starts, ends = self.starts.buffer_info()
        if self.shape == "Array":
            return _Array(address, size)
        if self.shape == "Table":
            return _Table(address, ends - 1, self.cols)
        if self.shape == "Rows":
            return _Rows(address, starts, ends - 1)
        kinds = {"bool": ctypes.c_bool, "int": ctypes.c_int, "long long": ctypes.c_longlong, "double": ctypes.c_double}
        return kinds[self.number](self.values[0])


def _entries(data: Mapping[str, Any] | None) -> dict[str, _Entry]:
    """``data=``, checked and copied."""
    if data is None:
        return {}
    if not isinstance(data, Mapping):
        raise TypeError(f"data takes a dict, the names and values that the C++ reads, not {type(data).__name__}")
    for name in data:
        if not isinstance(name, str) or not re.fullmatch("[A-Za-z_][A-Za-z0-9_]*", name) or name in _TAKEN:
            raise ValueError(
                f"data has an entry {name!r}, which is no name in C++: take letters, digits and _, "
                "not a digit first and not a word of the language"
            )
    return {name: _entry(f"data[{name!r}]", value) for name, value in data.items()}


def _entry(label: str, value: Any) -> _Entry:
    if not _is_row(value):
        return _Entry("", *_packed(label, [[_number(label, value)]]))
    if not isinstance(value, (list, tuple, range)):
        return _array_entry(label, value)
    if not len(value) or not _is_row(value[0]):
        return _Entry("Array", *_packed(label, [_row(label, value)]))
    rows = [_row(f"{label}[{r}]", row) for r, row in enumerate(value)]
    return _Entry("Rows", *_packed(label, rows), array("q", accumulate(map(len, rows), initial=0)))


def _array_entry(label: str, value: Any) -> _Entry:
    """An array that knows the type of its numbers: one of numpy, which need not be there, or of `array`."""
    try:
        view = memoryview(value)
        number = _FORMATS[view.format, view.itemsize]
    except (TypeError, ValueError, KeyError):
        numbers = getattr(value, "dtype", getattr(value, "typecode", "objects"))
        raise TypeError(
            f"{label} is of the type {type(value).__name__}, of {numbers}: give an array of float64, int64, int32 or "
            "bool, or a list (.tolist())"
        ) from None
    if view.ndim > 2:
        raise ValueError(
            f"{label} has {view.ndim} dimensions, and C++ reads one or two: "
            ".reshape(-1, columns) puts its tables one below the other"
        )
    values = array(_NUMBERS[number])
    values.frombytes(view.tobytes())  # row after row, whatever the order in memory
    if view.ndim == 1:
        return _Entry("Array", number, values)
    rows, cols = view.shape
    return _Entry("Table", number, values, array("q", (row * cols for row in range(rows + 1))), cols)


def _is_row(value: Any) -> bool:
    return isinstance(value, (list, tuple, range, array)) or getattr(value, "ndim", 0) > 0


def _row(label: str, row: Any) -> Sequence[float]:
    """The numbers of a row, each a bool, an int or a float."""
    if not _is_row(row):
        raise TypeError(f"{label} is {reprlib.repr(row)}, among rows: give a list of rows or a list of numbers")
    values = row if isinstance(row, (list, tuple, range)) else row.tolist()
    if set(map(type, values)) <= {bool, int, float}:
        return values
    return [_number(f"{label}[{i}]", value) for i, value in enumerate(values)]


def _number(label: str, value: Any) -> float:
    if getattr(value, "shape", None) == ():  # one of numpy's
        value = value.item()
    for kind in (bool, int, float):
        if isinstance(value, kind):
            return kind(value)
    instead = next(instead for kind, instead in _INSTEAD if isinstance(value, kind))
    raise TypeError(f"{label} is {reprlib.repr(value)}, which is no number for C++: give {instead}")


def _packed(label: str, rows: Sequence[Sequence[float]]) -> tuple[str, array]:
    """The type that holds all the numbers, and the numbers in it."""
    kinds = set(map(type, chain.from_iterable(rows)))
    number = "double" if float in kinds else "bool" if kinds == {bool} else "long long"
    try:
        return number, array(_NUMBERS[number], chain.from_iterable(rows))
    except OverflowError:
        largest = max((value for value in chain.from_iterable(rows) if isinstance(value, int)), key=abs)
        raise ValueError(
            f"{label} has {reprlib.repr(largest)}, which does not fit in 64 bits: "
            "give a float, float('inf') where it stands for no limit"
        ) from None


# ---------------------------------------------------------------------------
# What a library is compiled for
# ---------------------------------------------------------------------------


def _layout(entries: Mapping[str, _Entry]) -> str:
    """The types and names of the entries, the text that a library carries."""
    return "; ".join(f"{entry.type} {name}" for name, entry in entries.items())


def _header(entries: Mapping[str, _Entry]) -> Path:
    """The header a source is compiled with. Its name follows its content: data of the same types is no new command."""
    members = "".join(
        f"    {'optimaru::' if entry.shape else ''}{entry.type} {name};\n" for name, entry in entries.items()
    )
    text = f"""\
// Written by optimaru.modeling.build_costs, which has it included before the source of a cost library.
#ifndef OPTIMARU_COST_DATA_HPP
#define OPTIMARU_COST_DATA_HPP

#include "{Path(__file__).resolve().parent / "cpp" / "modeling" / "cost_library.hpp"}"

// The entries of data=.
struct Data {{
{members}}};

OPTIMARU_COST_LIBRARY("{_layout(entries)}")

#endif
"""
    header = _cache() / f"cost_data-{hashlib.sha256(text.encode()).hexdigest()[:20]}.hpp"
    if not header.exists():
        written = header.with_name(f".{header.name}-{os.getpid()}-{threading.get_ident()}")
        written.write_text(text, encoding="utf-8")
        written.replace(header)  # whole, for a compiler that another process has started
    return header


def _fitted(path: Path, entries: dict[str, _Entry], layout: str) -> dict[str, _Entry]:
    """The entries in the order and the types of the library at ``path``; ValueError with all that differs."""
    built = {}
    for member in filter(None, map(str.strip, layout.split(";"))):
        type_, _, name = member.rpartition(" ")
        built[name] = type_.strip()
    wrong = [f"it has no {name}" for name in entries if name not in built]
    fitted = {}
    for name, type_ in built.items():
        entry = entries.get(name)
        if entry is None:
            wrong.append(f"it reads {name}, {type_}")
        elif (fitting := entry.as_type(type_)) is None:
            wrong.append(f"{name} is {type_} in it and {entry.type} in data=")
        else:
            fitted[name] = fitting
    if wrong:
        raise ValueError(
            f"{path} was built for other data: {', '.join(wrong)}. "
            "Build it again with this data, or give data of the names and types it was built for"
        )
    return fitted


# ---------------------------------------------------------------------------
# The library
# ---------------------------------------------------------------------------


def _address(library: ctypes.CDLL, function: str) -> int | None:
    try:
        return ctypes.cast(library[function], ctypes.c_void_p).value
    except AttributeError:
        return None


def _text(library: ctypes.CDLL, function: str) -> str | None:
    """What a function of the library without arguments says, None when the library does not export it."""
    try:
        say = library[function]
    except AttributeError:
        return None
    say.restype = ctypes.c_char_p
    said = say()
    return None if said is None else said.decode(errors="replace")


class CostLibrary:
    """Costs in C++ and the data they read: what `build_costs` and `load_costs` return.

    ``costs["capacity"]`` is one of the costs, for the ``native=`` of a constraint. The data is a
    copy, which stays as it is and lives as long as this object or one of its costs. For other data
    of the same types, `load_costs` with `path` needs no compiler.
    """

    path: Path
    """The file of the library."""
    handle: ctypes.CDLL
    """The library itself, for functions of your own that the source exports
    (``extern "C" OPTIMARU_COST_EXPORT``)."""

    def __init__(self, path: Path, handle: ctypes.CDLL, entries: dict[str, _Entry]) -> None:
        self.path = path
        self.handle = handle
        self._entries = entries
        members = [entry.in_c() for entry in entries.values()]
        fields = [(f"member{i}", type(member)) for i, member in enumerate(members)]
        self._data = type("Data", (ctypes.Structure,), {"_fields_": fields})(*members)

    __iter__ = None  # a library does not list its costs

    def __getitem__(self, name: str) -> NativeCost:
        address, form = _address(self.handle, f"optimaru_cost_{name}"), "unit"
        if address is None:
            form = None
            address = _address(self.handle, name)  # the plain name, as another tool exports it
            if address == _address(ctypes.CDLL(None), name):  # "time": the C library's is found through any other
                address = None
        if address is None:
            raise KeyError(
                f"{self.path} has no cost {name!r}: in C++, OPTIMARU_COST({name}, unit, members, data) {{ ... }} makes "
                "one, and another tool exports a C function of that name"
            )
        return NativeCost(name, address, ctypes.addressof(self._data), keep=self, form=form)

    def last_error(self) -> str:
        """Why the last cost that was NaN had no value: the index out of range, the exception. "" when none was.

        It is about what this thread asked the library for, and only a library of `build_costs` says it.
        """
        return _text(self.handle, "optimaru_costs_error") or ""

    def __deepcopy__(self, memo: dict) -> CostLibrary:
        return self  # a copy of a cost has the addresses of this one's data

    def __repr__(self) -> str:
        return f"<CostLibrary {self.path} for {_layout(self._entries) or 'no data'}>"


def build_costs(
    source: str | Path,
    *,
    data: Mapping[str, Any] | None = None,
    output: str | Path | None = None,
    compiler: str | None = None,
    flags: Sequence[str] = (),
) -> CostLibrary:
    """Compile cost functions from their C++ source and load them.

    ``data`` is what they read, by name: bools, ints and floats, lists and arrays of these, and
    lists of rows or arrays with two dimensions. It is copied. In C++ the entry ``"demand"`` is
    ``data.demand[visit]``, the rows ``"minutes"`` are ``data.minutes[a][b]``, a whole number is a
    ``long long`` and a float a ``double``.

    The library is kept in this user's cache (`optimaru/native` in the system's cache directory,
    or ``$OPTIMARU_NATIVE_CACHE``) and compiled again only when the source or its path, a flag, the
    compiler, or a name, a type or the order in the data changes. ``output`` is a file to copy it to as well, for a program
    that takes it with `load_costs`.

    ``compiler`` is the compiler's command, by default ``$CXX`` or ``c++``. ``flags`` follow this
    package's own (``-std=c++17 -O3 -DNDEBUG -ffp-contract=off -Werror=float-conversion``: a float
    that would lose its fraction in a whole number is an error) and can add to them (``-I``,
    ``-DOPTIMARU_COST_UNCHECKED`` for no check of an index) or take them back (``-O0 -g``).

    Raises `CompileError` with the compiler's messages, `CompilerNotFoundError`, and TypeError or
    ValueError for an entry of the data that C++ cannot read.
    """
    refuse_windows()
    entries = _entries(data)
    own = [
        "-ffp-contract=off",  # a product is rounded before it is added to something, as in Python
        "-Werror=return-type",  # a body that ends without a return would run into what follows it
        "-Werror=float-conversion",  # nor does a sum in a whole number drop the fractions of floats
        "-include",
        str(_header(entries)),
    ]
    path = compile_library(
        Path(source).expanduser(),
        [*own, *flags],
        compiler=compiler,
        output=None if output is None else Path(output),
    )
    return CostLibrary(path, open_library(path), entries)


def load_costs(path: str | Path, *, data: Mapping[str, Any] | None = None) -> CostLibrary:
    """Load cost functions that were compiled before, here or on a machine like this one, or by another tool.

    ``data`` has the names and types that the library was built for; a ValueError says where it
    does not. Ints are taken for floats, rows of one length for a table, a table for rows, and an
    empty list for any. Loading a library runs code in it, so load only files you trust. Raises OSError when
    the file cannot be loaded, and RuntimeError when this process has loaded another library from there.
    """
    from ..moves import _SOURCES  # when it is needed: optimaru.modeling is imported without it

    refuse_windows()
    path = Path(path).expanduser()
    if path.suffix in _SOURCES:
        raise ValueError(f"{path} is C++ source: build_costs compiles it and loads the library")
    entries = _entries(data)
    handle = open_library(path)
    layout = _text(handle, "optimaru_costs_layout")
    if layout is not None:
        entries = _fitted(path, entries, layout)
    return CostLibrary(path.resolve(), handle, entries)
