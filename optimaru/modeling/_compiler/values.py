"""What the compiler knows of a value: what it can be, and the C++ that computes it.

A value also serves as its type. Its code does not count in a comparison, so two values are equal when their types are.
"""

from __future__ import annotations

import sys
from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from typing import Any

__all__ = [
    "CONTAINERS",
    "NEVER",
    "RAISED",
    "Array",
    "Axis",
    "Closure",
    "Indexed",
    "Items",
    "Keyed",
    "Later",
    "Maybe",
    "Method",
    "Never",
    "Num",
    "Obj",
    "Pool",
    "Stream",
    "Tup",
    "Value",
    "cell_type",
    "scalars",
]


class _Raised:
    def __repr__(self) -> str:
        return "<raises>"


#: In a pool, where Python raised instead of answering.
RAISED = _Raised()


class Pool:
    """The Python objects a value can be, one for every combination of the numbers it depends on, in row-major order."""

    def __init__(
        self, items: Sequence[Any], shape: tuple[int, ...] | None = None, *, literal: bool = False, raises: bool = False
    ) -> None:
        self.items = items
        self.shape = (len(items),) if shape is None else shape
        self.literal = literal  # one object that the function itself spells out: its code may, too
        self.raises = raises  # some are RAISED
        self.optional: int | None = None  # items are None and then the ints from here on
        self.parts: dict[Pool, int] = {}  # of a union: where the items of each begin
        self._flat: Pool | None = None

    @property
    def flat(self) -> Pool:
        """The same objects under a single number, as a variable stores them."""
        if len(self.shape) == 1:
            return self
        if self._flat is None:
            self._flat = Pool(self.items, literal=self.literal, raises=self.raises)
        return self._flat


@dataclass(frozen=True)
class Axis:
    """One of the numbers that select an object of a pool."""

    code: str
    size: int
    length: str = field(compare=False)  # the size, in C++


@dataclass(frozen=True)
class Never:
    """No value: computing it raises, or it is the element of a list that is still empty."""


NEVER = Never()


@dataclass(frozen=True)
class Num:
    kind: str  # "bool", "int" or "float"
    low: int | None = None  # what an int is at least and at most, where that is known
    high: int | None = None
    numpy: bool = False  # one of numpy's scalars, whose sums Python makes in another way
    code: str = field(default="", compare=False)

    @property
    def bounds(self) -> tuple[int, int] | None:
        if self.kind == "bool":
            return 0, 1
        return None if self.low is None or self.high is None else (self.low, self.high)


@dataclass(frozen=True)
class Obj:
    """One object of a pool. A constant has a pool of one."""

    pool: Pool
    axes: tuple[Axis, ...] = field(default=(), compare=False)


@dataclass(frozen=True)
class Maybe:
    """None or a number."""

    number: Num
    code: str = field(default="", compare=False)


@dataclass(frozen=True)
class Tup:
    items: tuple[Value, ...]


@dataclass(frozen=True)
class Items:
    """A list or a tuple in memory."""

    item: Value
    limit: int | None = None  # how many there are at most
    cell: str = ""  # the C++ type of an element
    owned: bool = True  # a List of the function's own; else a View of what does not change
    code: str = field(default="", compare=False)
    fresh: bool = field(default=False, compare=False)  # nobody else has it
    grow: Callable[[Value], None] | None = field(default=None, compare=False)  # tells its holder of a wider type
    like: type = field(default=list, compare=False)  # list or tuple, which are never equal


@dataclass(frozen=True)
class Keyed:
    """A dict, or a set when `value` is None."""

    key: Value
    value: Value | None
    default: Any = None  # what a key that is not there reads as: a Counter's 0, or what a defaultdict calls
    code: str = field(default="", compare=False)
    fresh: bool = field(default=False, compare=False)
    grow: Callable[[Value], None] | None = field(default=None, compare=False)


#: What the function's own lists, tuples, dicts and sets are.
CONTAINERS = (Items, Keyed)


@dataclass(frozen=True)
class Array:
    """A numpy array. Its elements are in memory, or computed where they are used."""

    kind: str  # "bool", "int" or "float"
    dims: int
    sizes: tuple[str, ...] = field(default=(), compare=False)
    at: Callable[..., Num] | None = field(default=None, compare=False)  # the element at places that are there
    limits: tuple[int | None, ...] = field(default=(), compare=False)  # what the sizes are at most
    least: tuple[int, ...] = field(default=(), compare=False)  # and at least
    light: bool = field(default=False, compare=False)  # an element is only read from memory
    code: str = field(default="", compare=False)  # the C++ variable that it is, if it is one
    root: str = field(default="", compare=False)  # the C++ variable that its elements are in, if there is one
    whose: str = field(default="", compare=False)  # who sees it when an element changes; "": nobody, it is new
    unsure: bool = field(default=False, compare=False)  # made of a list: an empty one makes an array of floats

    @property
    def fresh(self) -> bool:
        return bool(self.code) and not self.whose


@dataclass(frozen=True, eq=False)
class Indexed:
    """Elements computed from their index: a range, a slice, zip, a row of the caller's data."""

    size: str
    at: Callable[[str], Value]  # the element at a place that is there
    limit: int | None = None
    least: int = 0  # how many there are for certain
    once: bool = False  # an iterator, which is used up
    live: bool = False  # a view of a dict, which sees what changes in it
    like: type | None = None  # list or tuple, when it is one
    span: tuple[str, str, str] | None = None  # start, stop and step of a range


@dataclass(frozen=True, eq=False)
class Stream:
    """Elements that come one after the other: a generator expression, combinations."""

    run: Callable[[Callable[[Value], None]], None]  # writes the loop around what is done with each
    limit: int | None = None


@dataclass(frozen=True, eq=False)
class Closure:
    """A function defined inside the function."""

    node: Any
    frame: Any
    defaults: Any  # what its parameters are when a call does not say, by name


@dataclass(frozen=True, eq=False)
class Method:
    """A method of one of the function's own lists or dicts that is not called yet."""

    base: Items | Keyed
    name: str


Value = Never | Num | Obj | Maybe | Tup | Items | Keyed | Array | Indexed | Stream | Closure | Method


def cell_type(value: Value) -> str:
    """The C++ type that stores a value."""
    match value:
        case Num(kind="bool"):
            return "bool"
        case Num(kind="float"):
            return "double"
        case Num() | Obj() | Never():
            return "Int"
        case Maybe():
            return f"Maybe<{cell_type(value.number)}>"
        case Tup():
            return f"Tuple<{', '.join(map(cell_type, value.items))}>"
        case Items():
            return f"{'List' if value.owned else 'View'}<{value.cell or cell_type(value.item)}>"
        case Keyed():
            return "Set" if value.value is None else f"Dict<{cell_type(value.value)}>"
        case Array():
            return f"Array<{cell_type(Num(value.kind))}, {value.dims}>"
    raise TypeError(f"no C++ type for {type(value).__name__}")


def scalars(items: Sequence[int], numpy: bool) -> Sequence[Any]:
    """Return ints or bools as they are, or as numpy's own types."""
    if not numpy:
        return items
    kind = sys.modules["numpy"].bool_ if isinstance(items[0], bool) else sys.modules["numpy"].int64
    return [kind(item) for item in items]


class Later:
    """A line that is placed now and filled in later."""

    text = ""

    def __str__(self) -> str:
        return self.text
