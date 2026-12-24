"""The data of the compiled functions: what Python answers for every combination, worked out beforehand.

An expression over the caller's data, the unit and the members needs no translation. Each of its parts
has finitely many values, so Python itself computes it for all of them (an attribute, a comparison of
dates, a dict looked up, a helper called), and the compiled function reads the answer from a table.
"""

from __future__ import annotations

import datetime
import decimal
import enum
import fractions
import itertools
import math
import struct
import time
from array import array
from collections.abc import Callable, Hashable, Iterable, Sequence
from dataclasses import dataclass
from typing import Any

from .flow import Refused
from .values import NEVER, RAISED, Axis, Indexed, Never, Num, Obj, Pool

__all__ = ["FEW", "MOST", "Data", "TooLong", "is_array"]

#: Up to so many combinations are worked out without asking whether there is another way.
FEW = 1 << 16
#: And so many at most.
MOST = 1 << 20
#: The elements of the caller's lists that are read, at most, and about how many of them in a second.
_MOST_ELEMENTS, _ELEMENTS_IN_A_SECOND = 1 << 24, 1e7
#: The numbers of the arrays that are copied for the compiled function, at most.
_MOST_NUMBERS = 1 << 25

_CELLS = {"d": "double", "i": "std::int32_t", "q": "Int", "B": "unsigned char"}
#: What a table has where Python raised (`cell` in cost_runtime.hpp).
_MARKS = {"d": math.nan, "i": -(2**31), "q": -(2**63), "B": 2}
_EXACT = 2**53


class TooLong(Refused):
    """The time for reading the data is over."""


@dataclass(frozen=True)
class Block:
    """numpy's arrays of a pool in one table, each as wide as the longest."""

    name: str  # the table
    kind: str
    bounds: tuple[int, int] | None
    shape: tuple[int, ...]  # of an array, the longest
    lengths: tuple[str, ...]  # the same in C++
    least: tuple[int, ...]  # of the shortest
    sizes: Pool | None = None  # how long each is, when that differs


