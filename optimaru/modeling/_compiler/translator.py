"""Python functions as C++: statements, variables and expressions (calls: `calls.py`).

The function is gone through as Python would run it, with values that stand for everything a value can be
(`values.py`). What has finitely many values is worked out by Python itself and read from a table
(`tables.py`); loops, sums and the variables that change in them become C++. It is gone through again
until the types of its variables no longer change.
"""

from __future__ import annotations

import ast
import builtins
import collections
import contextlib
import dataclasses
import operator
import re
from collections.abc import Callable, Iterable, Iterator, Mapping, Sequence
from typing import Any

from .arrays import scalars
from .calls import Calls
from .containers import Later
from .effects import effect_of_expression
from .flow import Flow, Refused, Variable, flow_of, free_names
from .tables import FEW, MOST, Data, is_array
from .values import (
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

__all__ = ["Frame", "Translator"]

_PASSES = 16
_LONGEST = 1 << 14
_LOOPS = (ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)
#: A loop over the data that depends on this few combinations is run by Python beforehand.
_FEW_LOOPS = 1 << 12
_CONTAINERS = (Items, Keyed)
#: What has no translation once it changes, and what does the same.
_LIKE_PLAIN = {
    collections.deque: "a deque that changes (a list can: `row.pop(0)`)",
    collections.OrderedDict: "an OrderedDict that changes (a dict can, and keeps its order too)",
}
_CHANGEABLE = (list, dict, set, bytearray, collections.deque)
_EXACT = 2**53
_WIDE = 2**62
_WORDS = re.compile(r"[A-Za-z_]\w*")
#: Names and literals whose value stays: slots, temporaries, the places of loops, the arguments.
_STEADY = re.compile(r"[NRT]\d+|[ti]\d+|unit_|members_|scenario_|Int\{-?\d+\}|true|false|[\d.]+(e[+-]?\d+)?")

_OPERATORS: dict[type, tuple[str, Callable[[Any, Any], Any]]] = {
    ast.Add: ("+", operator.add),
    ast.Sub: ("-", operator.sub),
    ast.Mult: ("*", operator.mul),
    ast.Div: ("/", operator.truediv),
    ast.FloorDiv: ("//", operator.floordiv),
    ast.Mod: ("%", operator.mod),
    ast.Pow: ("**", operator.pow),
    ast.BitAnd: ("&", operator.and_),
    ast.BitOr: ("|", operator.or_),
    ast.BitXor: ("^", operator.xor),
    ast.LShift: ("<<", operator.lshift),
    ast.RShift: (">>", operator.rshift),
    ast.MatMult: ("@", operator.matmul),
    ast.Eq: ("==", operator.eq),
    ast.NotEq: ("!=", operator.ne),
    ast.Lt: ("<", operator.lt),
    ast.LtE: ("<=", operator.le),
    ast.Gt: (">", operator.gt),
    ast.GtE: (">=", operator.ge),
    ast.Is: ("is", operator.is_),
    ast.IsNot: ("is not", operator.is_not),
    ast.In: ("in", lambda item, container: item in container),
    ast.NotIn: ("not in", lambda item, container: item not in container),
}


class Frame:
    """One run through a function: the compiled one, or one that it calls."""

    def __init__(
        self,
        node: ast.FunctionDef | ast.Lambda,
        names: Mapping[str, Any],
        *,
        outer: Frame | None = None,
        scopes: Sequence[dict[str, Value]] = (),
        path: tuple = (),
    ) -> None:
        self.node = node
        self.flow: Flow = flow_of(node)
        self.names = names  # what it reads of the caller's
        self.outer = outer  # the function it is defined in
        self.scopes = list(scopes)  # what comprehensions assign, the innermost last
        self.path = path  # the calls that lead here: the same in every pass
        self.bound: dict[Variable, Value] = {}  # the variables that need no C++ variable
        self.declared: dict[str, Any] = {}  # those of the C++ function that its variables are in
        self.yields: tuple[Callable[[Value], None], str] | None = None  # of a generator: who gets a value; its end


class Translator(Calls):
    """Writes one C++ function."""

    def __init__(self, data: Data) -> None:
        self.data = data
        self.types: dict[Any, Value] = {}  # of the variables, from pass to pass
        self._times: dict[Any, int] = {}  # how often they became wider
        self._numbers: dict[Any, int] = {}  # of the C++ variables

    # -- the whole function --------------------------------------------------------------------------------------------

    def function(
        self, node: ast.FunctionDef | ast.Lambda, names: Mapping[str, Any], values: Sequence[Value]
    ) -> list[str]:
        """The lines of the function's body; `values` are its arguments."""
        frame = Frame(node, names)
        parameters = [*node.args.posonlyargs, *node.args.args, *node.args.kwonlyargs]
        self.changing: set[str] = set()  # the C++ variables that change, as far as the passes before have seen
        for _ in range(_PASSES):
            self._start(frame)
            for parameter, value in zip(parameters, values, strict=True):
                self._parameter(frame, parameter, value)
            if isinstance(node, ast.Lambda):
                self._answer(self.expression(node.body), node.body)
            elif self.block(node.body):
                self.ask()  # None is no cost
            if self._shared_inside and self._changed_inside:
                raise Refused("a list in another list is changed, and something else can hold it too", node)
            changing = {name for name, _ in self._altered}
            if not self._widened and changing <= self.changing:
                return self._finished()
            self.changing |= changing
        raise Refused("the types of its variables do not settle", node)

    def _start(self, frame: Frame) -> None:
        frame.bound.clear()
        self.frame = self._top = frame
        self.lines: list[str | Later] = []
        self._declared = frame.declared = {}  # the variables of the C++ function that is written
        self._ends: list[tuple[str, str | None]] = []  # where `break` goes, and `continue` when it is not C++'s
        self._used_ends: set[str] = set()
        self._count = self._written = 0
        self._widened = self._shared_inside = self._changed_inside = False
        self._altered: list[tuple[str, bool]] = []  # the C++ variables that change, in order; whether by assignment
        self._waiting: dict[Any, tuple[int, set[str]]] = {}  # iterators in variables: since when, and what they read

    def _finished(self) -> list[str]:
        body = [*self._declarations(self._declared), *map(str, self.lines)]
        used = dict.fromkeys(re.findall(r"\b[NRT]\d+\b", "\n".join(body)))
        return [*map(self.data.declaration, used), *filter(None, body)]

    def _declarations(self, declared: dict[str, Any]) -> list[str]:
        lines = []
        for name, (key, unset) in declared.items():
            kind = self.types.get(key, NEVER)
            if not isinstance(kind, Never):
                lines.append(f"{cell_type(kind)} {name}{{}};")
            if unset:
                lines.append(f"bool {name}_set = false;")
        return lines

    def _answer(self, value: Value, node: ast.AST) -> None:
        """What the compiled function returns: a cost."""
        if isinstance(value, Never):
            self.ask()
            return
        number = self.number(value)
        if number is None:
            if isinstance(value, Obj) and not value.axes and value.pool.items[0] is None:
                self.ask()  # the engine says that None is no cost
                return
            raise Refused("what it returns is not a number", node)
        self.emit(f"return {self.convert(number, 'float')};")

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
        if isinstance(value, _CONTAINERS) and value.code in found:
            return self.hold(value) if found[value.code] else value  # else it is the same list, which has changed
        if isinstance(value, (*_CONTAINERS, Indexed, Stream)):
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

    # -- variables -----------------------------------------------------------------------------------------------------

    def _parameter(self, frame: Frame, node: ast.arg, value: Value) -> None:
        variable = frame.flow.variable(node)
        if variable.assigned == 1 and not (variable.changed or variable.unset):
            self._bind_variable(frame, variable, value, node)
            return
        if variable.changed and frame is not self._top:
            if isinstance(value, Obj) and not value.axes and value.pool.literal:  # a new one for every call
                item = value.pool.items[0]
                if isinstance(item, list):
                    value = self.listed(value, node, tag="argument")
                elif isinstance(item, (dict, set)):
                    items = self.data.rows(self.data.constant(list(item.items() if isinstance(item, dict) else item)))
                    value = self.keyed(items, node) if isinstance(item, dict) else self.set_of(items, node)
            if not isinstance(value, (*_CONTAINERS, Array)) or not value.fresh:
                raise Refused(f"it changes `{variable.name}`, which it was given", node)
        self._store(frame, variable, value, node, parameter=True)

    def _bind_variable(self, frame: Frame, variable: Variable, value: Value, node: ast.AST) -> None:
        """A variable that is this value as long as it is there, and needs no C++ variable."""
        if isinstance(value, Tup) and any(map(_is_iterator, value.items)):
            raise Refused("an iterator in a tuple", node)
        if _is_iterator(value):
            if variable.reads > 1 or variable.again or variable.wide:
                raise Refused(f"`{variable.name}` is an iterator that is read more than once", node)
            self._waiting[frame.path, variable] = len(self._altered), self.reads(value)
        frame.bound[variable] = value

    def store(self, node: ast.AST, value: Value) -> None:
        """Assigns the variable of a name."""
        variable = self.frame.flow.variable(node)
        if variable is None:  # nobody reads it
            self.hold(value, node)
            return
        if variable.changed or variable.grown:
            foreign = isinstance(value, Obj) and any(map(_is_changeable, value.pool.items))
            if foreign and type(value.pool.items[0]) in _LIKE_PLAIN:
                raise Refused(_LIKE_PLAIN[type(value.pool.items[0])], node)
            if (
                foreign
                or isinstance(value, _CONTAINERS)
                and not value.fresh
                or isinstance(value, Array)
                and value.whose
            ):
                raise Refused(f"it changes `{variable.name}`, which is not its own", node)
        if isinstance(value, Closure) or variable.constant:
            if isinstance(value, Closure) and variable.assigned > 1:
                raise Refused(f"`{variable.name}` is more than one function", node)
            value = self.hold(value, node)
            if isinstance(value, _CONTAINERS):  # from here on it is the variable's
                value = dataclasses.replace(value, fresh=False)
            elif isinstance(value, Array):
                value = dataclasses.replace(value, whose=value.whose or variable.name)
            elif isinstance(value, Obj) and value.pool.literal and isinstance(value.pool.items[0], _CHANGEABLE):
                value = self.data.constant(value.pool.items[0])
            self._bind_variable(self.frame, variable, value, node)
            return
        self._store(self.frame, variable, value, node)

    def _store(self, frame: Frame, variable: Variable, value: Value, node: ast.AST, parameter: bool = False) -> None:
        if isinstance(value, Never):
            self.ask()
            return
        value = self.kept(value, node)
        if variable.changed and isinstance(value, Items) and not value.owned:
            value = self.copied(value, node)
        key = frame.path, variable
        kind = self.widen(key, self.type_of(value))
        name = self._name(frame, variable)
        code = self.pack(kind, value, node)
        if isinstance(value, (*_CONTAINERS, Array)) and not value.fresh and "std::move" not in code:
            copy = self.fresh()  # it may be a part of what the variable has now
            self.emit(f"{cell_type(kind)} {copy} = {code};")
            code = f"std::move({copy})"
        self.emit(f"{name} = {code};")
        self.alters(name, assigned=True)
        if variable.unset:
            self.emit(f"{name}_set = true;")

    def _name(self, frame: Frame, variable: Variable) -> str:
        key = frame.path, variable
        number = self._numbers.setdefault(key, len(self._numbers))
        name = f"{variable.name if variable.name.isascii() else 'name'}_{number}"
        frame.declared.setdefault(name, (key, variable.unset))
        return name

    def _load(self, frame: Frame, variable: Variable, quiet: bool = False) -> Value:
        if variable in frame.bound:
            since = self._waiting.get((frame.path, variable))
            if since and not quiet and self.altered(*since):
                raise Refused(f"`{variable.name}` goes through what has changed since")
            return frame.bound[variable]
        kind = self.types.get((frame.path, variable), NEVER)
        name = self._name(frame, variable)
        if variable.unset and not quiet:
            self.emit(f"if (!{name}_set) ask_python();")
        if isinstance(kind, Never):
            if not quiet:
                self.ask()
            return NEVER
        value = self.read(kind, name)
        if isinstance(value, _CONTAINERS):
            value = dataclasses.replace(value, grow=lambda wider: self.widen((frame.path, variable), wider))
        return value

    def lookup(self, node: ast.Name, quiet: bool = False) -> Value:
        """What a name is now; `quiet`: without the check that it was assigned."""
        frame = self.frame
        for scope in reversed(frame.scopes):
            if node.id in scope:
                return scope[node.id]
        if node.id in frame.flow.names:
            return self._load(frame, frame.flow.variable(node), quiet)
        while frame.outer is not None:
            frame = frame.outer
            for scope in reversed(frame.scopes):
                if node.id in scope:
                    return scope[node.id]
            if node.id in frame.flow.captured:
                return self._load(frame, frame.flow.captured[node.id].root(), quiet)
        if node.id in frame.names:
            return self.data.constant(frame.names[node.id])
        if not quiet:
            self.ask()  # a NameError
        return NEVER

    # -- statements ----------------------------------------------------------------------------------------------------

    def block(self, statements: Sequence[ast.stmt]) -> bool:
        """Whether its end can be reached."""
        return all(self.statement(statement) for statement in statements)

    def statement(self, node: ast.stmt) -> bool:
        match node:
            case ast.Expr(value=ast.Constant()):
                pass
            case ast.Expr(value=ast.Yield() as part) if self.frame.yields is not None:
                self.frame.yields[0](self.expression(part.value) if part.value else self.data.constant(None))
            case ast.Expr(value=ast.YieldFrom() as part) if self.frame.yields is not None:
                self.each(self.expression(part.value), self.frame.yields[0], part)
            case ast.Expr():
                self.hold(self.expression(node.value), node)
            case ast.Assign():
                value = self.expression(node.value, own=self._owns(node.targets))
                if len(node.targets) > 1 or not isinstance(node.targets[0], ast.Name):
                    value = self.hold(value, node)
                for target in node.targets:
                    self.assign(target, value)
            case ast.AnnAssign():
                if node.value is not None:
                    self.assign(node.target, self.expression(node.value, own=self._owns([node.target])))
            case ast.AugAssign():
                self._augment(node)
            case ast.If():
                return self._if(node)
            case ast.For():
                return self._for(node)
            case ast.While():
                return self._while(node)
            case ast.Return() if self.frame.yields is not None:
                self.leave(self.frame.yields[1])
                return False
            case ast.Return():
                self._return(node.value and self.expression(node.value), node)
                return False
            case ast.Break():
                self.leave(self._ends[-1][0])
                return False
            case ast.Continue():
                if self._ends[-1][1] is None:
                    self.emit("continue;")
                else:
                    self.leave(self._ends[-1][1])
                return False
            case ast.Raise():
                self.ask()
                return False
            case ast.Assert():
                truth = self.condition(node.test)
                if truth is not True:
                    self.emit(f"if (!({self._code(truth)})) ask_python();")
            case ast.FunctionDef():
                self.store(node, self._closure(node, self.frame))
            case ast.Import() | ast.ImportFrom():
                self._import(node)
            case ast.Delete():
                for target in node.targets:
                    self.delete(target)
            case ast.Pass():
                pass
            case _:
                raise Refused(f"`{type(node).__name__.lower()}`", node)
        return True

    def _owns(self, targets: Sequence[ast.expr]) -> bool:
        """Whether a list that is assigned here is changed later, so that it has to be the function's own."""
        for target in targets:
            if isinstance(target, ast.Subscript):
                return True
            for name in ast.walk(target):
                variable = self.frame.flow.variable(name) if isinstance(name, ast.Name) else None
                if variable is not None and (variable.changed or variable.grown):
                    return True
        return False

    def assign(self, target: ast.expr, value: Value) -> None:
        match target:
            case ast.Name():
                self.store(target, value)
            case ast.Tuple() | ast.List():
                self.unpack(target, value, self.assign)
            case ast.Subscript():
                base, parts = self.places(target)
                if self.is_array(base):
                    self.array_set(base, parts, value, target)
                else:
                    self.set_item(base, self._one_place(parts, target), value, target)
            case _:
                raise Refused("an attribute is assigned", target)

    def unpack(self, target: ast.Tuple | ast.List, value: Value, assign: Callable[[ast.expr, Value], None]) -> None:
        """Gives each part of the target, by `assign`, what it gets of the value."""
        if isinstance(value, Never):
            self.ask()
            return
        starred = [i for i, part in enumerate(target.elts) if isinstance(part, ast.Starred)]
        count = len(target.elts)
        parts = self.unpacked(value, count) if not starred else None
        if parts is None:
            items = self.elements(value, target)
            if isinstance(items, Stream):
                items = self.elements(self.listed(items, target), target)
            size = self.hold(Num("int", 0, items.limit, code=items.size)).code
            if not starred:
                self.emit(f"if ({size} != {count}) ask_python();")
                parts = [items.at(f"Int{{{i}}}") for i in range(count)]
            else:
                at, after = starred[0], count - 1 - starred[0]
                self.emit(f"if ({size} < {count - 1}) ask_python();")
                rest = Indexed(f"({size} - {count - 1})", lambda i: items.at(f"({i} + {at})"), items.limit)
                parts = [items.at(f"Int{{{i}}}") for i in range(at)]
                parts.append(self.listed(rest, target))
                parts += [items.at(f"({size} - {after - i})") for i in range(after)]
        parts = [self.hold(part, target) for part in parts]
        for part, item in zip(target.elts, parts):
            assign(part.value if isinstance(part, ast.Starred) else part, item)

    def unpacked(self, value: Value, count: int) -> list[Value] | None:
        """The items of a tuple of so many, as values of their own."""
        if isinstance(value, Tup):
            if len(value.items) != count:
                return [NEVER] * count
            return list(value.items)
        if isinstance(value, Array) and value.dims == 1 and value.limits[0] == value.least[0]:
            return [value.at(f"Int{{{i}}}") for i in range(count)] if value.least[0] == count else [NEVER] * count
        if not isinstance(value, Obj) or value.pool.optional is not None:
            return None

        def item(i: int) -> Callable[[Any], Any]:
            def of(whole: Any) -> Any:
                items = tuple(whole)
                if len(items) != count:
                    raise ValueError
                return items[i]

            return of

        return [self.data.apply(("item", i, count), item(i), value) for i in range(count)]

    def _augment(self, node: ast.AugAssign) -> None:
        if isinstance(node.target, ast.Name):
            old, new = self.in_order(
                [lambda: self._load(self.frame, self.frame.flow.variable(node)), lambda: self.expression(node.value)]
            )
            if isinstance(old, (*_CONTAINERS, Array)) and node in self.frame.flow.held:
                raise Refused(f"`{node.target.id}` is changed while something else holds it too", node)
            if isinstance(old, Array):
                self._augment_array(node, old, new)
            elif isinstance(old, Keyed) and old.value is None:
                self.store(node.target, self.combined_into(node.op, old, new, node))
            else:
                self.store(node.target, self.binary(node.op, old, new, node))
            return
        if not isinstance(node.target, ast.Subscript):
            raise Refused("an attribute is assigned", node)
        base, parts = self.places(node.target)
        if self.is_array(base):
            start = len(self._altered)
            value = self.expression(node.value)
            if self.altered(start, self.reads(base)):
                raise Refused(f"`{ast.unparse(node.target.value)}` is changed while an item of it is", node)
            self.array_set(base, parts, value, node.target, node.op)
            return
        index = self.hold(self._one_place(parts, node.target), node)
        cell, kind, grow = self.cell(base, index, node.target)
        start = len(self._altered)
        value = self.binary(node.op, self.read(kind, cell), self.expression(node.value), node)
        if self.altered(start, self.reads(base)):
            raise Refused(f"`{ast.unparse(node.target.value)}` is changed while an item of it is", node)
        grow(self.type_of(value))
        self.emit(f"{cell} = {self.pack(self.join(kind, self.type_of(value)), value, node)};")

    def _augment_array(self, node: ast.AugAssign, old: Array, more: Value) -> None:
        """old += more: every element of the same array."""
        variable = self.frame.flow.variable(node.target)
        if variable is not None and old.code and old.code == self._name(self.frame, variable):
            self.array_set(old, [], more, node.target, node.op)
            return
        new = self.binary(node.op, old, more, node)
        if not isinstance(new, Array) or new != old:
            raise Refused(f"{self.describe(old)} that becomes {self.describe(new)}", node)
        for size, other in zip(old.sizes, new.sizes):
            if size != other:
                self.emit(f"together({size}, {other});")
        self.store(node.target, new)

    def places(self, node: ast.Subscript) -> tuple[Value, list[Any]]:
        """The base of base[a, b:c, ...], and what is between the brackets: values, slices (tuples of three), `...`."""
        several = isinstance(node.slice, ast.Tuple) and any(map(_is_no_value, node.slice.elts))
        parts = node.slice.elts if several else [node.slice]
        inner: list[ast.expr] = []
        for part in parts:
            if isinstance(part, ast.Slice):
                inner += [end or ast.Constant(None) for end in (part.lower, part.upper, part.step)]
            elif not _is_no_value(part):
                inner.append(part)
        base, *values = self.operands(node.value, *inner)
        given = iter(values)
        return base, [
            tuple(next(given) for _ in range(3))
            if isinstance(part, ast.Slice)
            else ...
            if _is_no_value(part)
            else next(given)
            for part in parts
        ]

    @staticmethod
    def _one_place(parts: list[Any], node: ast.Subscript) -> Value:
        if len(parts) == 1 and not isinstance(parts[0], tuple):
            return parts[0]
        raise Refused(f"`{ast.unparse(node)}`: a slice", node)

    def _if(self, node: ast.If) -> bool:
        truth = self.condition(node.test)
        if isinstance(truth, bool):
            return self.block(node.body if truth else node.orelse)
        with self.apart() as body:
            reached = self.block(node.body)
        with self.apart() as other:
            reached = self.block(node.orelse) or reached
        self.emit(f"if ({truth}) {{")
        self.lines += body
        if other:
            self.emit("} else {")
            self.lines += other
        self.emit("}")
        return reached

    def _for(self, node: ast.For) -> bool:
        value = self.expression(node.iter)
        if isinstance(value, Items) and not self.steady(value.code) and self._assigned_in(node, value.code):
            value = self.copied(value, node)
        if isinstance(value, Never):
            self.ask()
            return True
        with self.leaving() as end:

            def body(item: Value) -> None:
                with self.leaving() as goes_on:
                    self._ends.append((end, goes_on if isinstance(value, Stream) else None))
                    self.assign(node.target, item)
                    self.block(node.body)
                    self._ends.pop()

            self.each(value, body, node.iter)
            if node.orelse:
                self.emit("{")
                self.block(node.orelse)
                self.emit("}")
        return True

    def _assigned_in(self, loop: ast.For, name: str) -> bool:
        """Whether the variable that is looped over becomes another list in the loop."""
        for part in ast.walk(loop):
            if isinstance(part, ast.Name) and isinstance(part.ctx, ast.Store):
                variable = self.frame.flow.variable(part)
                if variable is not None and not variable.constant and self._name(self.frame, variable) == name:
                    return True
        return False

    def _while(self, node: ast.While) -> bool:
        with self.leaving() as end:
            self.emit("while (true) {")
            truth = self.condition(node.test)
            if truth is not True:
                self.emit(f"if (!({self._code(truth)})) break;")
            self._ends.append((end, None))
            self.block(node.body)
            self._ends.pop()
            self.emit("}")
            if node.orelse:
                self.emit("{")
                self.block(node.orelse)
                self.emit("}")
        return truth is not True or end in self._used_ends

    def _return(self, value: Value | None, node: ast.AST) -> None:
        if value is None:
            value = self.data.constant(None, literal=True)
        if self.frame is self._top:
            self._answer(value, node)
            return
        if isinstance(value, Never):
            self.ask()
            return
        value = self.kept(value, node)
        kind = self.widen((self.frame.path, "return"), self.type_of(value))
        self.emit(f"return {self.pack(kind, value, node)};")

    def _import(self, node: ast.Import | ast.ImportFrom) -> None:
        space = {name: self.frame.names.get(name) for name in ("__name__", "__package__")}
        try:
            exec(compile(ast.Module([node], []), "<import>", "exec"), space)
        except ImportError:
            raise Refused("an import that fails", node) from None
        for alias in node.names:
            self.store(alias, self.data.constant(space[alias.asname or alias.name.partition(".")[0]]))

    # -- expressions ---------------------------------------------------------------------------------------------------

    def expression(self, node: ast.expr, own: bool = False) -> Value:
        """The value of an expression; `own`: a list that it makes is going to be changed."""
        if isinstance(node, ast.Constant):
            return self.data.constant(node.value, literal=True)
        if isinstance(node, ast.Name):
            return self.lookup(node)
        if isinstance(node, (ast.Lambda, ast.NamedExpr)):
            return self._translated(node, own)
        inputs = {name.id: self.lookup(name, quiet=True) for name in free_names(node)}
        constant = all(isinstance(value, Obj) and not value.axes for value in inputs.values())
        if own and isinstance(node, ast.Tuple):
            few = 0
        elif constant and not self._is_range(node):
            few = 1
        else:
            few = _FEW_LOOPS if any(isinstance(part, _LOOPS) for part in ast.walk(node)) else 0
        written, altered = len(self.lines), len(self._altered)
        if few:
            with contextlib.suppress(Refused):
                return self._worked_out(node, inputs, few, own)
        try:
            return self._translated(node, own)
        except Refused as refused:
            if refused.node is None:
                refused.node = node
            del self.lines[written:], self._altered[altered:]
            with contextlib.suppress(Refused):
                return self._worked_out(node, inputs, MOST, own)
            raise

    def _is_range(self, node: ast.expr) -> bool:
        """range() is a loop, not a list of ints."""
        if not isinstance(node, ast.Call) or not isinstance(node.func, ast.Name):
            return False
        function = self.lookup(node.func, quiet=True)
        return isinstance(function, Obj) and function.pool.items[0] is range

    def _worked_out(self, node: ast.expr, inputs: dict[str, Value], most: int, own: bool) -> Value:
        """The expression as Python answers it for everything its names can be."""
        if any(isinstance(part, ast.NamedExpr) for part in ast.walk(node)):
            raise Refused("`:=`", node)
        known = self._names()
        effect = self.data.once(
            ("effect", node, id(known)), lambda: effect_of_expression(node, known, self.data.once("effects", dict))
        )
        if effect:
            raise Refused(effect, node)
        names, values = [], []
        for name in free_names(node):
            value = self.finite(inputs[name.id])
            if value is None:
                raise Refused("it depends on what is not known beforehand", node)
            if value.axes or name.id not in known or known[name.id] is not value.pool.items[0]:
                names.append(name.id)
                values.append(value)

        def function() -> Callable[..., Any]:
            arguments = ast.arguments([], [ast.arg(name) for name in names], None, [], [], None, [])
            whole = ast.Expression(ast.copy_location(ast.Lambda(arguments, node), node))
            space = {"__builtins__": builtins, **known}
            answer = eval(compile(ast.fix_missing_locations(whole), "<cost>", "eval"), space)
            return lambda *items: _in_a_list(answer(*items))

        key = "whole", node, id(known), tuple(names)
        answer = self.data.once(("function", *key), function)
        value = self.data.apply(key, answer, *values, most=most)
        if isinstance(value, Never):
            self.ask()
            return value
        if own and any(map(_is_changeable, value.pool.items)):
            raise Refused("a list that is changed later", node)
        if not values and free_names(node):
            value.pool.literal = False
        for name in free_names(node):
            self.lookup(name)  # which checks that it was assigned
        return value

    def _names(self) -> Mapping[str, Any]:
        frame = self.frame
        while frame.outer is not None:
            frame = frame.outer
        return frame.names

    def _translated(self, node: ast.expr, own: bool) -> Value:
        match node:
            case ast.BinOp():
                return self.binary(node.op, *self.operands(node.left, node.right, own=own), node)
            case ast.UnaryOp():
                return self._unary(node)
            case ast.BoolOp():
                return self._either(node)
            case ast.Compare():
                return self._compared(node)
            case ast.IfExp():
                return self._choice(node, own)
            case ast.Call():
                return self.call(node, own)
            case ast.Attribute():
                return self.attribute(self.expression(node.value), node)
            case ast.Subscript():
                base, parts = self.places(node)
                if isinstance(base, Never):
                    return base
                if self.is_array(base):
                    return self.array_item(base, parts, node)
                if len(parts) == 1 and isinstance(parts[0], tuple):
                    return self.sliced(base, parts[0], node)
                if isinstance(base, Obj) and type(base.pool.items[0]).__name__ == "RClass":  # np.r_[...]
                    return self.in_a_row(parts[0].items if isinstance(parts[0], Tup) else parts, node)
                return self.item(base, self._one_place(parts, node), node)
            case ast.Tuple():
                if any(isinstance(part, ast.Starred) for part in node.elts):
                    return self._display(node)
                return Tup(tuple(self.operands(*node.elts, own=own)))
            case ast.List() | ast.ListComp():
                return self._display(node)
            case ast.GeneratorExp():
                return self._stream(node)
            case ast.Set() | ast.SetComp() | ast.Dict() | ast.DictComp():
                return self._keyed_display(node)
            case ast.Lambda():
                return self._closure(node, self._around())
            case ast.NamedExpr():
                value = self.hold(self.expression(node.value), node)
                self._walrus(node, value)
                return value
        raise Refused(f"`{ast.unparse(node)[:40]}`", node)

    def _closure(self, node: ast.FunctionDef | ast.Lambda, frame: Frame) -> Closure:
        arguments = node.args
        positional = [*arguments.posonlyargs, *arguments.args]
        given = zip(positional[len(positional) - len(arguments.defaults) :], arguments.defaults)
        named = [pair for pair in zip(arguments.kwonlyargs, arguments.kw_defaults) if pair[1] is not None]
        defaults = {argument.arg: self.hold(self.expression(value)) for argument, value in (*given, *named)}
        return Closure(node, frame, defaults)

    def _around(self) -> Frame:
        """The frame as a function defined here sees it."""
        frame = Frame(
            self.frame.node, self.frame.names, outer=self.frame.outer, scopes=self.frame.scopes, path=self.frame.path
        )
        frame.bound, frame.declared = self.frame.bound, self.frame.declared
        return frame

    def _walrus(self, node: ast.NamedExpr, value: Value) -> None:
        self.store(node.target, value)

    def operands(self, *nodes: ast.expr, own: bool = False) -> list[Value]:
        """The values of the parts of an expression."""
        return self.in_order([lambda node=node: self.expression(node, own) for node in nodes])

    def _unary(self, node: ast.UnaryOp) -> Value:
        if isinstance(node.op, ast.Not):
            truth = self.condition(node.operand)
            if isinstance(truth, bool):
                return self.data.constant(not truth, literal=True)
            return Num("bool", code=f"(!{truth})")
        value = self.expression(node.operand)
        if isinstance(value, Never):
            return value
        if isinstance(value, Array):
            return self.array_unary(node.op, value, node)
        number = self.number(value)
        if number is not None and number.numpy and number.kind == "bool":
            return Num("bool", numpy=True, code=f"(!{number.code})") if isinstance(node.op, ast.Invert) else NEVER
        if number is None:
            found = self.finite(value)
            if found is None:
                raise Refused(f"an operation on {self.describe(value)}", node)
            operation = {ast.USub: operator.neg, ast.UAdd: operator.pos, ast.Invert: operator.invert}[type(node.op)]
            return self.data.apply(operation, operation, found)
        if isinstance(node.op, ast.UAdd):
            return number if number.kind != "bool" else Num("int", 0, 1, code=f"Int({number.code})")
        if number.kind == "float":
            if isinstance(node.op, ast.Invert):
                raise Refused("`~` of a float", node)
            return dataclasses.replace(number, code=f"(-{number.code})")
        code = number.code if number.kind == "int" else f"Int({number.code})"
        low, high = number.bounds or (None, None)
        if isinstance(node.op, ast.Invert):
            return Num("int", low and -high - 1, high and -low - 1, number.numpy, f"(~{code})")
        if low is None:
            return Num("int", numpy=number.numpy, code=f"subtract(0, {code})")
        return Num("int", -high, -low, number.numpy, f"(-{code})")

    def truth(self, value: Value, node: ast.AST | None = None) -> bool | str:
        """Whether a value counts as true: known now, or in C++."""
        match value:
            case Never():
                return "ask<bool>()"
            case Num(kind="bool"):
                return value.code
            case Num():
                return f"({value.code} != 0)"
            case Maybe():
                return f"({value.code}.some && {value.code}.value != 0)"
            case Obj():
                return self.data.truth(value)
            case Tup():
                return len(value.items) > 0
            case Items() | Keyed():
                return f"({value.code}.size() != 0)"
            case Indexed(once=False):
                return f"({value.size} != 0)"
        raise Refused(f"{self.describe(value)} as a condition", node)

    @staticmethod
    def _code(truth: bool | str) -> str:
        return truth if isinstance(truth, str) else "true" if truth else "false"

    def condition(self, node: ast.expr) -> bool | str:
        """`truth` of an expression whose value nobody wants: a list `and` a comparison is no value of one type."""
        if isinstance(node, ast.BoolOp):
            written, altered = len(self.lines), len(self._altered)
            try:
                stops = isinstance(node.op, ast.Or)
                truth = self.condition(node.values[0])
                for part in node.values[1:]:
                    if isinstance(truth, bool):
                        if truth == stops:
                            break
                        truth = self.condition(part)
                        continue
                    with self.apart() as lines:
                        other = self.condition(part)
                    truth = self._unless(truth, stops, lines, self._code(other))
                return truth
            except Refused as refused:
                del self.lines[written:], self._altered[altered:]
                with contextlib.suppress(Refused):
                    return self.truth(self.expression(node), node)
                raise refused from None
        return self.truth(self.expression(node), node)

    def _unless(self, truth: str, stops: bool, lines: list[str | Later], other: str) -> str:
        """`truth`, and when it is not `stops` the other after its lines."""
        if not lines:
            return f"({truth} {'||' if stops else '&&'} {other})"
        name = self.fresh("b")
        self.emit(f"bool {name} = {truth};")
        self.emit(f"if ({'!' if stops else ''}{name}) {{")
        self.lines += lines
        self.emit(f"{name} = {other};")
        self.emit("}")
        return name

    def _either(self, node: ast.BoolOp) -> Value:
        """`and`, `or`: the first operand that decides."""
        stops = isinstance(node.op, ast.Or)  # at a value that is true
        value = self.expression(node.values[0])
        for part in node.values[1:]:
            if isinstance(value, Never):
                return value
            truth = self.truth(value, part)
            if isinstance(truth, bool):
                if truth == stops:
                    return value
                value = self.expression(part)
                continue
            with self.apart() as lines:
                other = self.expression(part)
                if isinstance(other, Never):
                    self.ask()
            if self._is_bool(value) and self._is_bool(other) and not isinstance(other, Never):
                value = Num("bool", code=self._unless(truth, stops, lines, self._code(self.truth(other, part))))
                continue
            value = self.hold(value, node)
            truth = self._code(self.truth(value, part))
            value = self._merged(f"{'' if stops else '!'}{truth}", value, [], other, lines, node)
        return value

    def _is_bool(self, value: Value) -> bool:
        if isinstance(value, Never):
            return True
        if isinstance(value, Obj):
            return all(type(item) is bool for item in value.pool.items)
        return isinstance(value, Num) and value.kind == "bool"

    def _choice(self, node: ast.IfExp, own: bool) -> Value:
        truth = self.condition(node.test)
        if isinstance(truth, bool):
            return self.expression(node.body if truth else node.orelse, own)
        with self.apart() as first:
            a = self.expression(node.body, own)
        with self.apart() as second:
            b = self.expression(node.orelse, own)
        return self._merged(truth, a, first, b, second, node)

    def _merged(
        self, truth: str, a: Value, first: list[str | Later], b: Value, second: list[str | Later], node: ast.AST
    ) -> Value:
        """a after its lines when `truth`, else b after its own."""
        with self.apart() as lines:
            self.lines += first
            a = self.kept(a, node)
            first = lines
        with self.apart() as lines:
            self.lines += second
            b = self.kept(b, node)
            second = lines
        kind = self.join(self.type_of(a), self.type_of(b))
        if isinstance(kind, Never):
            self.ask()
            return kind
        if not first and not second and isinstance(kind, Num) and Never not in (type(a), type(b)):
            return dataclasses.replace(
                kind, code=f"({truth} ? {self.pack(kind, a, node)} : {self.pack(kind, b, node)})"
            )
        name = self.fresh("v")
        self.emit(f"{cell_type(kind)} {name}{{}};")
        self.emit(f"if ({truth}) {{")
        self.lines += first
        self._put(name, kind, a, node)
        self.emit("} else {")
        self.lines += second
        self._put(name, kind, b, node)
        self.emit("}")
        return self.new(self.read(kind, name))

    def new(self, value: Value) -> Value:
        """The value of a temporary variable, which nothing else has."""
        if isinstance(value, Array):
            return dataclasses.replace(value, whose="")
        return dataclasses.replace(value, fresh=True) if isinstance(value, _CONTAINERS) else value

    def _put(self, name: str, kind: Value, value: Value, node: ast.AST) -> None:
        if isinstance(value, Never):
            self.ask()
        else:
            self.emit(f"{name} = {self.pack(kind, value, node)};")

    def _compared(self, node: ast.Compare) -> Value:
        left = self.expression(node.left)
        if len(node.ops) == 1:
            return self.compare(node.ops[0], *self._next_to(left, node.comparators[0]), node)
        truth = self._chained(node, left, 0)
        return self.data.constant(truth, literal=True) if isinstance(truth, bool) else Num("bool", code=truth)

    def _next_to(self, left: Value, node: ast.expr, hold: bool = False) -> tuple[Value, Value]:
        """A value and the one of the expression that comes after it."""
        start = len(self._altered)
        with self.apart() as lines:
            right = self.expression(node)
            right = self.hold(right, node) if hold else right
        left = self.settled(left, start)
        self.lines += lines
        return left, right

    def _chained(self, node: ast.Compare, left: Value, i: int) -> bool | str:
        """Whether a < b < c from the operator `i` on: b is computed once, and c only when a < b."""
        last = i + 1 == len(node.ops)
        left, right = self._next_to(left, node.comparators[i], hold=not last)
        truth = self.truth(self.compare(node.ops[i], left, right, node))
        if last or truth is False:
            return truth
        with self.apart() as lines:
            rest = self._chained(node, right, i + 1)
        if truth is True:
            self.lines += lines
            return rest
        return self._unless(truth, False, lines, self._code(rest))

    def compare(self, op: ast.cmpop, a: Value, b: Value, node: ast.AST) -> Value:
        sign, function = _OPERATORS[type(op)]
        if isinstance(a, Never) or isinstance(b, Never):
            return NEVER
        if isinstance(op, (ast.In, ast.NotIn)):
            return self._contained(a, b, isinstance(op, ast.NotIn), node)
        if isinstance(op, (ast.Is, ast.IsNot)):
            return self._identical(a, b, isinstance(op, ast.IsNot), function, node)
        if self._go_by_element(a, b):
            return self.array_compare(op, a, b, node)
        x, y = self.number(a), self.number(b)
        equality = isinstance(op, (ast.Eq, ast.NotEq))
        if x is not None and y is not None and not (equality and (self._can_be_none(a) or self._can_be_none(b))):
            if x.kind != y.kind:
                kind = max(x.kind, y.kind, key=("bool", "int", "float").index)
                return Num("bool", code=f"({self.convert(x, kind)} {sign} {self.convert(y, kind)})")
            return Num("bool", code=f"({x.code} {sign} {y.code})")
        if equality and Maybe in (type(a), type(b)) and x is not None and y is not None:
            return self._maybe_equal(a, b, isinstance(op, ast.NotEq))
        if isinstance(a, Keyed) or isinstance(b, Keyed):
            return self.compare_sets(op, a, b, node)
        first, second = self.finite(a), self.finite(b)
        if first is not None and second is not None:
            with contextlib.suppress(Refused):
                return self.data.apply(function, function, first, second)
        if isinstance(a, Tup) and isinstance(b, Obj):
            b = Tup(tuple(self.unpacked(b, len(a.items)) or ())) if self._is_all_tuples(b) else b
        elif isinstance(b, Tup) and isinstance(a, Obj):
            a = Tup(tuple(self.unpacked(a, len(b.items)) or ())) if self._is_all_tuples(a) else a
        if isinstance(a, Tup) and isinstance(b, Tup):
            if equality:
                same = len(a.items) == len(b.items)
                parts = [self._code(self.truth(self.compare(ast.Eq(), *pair, node))) for pair in zip(a.items, b.items)]
                code = f"({' && '.join(parts) or 'true'})" if same else "false"
                return Num("bool", code=f"(!{code})" if isinstance(op, ast.NotEq) else code)
            if len(a.items) == len(b.items):
                x, y = self.order(a, node), self.order(b, node)
                kind = self.join(self.type_of(x), self.type_of(y))
                x, y = self.pack(kind, x, node), self.pack(kind, y, node)
                x, y = (x, y) if isinstance(op, (ast.Lt, ast.GtE)) else (y, x)
                strict = isinstance(op, (ast.Lt, ast.Gt))
                return Num("bool", code=f"({'' if strict else '!'}less({x}, {y}))")
        if equality:
            return self.equal_lists(a, b, isinstance(op, ast.NotEq), node)
        raise Refused(f"{self.describe(a)} {sign} {self.describe(b)}", node)

    @staticmethod
    def _is_all_tuples(value: Obj) -> bool:
        return all(type(item) is tuple for item in value.pool.items)

    def _maybe_equal(self, a: Value, b: Value, unequal: bool) -> Value:
        a, b = self.hold(a), self.hold(b)
        joined = self._join_objects(self.type_of(a), self.type_of(b))
        if not isinstance(joined, Maybe):
            joined = Maybe(self.type_of(self.number(a)))
        x, y = (
            self.hold(Maybe(joined.number, self.pack(joined, a))),
            self.hold(Maybe(joined.number, self.pack(joined, b))),
        )
        code = f"({x.code}.some == {y.code}.some && (!{x.code}.some || {x.code}.value == {y.code}.value))"
        return Num("bool", code=f"(!{code})" if unequal else code)

    def _identical(
        self, a: Value, b: Value, negated: bool, function: Callable[[Any, Any], Any], node: ast.AST
    ) -> Value:
        for value, other in ((a, b), (b, a)):
            if isinstance(other, Obj) and not other.axes and other.pool.items[0] is None:
                if isinstance(value, Maybe):
                    return Num("bool", code=f"{value.code}.some" if negated else f"(!{value.code}.some)")
                if not isinstance(value, Obj):
                    return self.data.constant(negated, literal=True)
        first, second = self.finite(a), self.finite(b)
        if not isinstance(a, Obj) or not isinstance(b, Obj):
            raise Refused("`is` of values that are computed", node)
        return self.data.apply(function, function, first, second)

    def _contained(self, item: Value, container: Value, negated: bool, node: ast.AST) -> Value:
        result = self.contains(item, container, node)
        if not negated or isinstance(result, Never):
            return result
        truth = self.truth(result)
        if isinstance(truth, bool):
            return self.data.constant(not truth, literal=True)
        return Num("bool", code=f"(!{truth})")

    # -- arithmetic ----------------------------------------------------------------------------------------------------

    def binary(self, op: ast.operator, a: Value, b: Value, node: ast.AST) -> Value:
        sign, function = _OPERATORS[type(op)]
        if isinstance(a, Never) or isinstance(b, Never):
            return NEVER
        if self._go_by_element(a, b):
            return self.array_binary(op, a, b, node)
        x, y = self.number(a), self.number(b)
        if x is not None and y is not None:
            return self._arithmetic(op, x, y, node)
        lists = (Items, Indexed)
        if isinstance(a, lists) or isinstance(b, lists):
            return self.concatenated(op, a, b, node)
        if isinstance(a, Keyed) or isinstance(b, Keyed):
            return self.combined(op, a, b, node)
        first, second = self.finite(a), self.finite(b)
        if first is None or second is None:
            raise Refused(f"{self.describe(a)} {sign} {self.describe(b)}", node)
        return self.data.apply(function, function, first, second)

    def _arithmetic(self, op: ast.operator, a: Num, b: Num, node: ast.AST) -> Num:
        numpy = a.numpy or b.numpy
        if numpy and a.kind == b.kind == "bool":
            raise Refused("numpy's bools have an arithmetic of their own", node)
        if "float" in (a.kind, b.kind):
            return Num("float", numpy=numpy, code=self._float_code(op, self.real(a), self.real(b), node))
        if isinstance(op, ast.Div):
            x, y = self.convert(a, "float"), self.convert(b, "float")
            return Num("float", numpy=numpy, code=self._float_code(op, x, y, node))
        if a.kind == b.kind == "bool" and isinstance(op, (ast.BitAnd, ast.BitOr, ast.BitXor)):
            sign = {ast.BitAnd: "&", ast.BitOr: "|", ast.BitXor: "^"}[type(op)]
            return Num("bool", code=f"bool({a.code} {sign} {b.code})")
        x, y = self.convert(a, "int"), self.convert(b, "int")
        bounds = _bounds(op, a.bounds, b.bounds)
        safe = bounds is not None and -_WIDE < bounds[0] and bounds[1] < _WIDE
        low, high = bounds if safe else (None, None)
        match op:
            case ast.Add() | ast.Sub() | ast.Mult():
                sign, name = {ast.Add: "+", ast.Sub: "-", ast.Mult: "*"}[type(op)], _CHECKED[type(op)]
                code = f"({x} {sign} {y})" if safe else f"{name}({x}, {y})"
            case ast.FloorDiv():
                code = f"floor_divide({x}, {y})"
            case ast.Mod():
                code = f"modulo({x}, {y})"
            case ast.Pow():
                if b.bounds is None or b.bounds[0] < 0:
                    if b.bounds is not None and b.bounds[1] < 0:
                        code = self._float_code(op, self.convert(a, "float"), self.convert(b, "float"), node)
                        return Num("float", numpy=numpy, code=code)
                    raise Refused("a power that is an int or a float", node)
                code = f"power({x}, {y})"
            case ast.BitAnd() | ast.BitOr() | ast.BitXor():
                code = f"({x} {_OPERATORS[type(op)][0]} {y})"
            case _:
                raise Refused(f"`{_OPERATORS[type(op)][0]}` of numbers that depend on the members", node)
        return Num("int", low, high, numpy, code)

    def _float_code(self, op: ast.operator, x: str, y: str, node: ast.AST) -> str:
        match op:
            case ast.Add() | ast.Sub() | ast.Mult():
                return f"({x} {_OPERATORS[type(op)][0]} {y})"
            case ast.Div():
                return f"({x} / {y})" if re.fullmatch(r"[\d.e+]*[1-9][\d.e+]*", y) else f"divide({x}, {y})"
            case ast.FloorDiv():
                return f"floor_divide({x}, {y})"
            case ast.Mod():
                return f"modulo({x}, {y})"
            case ast.Pow():
                return f"power({x}, {y})"
        raise Refused(f"`{_OPERATORS[type(op)][0]}` of a float", node)


_CHECKED = {ast.Add: "add", ast.Sub: "subtract", ast.Mult: "multiply"}


def _bounds(op: ast.operator, a: tuple[int, int] | None, b: tuple[int, int] | None) -> tuple[int, int] | None:
    """What an operation on ints is at least and at most."""
    if b is None or a is None and not isinstance(op, ast.Mod):
        return None
    match op:
        case ast.Add():
            return a[0] + b[0], a[1] + b[1]
        case ast.Sub():
            return a[0] - b[1], a[1] - b[0]
        case ast.Mult():
            corners = [x * y for x in a for y in b]
            return min(corners), max(corners)
        case ast.FloorDiv() if b[0] > 0:
            corners = [x // y for x in a for y in b]
            return min(corners), max(corners)
        case ast.Mod() if b[0] > 0:
            return (a[0], a[1]) if a and a[0] >= 0 and a[1] < b[0] else (0, b[1] - 1)
        case ast.Pow() if 0 <= b[0] and b[1] <= 8 and max(map(abs, a)) < 2**31:
            most = max(map(abs, a)) ** b[1]
            return (0 if a[0] >= 0 or b[0] == b[1] and b[0] % 2 == 0 else -most), max(most, 1)
        case ast.BitAnd() if a[0] >= 0 and b[0] >= 0:
            return 0, min(a[1], b[1])
        case ast.BitOr() | ast.BitXor() if a[0] >= 0 and b[0] >= 0:
            return 0, 2 ** max(a[1].bit_length(), b[1].bit_length()) - 1
    return None


def _is_no_value(node: ast.expr) -> bool:
    """A slice or `...`, between brackets."""
    return isinstance(node, ast.Slice) or isinstance(node, ast.Constant) and node.value is ...


def _is_changeable(item: Any) -> bool:
    return isinstance(item, _CHANGEABLE) or is_array(item)


def _is_iterator(value: Value) -> bool:
    return isinstance(value, Stream) or isinstance(value, Indexed) and value.once


def _in_a_list(answer: Any) -> Any:
    """An iterator would be used up by the first who reads it."""
    return list(answer) if hasattr(type(answer), "__next__") else answer
