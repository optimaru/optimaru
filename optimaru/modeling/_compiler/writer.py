"""The lines of the C++ function that is written, and values, their types and what changes them there."""

from __future__ import annotations

import ast
import contextlib
import dataclasses
import re
from collections.abc import Callable, Iterable, Iterator
from typing import Any

from .arrays import scalars
from .calls import Calls
from .containers import Later
from .flow import Refused
from .tables import FEW
from .values import (
    CONTAINERS,
    NEVER,
    Array,
    Axis,
    Closure,
    Indexed,
    Items,
    Keyed,
    Maybe,
    Method,
    Never,
    Num,
    Obj,
    Pool,
    Stream,
    Tup,
    Value,
    cell_type,
)

__all__ = ["Writer"]

_LONGEST = 1 << 14
_EXACT = 2**53
_WORDS = re.compile(r"[A-Za-z_]\w*")
#: Names and literals whose value stays: slots, temporaries, the places of loops, the arguments.
_STEADY = re.compile(r"[NRT]\d+|[ti]\d+|unit_|members_|scenario_|Int\{-?\d+\}|true|false|[\d.]+(e[+-]?\d+)?")


class Writer(Calls):
    """Lines of C++, and Python's values in them."""

    # -- lines ---------------------------------------------------------------------------------------------------------

    def emit(self, line: str | Later) -> None:
        self.lines.append(line)
        self._written += 1
        if self._written > _LONGEST:
            raise Refused("it becomes too much code")

    def ask(self) -> None:
        self.emit("ask_python();")

    def fresh(self, letter: str = "t") -> str:
        self._count += 1
        return f"{letter}{self._count}"

    @contextlib.contextmanager
    def apart(self) -> Iterator[list[str | Later]]:
        """Collects what is written in it, for a place that may not be run."""
        outer, self.lines = self.lines, []
        inner = self.lines
        try:
            yield inner
        finally:
            self.lines = outer

    @contextlib.contextmanager
    def leaving(self) -> Iterator[str]:
        """What is written in it is left by a `goto` to the end of it."""
        end = self.fresh("end")
        with self.apart() as lines:
            yield end
        if end in self._used_ends:
            lines = ["{", "{", *lines, "}", f"{end}:;", "}"]
        self.lines += lines

    def leave(self, end: str) -> None:
        self._used_ends.add(end)
        self.emit(f"goto {end};")

    # -- what changes while a value is not used yet --------------------------------------------------------------------

    def alters(self, code: str, *, assigned: bool = False) -> None:
        """Notes that the variable `code` begins with is assigned, or that the list or dict in it changes."""
        self._altered.append((re.match(r"\w+", code)[0], assigned))

    def altered(self, start: int, reads: set[str]) -> dict[str, bool]:
        """Which of the variables that some code reads have changed since; whether by assignment."""
        found: dict[str, bool] = {}
        for name, assigned in self._altered[start:]:
            if name in reads:
                found[name] = found.get(name, False) or assigned
        return found

    def reads(self, value: Value) -> set[str]:
        """The names in the code of a value."""
        match value:
            case Num() | Maybe() | Items() | Keyed():
                return set(_WORDS.findall(value.code))
            case Obj():
                return set(_WORDS.findall(" ".join(axis.code for axis in value.axes)))
            case Tup():
                return set().union(*map(self.reads, value.items))
            case Array():
                with self.apart() as lines:
                    self.emit(f"{' '.join(value.sizes)} {value.code} {value.at(*['Int{0}'] * value.dims).code}")
                return set(_WORDS.findall("\n".join(map(str, lines))))
            case Indexed() | Stream():
                run = value.run if isinstance(value, Stream) else lambda body: body(value.at(value.size))
                with self.apart() as lines:
                    run(lambda item: self.emit(" ".join(self.reads(item))))
                return set(_WORDS.findall("\n".join(map(str, lines))))
        return set()

    def in_order(self, steps: Iterable[Callable[[], Value]]) -> list[Value]:
        """The values of parts that Python works out one after the other: a later one can change what an earlier read."""
        values: list[Value] = []
        for step in steps:
            start = len(self._altered)
            with self.apart() as lines:
                value = step()
            values = [self.settled(earlier, start) for earlier in values]
            self.lines += lines
            values.append(value)
        return values

    def settled(self, value: Value, start: int) -> Value:
        """A value from before `start`, kept as it was if its variables have changed since."""
        if start == len(self._altered):
            return value
        if isinstance(value, Tup):
            return Tup(tuple(self.settled(item, start) for item in value.items))
        found = self.altered(start, self.reads(value))
        if not found:
            return value
        if isinstance(value, Array):
            owner = _WORDS.match(value.root)
            if owner is None:
                return self.in_memory(value)
            if found == {owner[0]: False}:
                return value  # it is the same array, which has changed
            raise Refused(f"{self.describe(value)} is changed in the expression that reads it")
        if isinstance(value, CONTAINERS) and value.code in found:
            return self.hold(value) if found[value.code] else value  # else it is the same list, which has changed
        if isinstance(value, (*CONTAINERS, Indexed, Stream)):
            raise Refused(f"{self.describe(value)} is changed in the expression that reads it")
        return self.hold(value)

    # -- types ---------------------------------------------------------------------------------------------------------

    def widen(self, key: Any, value: Value) -> Value:
        """The type of what is kept under `key`, which the value has to fit in."""
        known = self.types.get(key, NEVER)
        wider = self.join(known, value)
        if wider != known:
            times = self._times[key] = self._times.get(key, 0) + 1
            if times > 2:
                wider = self._unbounded(known, wider)
            self._widened = True
            self.types[key] = wider
        return wider

    def _unbounded(self, known: Value, wider: Value) -> Value:
        """`wider` without the bounds that keep growing, as those of a counter do."""
        match known, wider:
            case Num(), Num():
                low = known.low if wider.low == known.low else None
                high = known.high if wider.high == known.high else None
                return dataclasses.replace(wider, low=low, high=high)
            case (Obj(), Obj()) if known != wider and None not in (known.pool.optional, wider.pool.optional):
                return Maybe(Num("int"))
            case Maybe(), Maybe():
                return Maybe(self._unbounded(known.number, wider.number))
            case Tup(), Tup():
                return Tup(tuple(map(self._unbounded, known.items, wider.items)))
            case Items(), Items():
                return dataclasses.replace(wider, item=self._unbounded(known.item, wider.item))
            case Keyed(), Keyed():
                value = wider.value and self._unbounded(known.value, wider.value)
                return dataclasses.replace(wider, key=self._unbounded(known.key, wider.key), value=value)
        return wider

    def join(self, a: Value, b: Value) -> Value:
        """What is one or the other."""
        if isinstance(a, Never) or a == b:
            return b if isinstance(a, Never) else a
        match a, b:
            case _, Never():
                return a
            case Num(), Num():
                kind = max(a.kind, b.kind, key=("bool", "int", "float").index)
                low = high = None
                if kind == "int" and a.bounds and b.bounds:
                    low, high = min(a.bounds[0], b.bounds[0]), max(a.bounds[1], b.bounds[1])
                elif kind == "int":
                    lows, highs = (a.low, b.low), (a.high, b.high)
                    low = None if None in lows else min(lows)
                    high = None if None in highs else max(highs)
                return Num(kind, low, high, a.numpy or b.numpy)
            case ((Obj() | Num() | Maybe()), (Obj() | Num() | Maybe())):
                return self._join_objects(a, b)
            case Tup(), Tup() if len(a.items) == len(b.items):
                return Tup(tuple(map(self.join, a.items, b.items)))
            case (Tup(), Obj()) | (Obj(), Tup()):
                return self._join_tuples(a, b)
            case Items(), Items():
                limit = None if None in (a.limit, b.limit) else max(a.limit, b.limit)
                if a.cell == b.cell and a.item == b.item and not (a.owned or b.owned):
                    return dataclasses.replace(a, limit=limit)
                return Items(self.join(a.item, b.item), limit)
            case (Items(), Obj()) | (Obj(), Items()):
                items, other = (a, b) if isinstance(a, Items) else (b, a)
                rows = self.data.rows(other)
                return self.join(items, Items(self.type_of(rows.at("0")), rows.limit))
            case Keyed(), Keyed() if (a.value is None) == (b.value is None) and a.default == b.default:
                return Keyed(self.join(a.key, b.key), a.value and self.join(a.value, b.value), a.default)
            case (Array(), Obj()) | (Obj(), Array()) if self.is_array(a) and self.is_array(b):
                return self.join(*(self.type_of(self.as_array(value, None)) for value in (a, b)))
        raise Refused(f"it is {self.describe(a)} in one place and {self.describe(b)} in another")

    def _join_objects(self, a: Value, b: Value) -> Value:
        numbers = self.number(a), self.number(b)
        for value, number in ((a, numbers[0]), (b, numbers[1])):
            if number is None and not (isinstance(value, Obj) and self._is_none(value)):
                numbers = None
                break
        if numbers is None:  # objects of some other kind among them
            x, y = self.finite(a), self.finite(b)
            if x is None or y is None:
                raise Refused(f"it is {self.describe(a)} in one place and {self.describe(b)} in another")
            return Obj(self.data.union(x.pool, y.pool))
        there = [number for number in numbers if number is not None]
        if not any(self._can_be_none(value) for value in (a, b)):
            return self.join(*map(self.type_of, there))
        if not there:
            return Obj(a.pool.flat)
        joined = there[0] if len(there) == 1 else self.join(*map(self.type_of, there))
        bounds = joined.bounds
        if joined.kind == "int" and not joined.numpy and bounds and bounds[1] - min(bounds[0], 0) < FEW:
            return Obj(self.data.optional(min(bounds[0], 0), bounds[1]))
        return Maybe(self.type_of(joined))

    def _join_tuples(self, a: Value, b: Value) -> Value:
        other, items = (a, b) if isinstance(a, Obj) else (b, a)
        parts = self.unpacked(other, len(items.items))
        if parts is not None:
            return self.join(items, Tup(tuple(map(self.type_of, parts))))
        whole = self.finite(items)
        if whole is None:
            raise Refused(f"it is a tuple in one place and {self.describe(other)} in another")
        return Obj(self.data.union(a.pool, whole.pool) if a is other else self.data.union(whole.pool, b.pool))

    def type_of(self, value: Value) -> Value:
        """How a value is kept: without its code, and a list where it is only computed."""
        match value:
            case Obj():
                return Obj(value.pool.flat)
            case Num():
                return dataclasses.replace(value, code="")
            case Maybe():
                return Maybe(value.number)
            case Tup():
                return Tup(tuple(map(self.type_of, value.items)))
            case Array():
                return Array(value.kind, value.dims)
        return value

    def _is_none(self, value: Obj) -> bool:
        return all(item is None for item in value.pool.items)

    def _can_be_none(self, value: Value) -> bool:
        match value:
            case Maybe():
                return True
            case Obj():
                return value.pool.optional is not None or any(item is None for item in value.pool.items)
        return False

    # -- values in C++ -------------------------------------------------------------------------------------------------

    def number(self, value: Value) -> Num | None:
        """The value as a number, if it is one (what is None asks Python)."""
        match value:
            case Num():
                return value
            case Maybe():
                return dataclasses.replace(value.number, code=f"{value.code}.get()")
            case Obj():
                return self.data.number(value)
        return None

    def convert(self, number: Num, kind: str) -> str:
        """The code of a number as another kind, where Python would have kept its own."""
        if number.kind == kind:
            return number.code
        if kind == "float":
            if number.kind == "int" and not (number.bounds and max(map(abs, number.bounds)) <= _EXACT):
                return f"exact({number.code})"
            return self.real(number)
        return f"Int({number.code})"

    def real(self, number: Num) -> str:
        """The code of a number as a float, as Python makes it one next to another float."""
        if number.kind == "float":
            return number.code
        literal = re.fullmatch(r"Int\{(-?\d+)\}", number.code)
        return f"{literal[1]}.0" if literal else f"double({number.code})"

    def finite(self, value: Value) -> Obj | None:
        """The value as one of finitely many Python objects."""
        match value:
            case Obj():
                return value
            case Num(kind="bool"):
                pool = self.data.once(("bools", value.numpy), lambda: Pool(scalars([False, True], value.numpy)))
                return Obj(pool, (Axis(f"Int({value.code})", 2, "Int{2}"),))
            case Num(kind="int") if value.bounds and value.bounds[1] - value.bounds[0] < 1 << 20:
                low, high = value.bounds
                pool = self.data.once(
                    ("span", low, high, value.numpy), lambda: Pool(scalars(range(low, high + 1), value.numpy))
                )
                code = value.code if low == 0 else f"({value.code} - {self.data.slot(('low', low, high), low)})"
                return Obj(pool, (self.data.axis(code, ("span", low, high), high - low + 1),))
            case Maybe():
                inner = self.finite(dataclasses.replace(value.number, code=f"{value.code}.value"))
                if inner is None or inner.pool.items[0] != 0 or value.number.kind != "int":
                    return None
                pool = self.data.optional(0, len(inner.pool.items) - 1)
                return self.data.variable(pool, f"({value.code}.some ? {self.data.index(inner)} + 1 : 0)")
            case Tup():
                parts = [self.finite(item) for item in value.items]
                if None not in parts:
                    return self._never_none(self.data.apply("tuple", lambda *items: items, *parts))
        return None

    def _never_none(self, value: Obj | Never) -> Obj | None:
        return None if isinstance(value, Never) else value

    def steady(self, code: str) -> bool:
        """Whether the code is a name (or a literal) whose value stays."""
        return _STEADY.fullmatch(code) is not None

    def hold(self, value: Value, node: ast.AST | None = None) -> Value:
        """The value computed here and once, whatever changes after."""
        match value:
            case Never():
                self.ask()
            case Array():
                return self.held_array(value)
            case Num() if not self.steady(value.code):
                name = self.fresh()
                self.emit(f"const {cell_type(value)} {name} = {value.code};")
                return dataclasses.replace(value, code=name)
            case Obj():
                if value.pool.raises:
                    self.emit(f"{self.data.index(value, checked=True)};")
                axes = []
                for axis in value.axes:
                    if not self.steady(axis.code):
                        name = self.fresh()
                        self.emit(f"const Int {name} = {axis.code};")
                        axis = dataclasses.replace(axis, code=name)
                    axes.append(axis)
                return Obj(value.pool, tuple(axes))
            case Maybe() if not self.steady(value.code):
                name = self.fresh()
                self.emit(f"const {cell_type(value)} {name} = {value.code};")
                return Maybe(value.number, name)
            case Tup():
                return Tup(tuple(self.hold(item, node) for item in value.items))
            case Items() if not self.steady(value.code):
                if value.owned:
                    return self.copied(value, node)
                name = self.fresh()
                self.emit(f"const {cell_type(value)} {name} = {value.code};")
                return dataclasses.replace(value, code=name)
            case Keyed() if not self.steady(value.code):
                name = self.fresh()
                self.emit(f"{cell_type(value)} {name} = {value.code};")
                return dataclasses.replace(value, code=name, fresh=True, grow=None)
        return value

    def read(self, kind: Value, code: str) -> Value:
        """The value of a C++ expression that has what `pack` made."""
        match kind:
            case Num():
                return dataclasses.replace(kind, code=code)
            case Obj():
                if len(kind.pool.items) == 1:
                    return self.data.constant(kind.pool.items[0], literal=kind.pool.literal)
                return self.data.variable(kind.pool, code)
            case Maybe():
                return Maybe(kind.number, code)
            case Tup():
                return Tup(tuple(self.read(item, f"get<{i}>({code})") for i, item in enumerate(kind.items)))
            case Items() | Keyed():
                return dataclasses.replace(kind, code=code, fresh=False, grow=None)
            case Array():
                return self.read_array(kind, code)
        return kind

    def pack(self, kind: Value, value: Value, node: ast.AST | None = None) -> str:
        """The value as C++ that a variable of the type can have."""
        if isinstance(value, Never):
            return f"ask<{cell_type(kind)}>()"
        match kind:
            case Num():
                number = self.number(value)
                if number is not None:
                    return self.convert(number, kind.kind)
            case Obj() if len(kind.pool.items) == 1:
                return "Int{0}"
            case Obj():
                return self._pack_object(kind.pool, value)
            case Maybe():
                whole = cell_type(kind)
                if isinstance(value, Maybe):
                    if value.number.kind == kind.number.kind:
                        return value.code
                    number = dataclasses.replace(value.number, code=f"{value.code}.value")
                    return f"{whole}{{{self.convert(number, kind.number.kind)}, {value.code}.some}}"
                if isinstance(value, Obj) and self._is_none(value):
                    return f"{whole}{{}}"
                filled = f"{whole}{{{self.convert(self.number(value), kind.number.kind)}, true}}"
                if not self._can_be_none(value):
                    return filled
                missing = self.data.apply("is None", lambda item: item is None, value)
                return f"({self.data.number(missing).code} ? {whole}{{}} : {filled})"
            case Tup():
                items = value.items if isinstance(value, Tup) else self.unpacked(value, len(kind.items))
                inner = "{}"
                for i in reversed(range(len(kind.items))):
                    inner = f"{{{self.pack(kind.items[i], items[i], node)}, {inner}}}"
                return f"{cell_type(kind)}{inner}"
            case Items() if not kind.owned:
                return value.code
            case Array() if self.is_array(value) and self.as_array(value, node) == kind:
                value = self.as_array(value, node)
                value = value if value.code else self.in_memory(value)
                return f"std::move({value.code})" if value.fresh else f"{cell_type(kind)}({value.code})"
            case Items() | Keyed() if not isinstance(value, Array):
                if (
                    cell_type(value) != cell_type(kind) or value.item != kind.item
                    if isinstance(kind, Items)
                    else (value.key != kind.key or value.value != kind.value)
                ):
                    if isinstance(kind, Items):
                        value = self.listed(value, node, kind)
                    elif kind.value is None:
                        value = self.copied_set(value, node, kind, same=True)
                    else:
                        value = self.keyed(value, node, kind)
                return f"std::move({value.code})" if value.fresh else f"{cell_type(kind)}({value.code})"
        raise Refused(f"it is {self.describe(kind)} in one place and {self.describe(value)} in another", node)

    def _pack_object(self, pool: Pool, value: Value) -> str:
        if pool.optional is not None and not (isinstance(value, Obj) and value.pool.optional is None):
            number = value if isinstance(value, Num) else None
            if number is not None:
                shift = 1 - pool.optional
                return f"({self.convert(number, 'int')} + {shift})"
        found = self.finite(value)
        if found is None:
            raise Refused(f"{self.describe(value)} among other objects")
        own = found.pool.flat
        if own is pool:
            return self.data.index(found, checked=True)
        if own in pool.parts:
            offset = pool.parts[own]
            code = self.data.index(found, checked=True)
            return f"({code} + {self.data.slot(('part', own, pool), offset)})" if offset else code
        return self.data.key(found, pool)

    def describe(self, value: Value) -> str:
        """In the words of a Python user."""
        match value:
            case Num():
                return {"bool": "a bool", "int": "an int", "float": "a float"}[value.kind]
            case Obj():
                names = sorted({"None" if item is None else type(item).__name__ for item in value.pool.items[:1000]})
                return " or ".join(names[:3])
            case Maybe():
                return f"None or {self.describe(value.number)}"
            case Tup():
                return "a tuple"
            case Items():
                return "a list"
            case Keyed():
                return "a set" if value.value is None else "a dict"
            case Array():
                return f"an array of {value.kind}s"
            case Indexed() | Stream():
                return "an iterator"
            case Closure() | Method():
                return "a function"
        return "nothing"