class Data:
    """Pools of objects, and the numbers and tables that a compiled function finds at its `data` pointer."""

    def __init__(self, deadline: float = math.inf) -> None:
        self.deadline = deadline
        self.slots: dict[str, int | float | array] = {}
        self._made: dict[Hashable, Any] = {}

    def once(self, key: Hashable, make: Callable[[], Any]) -> Any:
        if key not in self._made:
            self._made[key] = make()
        return self._made[key]

    def _take(self, seconds: float) -> None:
        """Before something that takes so long."""
        if time.perf_counter() + seconds > self.deadline:
            raise TooLong("reading its data takes longer than this solve waits for it (compile=True waits)")

    # -- slots ---------------------------------------------------------------------------------------------------------

    def slot(self, key: Hashable, value: int | float | array) -> str:
        """The C++ name of a number or a table. The key and not the value decides, so other data gives the same text."""

        def make() -> str:
            letter = "T" if isinstance(value, array) else "R" if isinstance(value, float) else "N"
            name = f"{letter}{len(self.slots)}"
            self.slots[name] = value
            return name

        return self.once(("slot", key), make)

    def declaration(self, name: str) -> str:
        """The line that gives a slot its name in a compiled function."""
        slot, value = f"slots[{name[1:]}]", self.slots[name]
        if isinstance(value, array):
            cell = _CELLS[value.typecode]
            return f"const {cell}* const {name} = static_cast<const {cell}*>({slot}.table);"
        if isinstance(value, float):
            return f"const double {name} = {slot}.real;"
        return f"const Int {name} = {slot}.integer;"

    def block(self) -> array:
        """The slots as they are in memory. They point into the tables, which have to be kept."""
        packed = array("q")
        for value in self.slots.values():
            if isinstance(value, array):
                packed.append(value.buffer_info()[0])
            else:
                packed.frombytes(struct.pack("=d" if isinstance(value, float) else "=q", value))
        return packed

    # -- objects -------------------------------------------------------------------------------------------------------

    def constant(self, item: Any, *, literal: bool = False) -> Obj:
        key = ("literal", type(item), repr(item)) if literal else ("constant", id(item))
        return Obj(self.once(key, lambda: Pool([item], (), literal=literal)))

    def axis(self, code: str, key: Hashable, size: int) -> Axis:
        return Axis(code, size, self.slot(("size", key), size))

    def optional(self, low: int, high: int) -> Pool:
        """None, or an int of a range."""

        def make() -> Pool:
            pool = Pool([None, *range(low, high + 1)])
            pool.optional = low
            return pool

        return self.once(("optional", low, high), make)

    def union(self, a: Pool, b: Pool) -> Pool:
        a, b = a.flat, b.flat
        if a is b or b in a.parts:
            return a
        if a in b.parts:
            return b

        def make() -> Pool:
            pool = Pool([*a.items, *b.items], raises=a.raises or b.raises)
            shifted = {part: start + len(a.items) for part, start in {b: 0, **b.parts}.items()}
            pool.parts = {**shifted, a: 0, **a.parts}
            return pool

        return self.once(("union", a, b), make)

    def variable(self, pool: Pool, code: str) -> Obj:
        """The object whose number is kept in `code`."""
        pool = pool.flat
        return Obj(pool, (self.axis(code, pool, len(pool.items)),))

    def index(self, value: Obj, *, checked: bool = False) -> str:
        """The number of the object; `checked`: Python would have computed it here, so what it raises counts here."""
        code = ""
        for axis in value.axes:
            code = f"({code} * {axis.length} + {axis.code})" if code else axis.code
        if not code:
            return "Int{0}"
        if checked and value.pool.raises:
            numbers = [RAISED if item is RAISED else i for i, item in enumerate(value.pool.items)]
            return f"cell({self._table(('there', value.pool), numbers)}[{code}])"
        return code

    # -- what Python answers -------------------------------------------------------------------------------------------

    def apply(self, key: Hashable, function: Callable[..., Any], *operands: Obj, most: int = MOST) -> Obj | Never:
        """`function` of every combination of the operands. Two that depend on the same number go together."""
        axes = _axes(operands)
        if _count(axes) > FEW:
            operands = tuple(self.compact(operand) for operand in operands)
            axes = _axes(operands)
        if _count(axes) > most:
            raise Refused(f"it depends on {_count(axes):,} combinations")
        places = tuple(tuple(axes.index(axis) for axis in operand.axes) for operand in operands)

        def make() -> Pool | None:
            items = self._run(function, operands, axes)
            raised = sum(item is RAISED for item in items)
            literal = all(operand.pool.literal for operand in operands)
            pool = Pool(items, tuple(axis.size for axis in axes), literal=literal, raises=raised > 0)
            return pool if raised < len(items) else None

        pool = self.once((key, places, *(operand.pool for operand in operands)), make)
        return NEVER if pool is None else Obj(pool, axes)

    def _run(self, function: Callable[..., Any], operands: tuple[Obj, ...], axes: tuple[Axis, ...]) -> list[Any]:
        if not operands:
            return [_answer(function, ())]
        columns = [_spread(operand, axes) for operand in operands]
        careful = any(operand.pool.raises for operand in operands)
        results: list[Any] = []
        for start in range(0, _count(axes), 2048):
            self._take(0.0)
            chunk = [column[start : start + 2048] for column in columns]
            if not careful:
                try:
                    results += list(map(function, *chunk))
                    continue
                except Exception:
                    pass  # one of them raises: which?
            results += [_answer(function, arguments) for arguments in zip(*chunk)]
        return results

    def compact(self, value: Obj) -> Obj:
        """The same object by its number among the different ones, when that says much less."""

        def make() -> tuple[Pool, list[int]] | None:
            numbers: dict[Hashable, int] = {}
            places = [numbers.setdefault(_identity(item), len(numbers)) for item in value.pool.items]
            if 2 * len(numbers) > len(places):
                return None
            first = dict(zip(reversed(places), reversed(value.pool.items)))
            return Pool([first[i] for i in range(len(numbers))]), places

        made = self.once(("compact", value.pool), make) if len(value.pool.items) > 16 else None
        if made is None:
            return value
        pool, places = made
        table = self._table(("places", value.pool), places)
        return self.variable(pool, f"Int({table}[{self.index(value)}])")

    # -- objects as numbers --------------------------------------------------------------------------------------------

    def number(self, value: Obj) -> Num | None:
        """The object as a number (None raises); None when it can be something else."""
        pool = value.pool
        if pool.optional is not None:
            low, high = pool.optional, pool.optional + len(pool.items) - 2
            code = f"some({self.index(value)})"
            if low != 0:
                code = f"({code} + {self.slot(('low', pool), low)})"
            return Num("int", low, high, code=code)
        made = self.once(("number", pool), lambda: self._numbers(pool))
        if made is None:
            return None
        kind, low, high, numpy, name, raises = made
        code = name
        if value.axes:
            code = f"{name}[{self.index(value)}]"
            code = f"cell({code})" if raises else f"({code} != 0)" if kind == "bool" else code
            code = f"Int({code})" if kind == "int" and not raises else code
        return Num(kind, low, high, numpy, code)

    def _numbers(self, pool: Pool) -> tuple[str, int | None, int | None, bool, str, bool] | None:
        kinds = {_kind(kind) for kind in set(map(type, pool.items))}
        if None in kinds:
            return None
        raises = ("", False) in kinds
        numbers = {(kind, numpy) for kind, numpy in kinds if kind}
        if not numbers:
            return None
        numpy = any(numpy for _, numpy in numbers)
        kind = max((kind for kind, _ in numbers), key=("bool", "int", "float").index)
        if not pool.shape:
            item = pool.items[0]
            if kind == "bool":
                return kind, None, None, numpy, "true" if item else "false", False
            item = float(item) if kind == "float" else int(item)
            if kind == "int" and not -(2**63) < item < 2**63:
                return None
            bounds = (item, item) if kind == "int" else (None, None)
            if pool.literal and math.isfinite(item):
                code = f"Int{{{item}}}" if kind == "int" else f"{item!r}" if item >= 0 else f"({item!r})"
                return kind, *bounds, numpy, code, False
            return kind, *bounds, numpy, self.slot(("number", pool), item), False
        items = pool.items
        if kind == "float" and len(numbers) > 1:
            items = [RAISED if isinstance(item, int) and abs(item) > _EXACT else item for item in items]
            raises = raises or RAISED in items
        low = high = None
        if kind == "int":
            known = [item for item in items if item is not None and item is not RAISED] if raises else items
            low, high = int(min(known)), int(max(known))
            if not -(2**62) < low <= high < 2**62:
                low = high = None
                raises = True
        return kind, low, high, numpy, self._table(("numbers", pool), items, kind), raises

    def _table(self, key: Hashable, items: Iterable[Any], kind: str = "int") -> str:
        """The numbers in memory, with a mark where there is none."""
        items = items if isinstance(items, (list, tuple, range)) else list(items)
        for code in {"bool": "B", "int": "iq", "float": "d"}[kind]:
            mark = _MARKS[code]
            try:
                cells = array(code, items)
            except (TypeError, OverflowError):
                there = [None if item is RAISED else item for item in items]
                if code == "B":
                    there = [None if item is None else bool(item) for item in there]
                elif code == "q":
                    there = [None if item is None or abs(item) >= 2**63 else item for item in there]
                try:
                    cells = array(code, [mark if item is None else item for item in there])
                except OverflowError:
                    continue
                if code == "i" and mark in there:
                    continue
            return self.slot(("table", key), cells)
        raise AssertionError(kind)

    def truth(self, value: Obj) -> bool | str:
        """Whether the object is true: known now, or in C++."""
        answer = self.apply("truth", _truth, value)
        if isinstance(answer, Never):
            return "ask<bool>()"
        return answer.pool.items[0] if not answer.axes else self.number(answer).code

    def rank(self, value: Obj) -> Num | None:
        """A number that orders the objects as Python does; None when it cannot."""

        def make() -> list[int] | None:
            items = value.pool.items
            try:
                order = sorted(range(len(items)), key=items.__getitem__)
                ranks = [0] * len(items)
                for before, after in zip(order, order[1:]):
                    ranks[after] = ranks[before] + (1 if items[before] < items[after] else 0)
            except Exception:
                return None
            return ranks

        ranks = self.once(("ranks", value.pool), make)
        return ranks and self.number(
            Obj(self.once(("rank", value.pool), lambda: Pool(ranks, value.pool.shape)), value.axes)
        )

    def key(self, value: Obj, keys: Pool) -> str:
        """The number of the first object of `keys` that equals the value, as a dict finds it; -1 without one."""

        def make() -> list[Any]:
            try:
                first: dict[Any, int] = {}
                for number, item in enumerate(keys.items):
                    first.setdefault(item, number)
                return [RAISED if item is RAISED else first.get(item, -1) for item in value.pool.items]
            except TypeError as error:
                raise Refused(str(error)) from None

        places = self.once(("key", value.pool, keys), make)
        if value.pool.flat is keys and places == list(range(len(places))):
            return self.index(value)
        if not value.axes:
            return self.slot(("key", value.pool, keys), places[0])
        read = f"{self._table(('keys', value.pool, keys), places)}[{self.index(value)}]"
        return f"cell({read})" if value.pool.raises else f"Int({read})"

    def hash(self, value: Obj) -> str:
        """What hash() of the object is, in C++."""

        def make() -> list[Any]:
            try:
                return [RAISED if item is RAISED else hash(item) for item in value.pool.items]
            except TypeError as error:
                raise Refused(str(error)) from None

        read = f"{self._table(('hashes', value.pool), self.once(('hash', value.pool), make))}[{self.index(value)}]"
        return f"cell({read})" if value.pool.raises else f"Int({read})"

    # -- objects as sequences ------------------------------------------------------------------------------------------

    def rows(self, value: Obj) -> Indexed:
        """The elements of the object: of every object in one table, as wide as the longest."""
        pool = value.pool
        sizes, elements, width = self.once(("rows", pool), lambda: self._rows(pool))
        size = self.number(Obj(sizes, value.axes if sizes.shape == pool.shape else ()))
        if not width:
            return Indexed(size.code, lambda _: NEVER, 0)
        length = self.slot(("width", pool), width)
        least = 0 if sizes.raises else size.low
        return Indexed(size.code, lambda i: Obj(elements, (*value.axes, Axis(i, width, length))), size.high, least)

    def arrays(self, pool: Pool) -> Block | None:
        """The objects as numpy's arrays; None when some are none, or of a type that the compiled function has not."""
        return self.once(("arrays", pool), lambda: self._arrays(pool))

    def _arrays(self, pool: Pool) -> Block | None:
        items = pool.items
        if not all(is_array(item) for item in items):
            return None
        kinds = {_ARRAY_KINDS.get(item.dtype.name) if item.dtype.isnative else None for item in items}
        shapes = {item.shape for item in items}
        dims = {len(shape) for shape in shapes}
        if len(kinds) > 1 or None in kinds or len(dims) > 1 or min(dims) < 1 or len(shapes) > 1 and dims != {1}:
            return None
        kind = kinds.pop()
        shape = tuple(map(max, zip(*shapes)))
        if math.prod(shape) * len(items) > _MOST_NUMBERS:
            raise Refused(f"it reads arrays of {math.prod(shape) * len(items):,} numbers")
        bounds, code = None, {"bool": "B", "int": "q", "float": "d"}[kind]
        if kind == "int":
            filled = [item for item in items if item.size]
            low = min((int(item.min()) for item in filled), default=0)
            high = max((int(item.max()) for item in filled), default=0)
            bounds = (low, high) if -(2**62) < low <= high < 2**62 else None
            code = "i" if -(2**31) < low <= high < 2**31 else "q"
        cells, cell = array(code), {"B": "u1", "i": "i4", "q": "i8", "d": "f8"}[code]
        width = shape[0] * cells.itemsize if len(shapes) > 1 else 0
        for item in items:
            cells.frombytes(item.astype(cell).tobytes().ljust(width, b"\0"))
        name = self.slot(("array", pool), cells)
        lengths = tuple("Int{1}" if size == 1 else self.slot(("length", pool, d), size) for d, size in enumerate(shape))
        sizes = Pool([len(item) for item in items], pool.shape) if len(shapes) > 1 else None
        return Block(name, kind, bounds, shape, lengths, tuple(map(min, zip(*shapes))), sizes)

    def _rows(self, pool: Pool) -> tuple[Pool, Pool, int]:
        rows = []
        if any(hasattr(type(item), "__next__") for item in pool.items):
            raise Refused("an iterator of the caller's is used up by the first who reads it")
        for item in pool.items:
            if item is RAISED or not hasattr(item, "__iter__"):
                rows.append(None)
                continue
            rows.append(item if isinstance(item, (list, tuple)) else list(itertools.islice(item, _MOST_ELEMENTS + 1)))
        there = [row for row in rows if row is not None]
        if not there:
            raise Refused(f"{_named(pool.items[0])} is not something to loop over")
        width = max(map(len, there))
        if width * len(rows) > _MOST_ELEMENTS:
            raise Refused(f"it reads tables of {width * len(rows):,} elements")
        self._take(width * len(rows) / _ELEMENTS_IN_A_SECOND)
        if len(there) == len(rows) and min(map(len, there)) == width:
            sizes = Pool([width], ()) if pool.shape else Pool([width], (), literal=pool.literal)
            return sizes, Pool(list(itertools.chain.from_iterable(rows)), (*pool.shape, width)), width
        filler = [next(row[0] for row in there if row)] * width
        padded = (item for row in rows for item in (*(row or ()), *filler[len(row or ()) :]))
        sizes = Pool([RAISED if row is None else len(row) for row in rows], pool.shape, raises=len(there) < len(rows))
        return sizes, Pool(list(padded), (*pool.shape, width)), width


_ARRAY_KINDS = {"float64": "float", "int64": "int", "bool": "bool"}


def is_array(item: Any) -> bool:
    """Whether an object is one of numpy's arrays (which this package does not import)."""
    return type(item).__name__ == "ndarray" and type(item).__module__ == "numpy"


def _answer(function: Callable[..., Any], arguments: tuple) -> Any:
    if any(argument is RAISED for argument in arguments):
        return RAISED
    try:
        return function(*arguments)
    except Exception:
        return RAISED


def _truth(item: Any) -> bool:
    return bool(item)


def _axes(operands: Iterable[Obj]) -> tuple[Axis, ...]:
    return tuple(dict.fromkeys(axis for operand in operands for axis in operand.axes))


def _count(axes: Iterable[Axis]) -> int:
    return math.prod(axis.size for axis in axes)


def _spread(operand: Obj, axes: tuple[Axis, ...]) -> Sequence[Any]:
    """The operand's object for every combination of the axes."""
    items = operand.pool.items
    if operand.axes == axes:
        return items
    places = [0]
    for axis in axes:
        step, stride = 0, 1
        for own in reversed(operand.axes):
            step += stride if own == axis else 0
            stride *= own.size
        places = [place + step * i for place in places for i in range(axis.size)]
    return [items[place] for place in places]


def _kind(kind: type) -> tuple[str, bool] | None:
    """Which number a type is, and whether it is numpy's; "" for what is not there, None for anything else."""
    if kind in (type(None), type(RAISED)):
        return "", False
    if kind in (bool, int, float):
        return kind.__name__, False
    if issubclass(kind, int) and issubclass(kind, enum.Enum) and kind.__add__ is int.__add__:
        return "int", False
    if kind.__module__ == "numpy":
        found = {"float64": "float", "int64": "int", "bool": "bool", "bool_": "bool"}.get(kind.__name__)
        return found and (found, True)
    return None


_SHOWN_WHOLE = (
    datetime.date,
    datetime.time,
    datetime.timedelta,
    decimal.Decimal,
    fractions.Fraction,
)


def _identity(item: Any) -> Hashable:
    """Equal for two objects only when no Python code tells them apart."""
    kind = type(item)
    if kind in (int, str, bytes, bool, type(None)):
        return kind, item
    if kind is float:
        return kind, item.hex()
    if kind is tuple:
        return kind, *map(_identity, item)
    if kind in _SHOWN_WHOLE or kind is datetime.datetime:
        return kind, repr(item)
    return id(item)


def _named(item: Any) -> str:
    return f"{type(item).__name__} {item!r:.40}"
