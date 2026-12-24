"""Calls: Python's own functions and methods as C++, and the caller's functions, tabulated or written out."""

from __future__ import annotations

import ast
import bisect
import builtins
import collections
import contextlib
import dataclasses
import functools
import heapq
import inspect
import itertools
import math
import operator
import statistics
import sys
from collections.abc import Callable, Iterable, Mapping, Sequence
from types import FunctionType, ModuleType
from typing import Any

from .arrays import numpy_name
from .containers import Containers, Later
from .effects import effect_of
from .flow import CHANGING, DoesMore, Refused, flow_of
from .source import NoSource, source_of, unwrapped
from .tables import FEW, is_array
from .values import (
    NEVER,
    RAISED,
    Array,
    Closure,
    Indexed,
    Items,
    Keyed,
    Maybe,
    Method,
    Never,
    Num,
    Obj,
    Stream,
    Tup,
    Value,
    cell_type,
)

__all__ = ["Calls"]

#: sum() of floats adds what rounding lost since Python 3.12.
_SUM = "CompensatedSum" if sys.version_info >= (3, 12) else "PlainSum"
#: Whether an int among them is added as it is, and what that loses is forgotten.
_INTS_ARE_ADDED_PLAINLY = sys.version_info < (3, 14)
_DEEPEST = 12


class Calls(Containers):
    _target = ""  # the function that is being called, by its own name

    def attribute(self, value: Value, node: ast.Attribute) -> Value:
        if isinstance(value, Never):
            return value
        if isinstance(value, (Items, Keyed)) and node.attr not in CHANGING:
            return Method(value, node.attr)
        if isinstance(value, Array):
            return self.array_attribute(value, node.attr, node)
        if not isinstance(value, Obj):
            raise Refused(f"`.{node.attr}` of {self.describe(value)}", node)
        return self.data.apply(("attribute", node.attr), operator.attrgetter(node.attr), value)

    def call(self, node: ast.Call, own: bool = False) -> Value:
        """The answer of a call; `own`: when it is a list or an array, it is going to be changed."""
        if any(keyword.arg is None for keyword in node.keywords):
            raise Refused("`**` in a call", node)
        method = node.func.attr if isinstance(node.func, ast.Attribute) else None
        starred = [isinstance(argument, ast.Starred) for argument in node.args]
        inner = [argument.value if star else argument for argument, star in zip(node.args, starred)]
        inner += [keyword.value for keyword in node.keywords]
        if len(inner) == 1 and isinstance(inner[0], (ast.GeneratorExp, ast.ListComp)) and self._wants_truth(node.func):
            inner = [self.data.once(("truths", inner[0]), lambda whole=inner[0]: _truths(whole))]
        base, *found = self.in_order(
            [
                lambda: self.expression(node.func.value if method else node.func),
                *(lambda part=part: self.expression(part, own=method in CHANGING) for part in inner),
            ]
        )
        values: list[Value] = []
        for value, star in zip(found, starred):
            values += self._spread_out(value, node) if star else [value]
        named = {keyword.arg: value for keyword, value in zip(node.keywords, found[len(starred) :])}
        if method is None:
            return self.called(base, values, named, node, own)
        if isinstance(base, Obj) and not base.axes and isinstance(base.pool.items[0], (ModuleType, type)):
            return self.called(self.attribute(base, node.func), values, named, node, own)
        if any(isinstance(value, Never) for value in (base, *values, *named.values())):
            return NEVER
        if isinstance(base, Obj) and type(base.pool.items[0]).__name__ == "ufunc" and numpy_name(base.pool.items[0]):
            return self.ufunc_method(base, method, values, named, node)
        return self._method(base, method, values, named, node)

    def _wants_truth(self, function: ast.expr) -> bool:
        """Whether it is any() or all(), which only ask whether an element is true."""
        if not isinstance(function, ast.Name) or function.id not in ("any", "all"):
            return False
        found = self.lookup(function, quiet=True)
        return isinstance(found, Obj) and found.pool.items[0] in (any, all)

    def _spread_out(self, value: Value, node: ast.AST) -> list[Value]:
        """What `*value` is in a call."""
        count = None
        if isinstance(value, Tup):
            count = len(value.items)
        elif isinstance(value, Obj):
            counts = {len(item) for item in value.pool.items if hasattr(item, "__len__")}
            count = counts.pop() if len(counts) == 1 else None
        if count is None:
            raise Refused("`*` of a list in a call", node)
        return self.unpacked(value, count)

    def called(
        self, function: Value, values: list[Value], named: dict[str, Value], node: ast.AST, own: bool = False
    ) -> Value:
        """function(*values, **named)"""
        if isinstance(function, Never) or any(isinstance(value, Never) for value in (*values, *named.values())):
            return NEVER
        if isinstance(function, Closure):
            return self._inlined(
                function.node, function.frame.names, function.frame, values, named, function.defaults, node
            )
        if isinstance(function, Method):
            return self._method(function.base, function.name, values, named, node)
        if not isinstance(function, Obj):
            raise Refused(f"a call of {self.describe(function)}", node)
        if function.axes:
            self._ask_beforehand({id(item): item for item in function.pool.items}.values(), node)
            return self._tabulated("call", lambda call, *items: call(*items), [function, *values], named, node, 1 << 20)
        target = function.pool.items[0]
        handler = None
        with contextlib.suppress(TypeError):
            handler = _HANDLERS.get(target)
        if handler is None:
            return self._python(target, values, named, node, own)
        outside, self._target = self._target, target.__name__
        try:
            return getattr(self, handler)(node, values, named)
        except Refused:
            with contextlib.suppress(Refused):
                return self._tabulated(target, target, values, named, node, 1 << 20)
            raise
        finally:
            self._target = outside

    # -- the caller's functions ----------------------------------------------------------------------------------------

    def _tabulated(
        self,
        key: Any,
        function: Callable[..., Any],
        values: Sequence[Value],
        named: Mapping[str, Value],
        node: ast.AST,
        most: int,
    ) -> Value:
        """The call as Python answers it for everything the arguments can be."""
        found = [self.finite(value) for value in (*values, *named.values())]
        if None in found:
            raise Refused("a call with what is computed", node)
        given = [value.pool.items[0] for value in found if not value.axes]
        if "out" in named:
            raise Refused("`out=` in a call", node)
        self._ask_beforehand([key, *(item for item in given if callable(item))], node)
        names, most = tuple(named), self.few_numbers(found, most)
        count = len(values)

        def call(*items: Any) -> Any:
            answer = function(*items[:count], **dict(zip(names, items[count:])))
            return list(answer) if hasattr(type(answer), "__next__") else answer

        try:
            hash(key)
        except TypeError:
            key = ("unhashable", id(key))
        return self.data.apply(("call", key, names), call, *found, most=most)

    def _ask_beforehand(self, functions: Iterable[Any], node: ast.AST) -> None:
        """Refuses a call that does more than answer."""
        for function in functions:
            effect = effect_of(function, self.data.once("effects", dict)) if callable(function) else None
            if effect:
                raise DoesMore(f"`{_name(function)}` {effect}", node)

    def _python(
        self, target: Any, values: list[Value], named: dict[str, Value], node: ast.AST, own: bool = False
    ) -> Value:
        """A call of a Python function: a table when it is small, else its own source."""
        more: DoesMore | None = None
        name, in_numpy = _name(target), numpy_name(target)
        if in_numpy and (
            own or any(isinstance(value, Obj) and value.axes and self.is_array(value) for value in values)
        ):
            with contextlib.suppress(Refused):
                return self.numpy_call(in_numpy, values, named, node)
        try:
            return self._tabulated(target, target, values, named, node, FEW)
        except DoesMore as refused:
            more = refused
        except Refused:
            pass
        if in_numpy:
            try:
                return self.numpy_call(in_numpy, values, named, node)
            except Refused:
                with contextlib.suppress(Refused):
                    return self._tabulated(target, target, values, named, node, 1 << 20)
                raise
        source = None
        try:
            if isinstance(target, operator.itemgetter) and len(values) == 1:
                places = [self.item(values[0], self.data.constant(place), node) for place in target.__reduce__()[1]]
                return places[0] if len(places) == 1 else Tup(tuple(places))
            function, before, keywords = unwrapped(target)
            if not isinstance(function, FunctionType):
                raise Refused(f"`{name}` of what depends on the members", node)
            source = self.data.once(("source", function), lambda: source_of(function))
            constant = self.data.constant
            values = [*map(constant, before), *values]
            named = {**{key: constant(value) for key, value in keywords.items()}, **named}
            defaults = {**_defaults(source.node, function), **(function.__kwdefaults__ or {})}
            defaults = {key: constant(value) for key, value in defaults.items()}
            return self._inlined(source.node, source.names, None, values, named, defaults, node)
        except (NoSource, Refused) as reason:
            if more is not None:
                raise more from None
            with contextlib.suppress(Refused):
                return self._tabulated(target, target, values, named, node, 1 << 20)
            if isinstance(reason, NoSource):
                raise Refused(f"`{name}`: {reason}", node) from None
            message, line = reason.message, getattr(reason.node, "lineno", None)
            if source is not None and line is not None and not isinstance(reason, Elsewhere):
                message = f"{message} (line {line}, in `{name}`)"
            raise (Refused if source is None else Elsewhere)(message, node) from None

    def _inlined(
        self,
        function: ast.FunctionDef | ast.Lambda,
        names: Mapping[str, Any],
        outer: Any,
        values: list[Value],
        named: dict[str, Value],
        defaults: Mapping[str, Value],
        node: ast.AST,
    ) -> Value:
        """The body of a function in place of its call."""
        flow_of(function)
        frame = type(self.frame)(function, names, outer=outer, path=(*self.frame.path, node))
        if len(frame.path) > _DEEPEST:
            raise Refused("calls too deep, or a function that calls itself", node)
        arguments = function.args
        positional = [*arguments.posonlyargs, *arguments.args]
        given = {**dict(zip((argument.arg for argument in positional), values)), **named}
        parameters = [*positional, *arguments.kwonlyargs]
        if len(values) > len(positional) or given.keys() - {argument.arg for argument in parameters}:
            return NEVER  # a TypeError
        bound = []
        for argument in parameters:
            value = given.get(argument.arg, defaults.get(argument.arg))
            if value is None:
                return NEVER
            bound.append((argument, self._passed(value, node)))
        if _yields(function):
            return self._generated(frame, bound)
        body = [function.body] if isinstance(function, ast.Lambda) else function.body
        if body and isinstance(body[0], ast.Expr) and isinstance(body[0].value, ast.Constant):
            body = body[1:]
        whole = body[0] if isinstance(function, ast.Lambda) else None
        if len(body) == 1 and isinstance(body[0], ast.Return) and body[0].value is not None:
            whole = body[0].value
        if whole is not None and not any(isinstance(part, ast.NamedExpr) for part in ast.walk(whole)):
            frame.declared = self._declared
            with self.within(frame, []):
                for argument, value in bound:
                    self._parameter(frame, argument, value)
                return self.expression(whole)
        outside = self._declared, self._ends
        self._declared = frame.declared = {}
        self._ends = []
        try:
            with self.apart() as lines, self.within(frame, []):
                for argument, value in bound:
                    self._parameter(frame, argument, value)
                if whole is not None:
                    self._return(self.expression(whole), node)
                elif self.block(body):
                    self._return(None, function)
            lines[:0] = self._declarations(self._declared)
        finally:
            self._declared, self._ends = outside
        kind = self.types.get((frame.path, "return"), NEVER)
        if isinstance(kind, Never):
            self.emit("[&] {")
            self.lines += lines
            self.emit("}();")
            self.ask()
            return NEVER
        name = self.fresh()
        self.emit(f"{cell_type(kind)} {name} = [&]() -> {cell_type(kind)} {{")
        self.lines += lines
        self.emit("}();")
        return self.new(self.read(kind, name))

    def _generated(self, frame: Any, bound: list[tuple[ast.arg, Value]]) -> Stream:
        """What a generator function yields: its body, with what is done with an element where it yields one."""

        def run(body: Callable[[Value], None]) -> None:
            reader, reading, ends = self.frame, self.frame.scopes, self._ends
            start = len(self._altered)

            def give(value: Value) -> None:
                value, own_ends = self.hold(value), self._ends
                self._ends = ends
                try:
                    with self.within(reader, reading):
                        body(value)
                finally:
                    self._ends = own_ends

            try:
                with self.leaving() as end, self.within(frame, []):
                    frame.yields, frame.declared, self._ends = (give, end), self._declared, []
                    for argument, value in bound:
                        self._parameter(frame, argument, value)
                    self.block(frame.node.body)
            finally:
                self._ends = ends
            for _, value in bound:
                if any(self.altered(start, self.reads(value)).values()):
                    raise Refused("an argument of a generator is assigned while somebody goes through it", frame.node)

        return Stream(run)

    def _passed(self, value: Value, node: ast.AST) -> Value:
        """An argument, computed once. A list is not copied: a function that changes one it was given is refused."""
        if isinstance(value, (Items, Keyed)) and not self.steady(value.code):
            if value.code.isidentifier():
                return value
            if cell_type(value)[0] != "V" and not value.fresh:
                name = self.fresh()
                self.emit(f"const {cell_type(value)}& {name} = {value.code};")
                return dataclasses.replace(value, code=name, grow=None)
        return value if isinstance(value, (Indexed, Stream, Closure)) else self.hold(value, node)

    # -- methods -------------------------------------------------------------------------------------------------------

    def _method(self, base: Value, name: str, values: list[Value], named: dict[str, Value], node: ast.Call) -> Value:
        if isinstance(base, Obj):
            return self._method_of_data(base, name, values, named, node)
        if isinstance(base, Array):
            return self.array_method(base, name, values, named, node)
        if isinstance(base, Indexed) and base.like is not None and name in ("copy", "count", "index"):
            base = self.listed(base, node)
        kind = "list" if isinstance(base, Items) else "set" if getattr(base, "value", None) is None else "dict"
        method = getattr(self, f"_{kind}_{name}", None) if isinstance(base, (Items, Keyed)) else None
        if method is None:
            raise Refused(f"`.{name}()` of {self.describe(base)}", node)
        if name in CHANGING:
            if base.grow is None:
                raise Refused(f"`.{name}()` changes {self.describe(base)} that is in no variable", node)
            self.changes(base)
        try:
            inspect.signature(method).bind(node, base, *values, **named)
        except TypeError:
            raise Refused(f"`.{name}()` with these arguments", node) from None
        method(node, base, *values, **named)
        return self._result

    def _method_of_data(
        self, base: Obj, name: str, values: list[Value], named: dict[str, Value], node: ast.Call
    ) -> Value:
        first = next((item for item in base.pool.items if item is not None), None)
        containers = (list, dict, set, collections.deque, bytearray)
        if name in CHANGING and (isinstance(first, containers) or is_array(first)):
            raise self.not_its_own(node.func.value)
        if name == "copy" and self.is_array(base):
            return self.array_method(self.as_array(base, node), name, values, named, node)
        kinds = {type(item): item for item in base.pool.items if item is not None and item is not RAISED}
        self._ask_beforehand([getattr(item, name, None) for item in kinds.values()], node)
        if name == "copy" and isinstance(first, containers):
            if isinstance(first, dict):
                return self.keyed(self._method_of_data(base, "items", [], {}, node), node)
            return self.set_of(base, node) if isinstance(first, set) else self.listed(base, node)

        def call(item: Any, *arguments: Any, **keywords: Any) -> Any:
            return getattr(item, name)(*arguments, **keywords)

        try:
            return self._tabulated(("method", name), call, [base, *values], named, node, FEW)
        except Refused:
            if self.is_array(base):
                return self.array_method(self.as_array(base, node), name, values, named, node)
            functions = {getattr(type(item), name, None) for item in base.pool.items if item is not None}
            function = functions.pop() if len(functions) == 1 else None
            if isinstance(function, FunctionType):
                return self._python(function, [base, *values], named, node)
            if name == "get" and isinstance(first, dict) and len(values) == 2 and not named:
                key, default = self.hold(values[0], node), self.hold(values[1], node)
                truth = self.truth(self.contains(key, base, node))
                if isinstance(truth, str):
                    with self.apart() as lines:
                        there = self.item(base, key, node)
                    return self._merged(truth, there, lines, default, [], node)
            return self._tabulated(("method", name), call, [base, *values], named, node, 1 << 20)

    # What a method answers is put in `_result`; None, unless it says otherwise.
    _answered: Value | None = None

    @property
    def _result(self) -> Value:
        answered, self._answered = self._answered, None
        return self.data.constant(None, literal=True) if answered is None else answered

    def _push(self, base: Items, value: Value, node: ast.AST) -> None:
        value = self.kept(value, node)
        kind = self.join(base.item, self.type_of(value))
        base.grow(dataclasses.replace(base, item=kind, limit=None))
        self.emit(f"{base.code}.push({self.pack(kind, value, node)});")

    def _list_append(self, node: ast.Call, base: Items, value: Value) -> None:
        self._push(base, value, node)

    def _list_extend(self, node: ast.Call, base: Items, values: Value) -> None:
        if isinstance(values, Items) and values.code == base.code:
            values = self.copied(values, node)
        self.each(values, lambda value: self._push(base, value, node), node)

    def _list_insert(self, node: ast.Call, base: Items, at: Value, value: Value) -> None:
        number = self.number(at)
        value = self.kept(value, node)
        kind = self.join(base.item, self.type_of(value))
        base.grow(dataclasses.replace(base, item=kind, limit=None))
        place = f"bound({self.convert(number, 'int')}, {base.code}.size())"
        self.emit(f"{base.code}.insert({place}, {self.pack(kind, value, node)});")

    def _list_pop(self, node: ast.Call, base: Items, at: Value | None = None) -> None:
        at = self.data.constant(-1, literal=True) if at is None else at
        code = f"{base.code}.take_out({self._place(at, self.elements(base, node), node)})"
        self._answered = self._taken(base.item, code)

    def _taken(self, kind: Value, code: str) -> Value:
        name = self.fresh()
        self.emit(f"{cell_type(kind)} {name} = {code};")
        return self.new(self.read(kind, name))

    def _list_remove(self, node: ast.Call, base: Items, value: Value) -> None:
        self.emit(f"{base.code}.take_out(place({self._found(base, value, node)}, {base.code}.size()));")

    def _found(self, base: Items, value: Value, node: ast.AST) -> str:
        """The place of a value in a list; ValueError without one."""
        name = self.fresh("v")
        self.emit(f"Int {name} = -1;")
        value = self.hold(value, node)
        with self.leaving() as end:
            place = self.fresh("v")
            self.emit(f"Int {place} = 0;")

            def test(item: Value) -> None:
                same = self._code(self.truth(self.compare(ast.Eq(), item, value, node)))
                self.emit(f"if ({same}) {{ {name} = {place};")
                self.leave(end)
                self.emit("}")
                self.emit(f"++{place};")

            self.each(base, test, node)
        self.emit(f"if ({name} < 0) ask_python();")
        return name

    def _list_index(self, node: ast.Call, base: Items, value: Value) -> None:
        self._answered = Num("int", 0, base.limit, code=self._found(base, value, node))

    def _list_count(self, node: ast.Call, base: Items, value: Value) -> None:
        name = self.fresh("v")
        self.emit(f"Int {name} = 0;")
        value = self.hold(value, node)

        def count(item: Value) -> None:
            self.emit(f"{name} += {self._code(self.truth(self.compare(ast.Eq(), item, value, node)))};")

        self.each(base, count, node)
        self._answered = Num("int", 0, base.limit, code=name)

    def _list_clear(self, node: ast.Call, base: Items | Keyed) -> None:
        self.emit(f"{base.code}.clear();")

    def _list_reverse(self, node: ast.Call, base: Items) -> None:
        self.emit(f"{base.code}.reverse();")

    def _list_sort(self, node: ast.Call, base: Items, key: Value | None = None, reverse: Value | None = None) -> None:
        self._sort(base, key, reverse, node)

    def _list_copy(self, node: ast.Call, base: Items) -> None:
        self._answered = self.copied(base, node)

    def _dict_get(self, node: ast.Call, base: Keyed, key: Value, default: Value | None = None) -> None:
        default = self.data.constant(None, literal=True) if default is None else default
        self._answered = self.value_or(base, key, default, node)

    def _dict_items(self, node: ast.Call, base: Keyed) -> None:
        self._answered = self.pairs(base)

    def _dict_keys(self, node: ast.Call, base: Keyed) -> None:
        self._answered = self.elements(base, node)

    def _dict_values(self, node: ast.Call, base: Keyed) -> None:
        self._answered = Indexed(f"{base.code}.size()", lambda i: self._value_at(base, i), live=True)

    def _dict_most_common(self, node: ast.Call, base: Keyed, count: Value | None = None) -> None:
        pairs = self.listed(self.pairs(base), node, tag="pairs")
        by_count = self.data.constant(operator.itemgetter(1))
        self._sort(pairs, by_count, self.data.constant(True, literal=True), node)
        none = self.data.constant(None, literal=True)
        self._answered = pairs if count is None else self.sliced(pairs, (none, count, none), node)

    def _dict_setdefault(self, node: ast.Call, base: Keyed, key: Value, default: Value) -> None:
        default = self.kept(default, node)
        if isinstance(default, (Num, Obj, Maybe, Tup)):  # an argument is worked out, wanted or not
            default = self.hold(default, node)
        kind = self.join(base.value, self.type_of(default))
        wider = dataclasses.replace(base, key=self.join(base.key, self.as_key(key, node)), value=kind)
        base.grow(wider)
        held = self.hold(Num("int", code=self.key_code(wider, key, node))).code
        self.emit(f"if (!{base.code}.has({held})) {base.code}[{held}] = {self.pack(kind, default, node)};")
        self._answered = self._inner(wider, f"{base.code}.at({held})")

    def _dict_update(self, node: ast.Call, base: Keyed, other: Value) -> None:
        if base.default == 0 and not (isinstance(other, Keyed) and other.value):
            self.each(other, lambda item: self._counted(base, item, "+", node), node)
            return
        if base.default == 0:
            raise Refused("a Counter that is updated with a dict", node)
        if isinstance(other, Obj):
            other = self._method_of_data(other, "items", [], {}, node)
        pairs = self.pairs(other) if isinstance(other, Keyed) else other
        self.each(pairs, lambda pair: self.set_item(base, *self.unpacked(pair, 2), node), node)

    def _dict_subtract(self, node: ast.Call, base: Keyed, other: Value) -> None:
        if isinstance(other, Keyed) and other.value or base.default != 0:
            raise Refused("a dict that is subtracted", node)
        self.each(other, lambda item: self._counted(base, item, "-", node), node)

    def _counted(self, base: Keyed, item: Value, sign: str, node: ast.AST) -> None:
        wider = dataclasses.replace(base, key=self.join(base.key, self.as_key(item, node)))
        wider = dataclasses.replace(wider, value=self.join(wider.value, Num("int")))
        if base.grow is not None:
            base.grow(wider)
        self.emit(f"{base.code}[{self.key_code(wider, item, node)}] {sign}= 1;")

    def _dict_pop(self, node: ast.Call, base: Keyed, key: Value, default: Value | None = None) -> None:
        place = self.hold(Num("int", code=self.key_code(base, key, node))).code
        if default is None:
            self._answered = self._taken(base.value, f"{base.code}.at({place})")
        else:
            self._answered = self.hold(self.value_or(base, key, default, node), node)
        self.emit(f"{base.code}.erase({place});")

    def _dict_copy(self, node: ast.Call, base: Keyed) -> None:
        self._answered = self.keyed(base, node, default=base.default)

    def _dict_total(self, node: ast.Call, base: Keyed) -> None:
        self._dict_values(node, base)
        self._answered = self._sum(node, [self._result], {})

    _dict_clear = _set_clear = _list_clear

    def _set_add(self, node: ast.Call, base: Keyed, value: Value) -> None:
        wider = dataclasses.replace(base, key=self.join(base.key, self.as_key(value, node)))
        base.grow(wider)
        self.emit(f"{base.code}.add({self.entry(wider, value, node)});")

    def _set_discard(self, node: ast.Call, base: Keyed, value: Value) -> None:
        self.emit(f"{base.code}.discard({self.entry(base, value, node)});")

    def _set_remove(self, node: ast.Call, base: Keyed, value: Value) -> None:
        self.emit(f"{base.code}.remove({self.entry(base, value, node)});")

    def _set_pop(self, node: ast.Call, base: Keyed) -> None:
        self._answered = self._taken(base.key, f"{base.code}.pop()")

    def _set_update(self, node: ast.Call, base: Keyed, *others: Value) -> None:
        for other in others:
            other = self.listed(other, node, tag="others") if isinstance(other, Stream) else other
            source = self.elements(other, node)
            key = other.key if isinstance(other, Keyed) else self.as_key(source.at("0"), node)
            base = dataclasses.replace(base, key=self.join(base.key, key))
            base.grow(base)
            self.set_update(base, other, node)

    def _set_difference_update(self, node: ast.Call, base: Keyed, *others: Value) -> None:
        for other in others:
            self._take_from(base, other, node)

    def _set_copy(self, node: ast.Call, base: Keyed) -> None:
        self._answered = self.copied_set(base, node)

    def _as_set(self, value: Value, node: ast.AST) -> Value:
        return value if self._is_set(value) else self.set_of(value, node)

    def _set_union(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.combined(ast.BitOr(), base, self._as_set(other, node), node)

    def _set_intersection(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.combined(ast.BitAnd(), base, self._as_set(other, node), node)

    def _set_difference(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.combined(ast.Sub(), base, self._as_set(other, node), node)

    def _set_symmetric_difference(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.combined(ast.BitXor(), base, self._as_set(other, node), node)

    def _set_issubset(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.compare_sets(ast.LtE(), base, self._as_set(other, node), node)

    def _set_issuperset(self, node: ast.Call, base: Keyed, other: Value) -> None:
        self._answered = self.compare_sets(ast.GtE(), base, self._as_set(other, node), node)

    def _set_isdisjoint(self, node: ast.Call, base: Keyed, other: Value) -> None:
        common = self.combined(ast.BitAnd(), base, self._as_set(other, node), node)
        self._answered = self.hold(Num("bool", code=f"({common.code}.size() == 0)"))

    # -- heaps and sorted lists ----------------------------------------------------------------------------------------

    def _heap(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        """A function of heapq, on a list of numbers or of tuples of them."""
        name = self._target
        base, *items = values
        if not isinstance(base, Items) or base.grow is None or len(items) != (name not in ("heapify", "heappop")):
            raise Refused(f"`{name}` of {self.describe(base)}", node)
        self.changes(base)
        items = [self._in_numbers(item, node) for item in items]
        kind = self.type_of(self._in_numbers(self.read(base.item, "item"), node))
        for item in items:
            kind = self.join(kind, self.type_of(item))
        base.grow(dataclasses.replace(base, item=kind, limit=None if items else base.limit))
        if base.item != kind:  # from the next pass on
            return self.read(kind, "item")
        code = f"{name}({', '.join([base.code, *(self.pack(kind, item, node) for item in items)])})"
        if name in ("heapify", "heappush"):
            self.emit(f"{code};")
            return self.data.constant(None, literal=True)
        return NEVER if isinstance(kind, Never) else self._taken(kind, code)

    def _in_numbers(self, value: Value, node: ast.AST) -> Value:
        """A number, or a tuple of them, as something that C++ can order."""
        if isinstance(value, Never):
            return value
        if isinstance(value, Tup):
            return Tup(tuple(self._in_numbers(item, node) for item in value.items))
        number = None if self._can_be_none(value) else self.number(value)
        if number is None:
            raise Refused(f"a heap of {self.describe(value)}", node)
        return number if number.kind != "bool" else Num("int", 0, 1, code=self.convert(number, "int"))

    def _bisect(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        """bisect_left and bisect_right"""
        if len(values) != 2 or named:
            raise Refused(f"`{self._target}` with more than a list and an item", node)
        source, item = self._source(values[0], node), self.hold(values[1])
        low, high, middle = self.fresh("v"), self.fresh("v"), self.fresh()
        self.emit(f"Int {low} = 0, {high} = {source.size};")
        self.emit(f"while ({low} < {high}) {{")
        self.emit(f"const Int {middle} = ({low} + {high}) / 2;")
        if self._target.endswith("left"):
            below = self._code(self.truth(self.compare(ast.Lt(), source.at(middle), item, node)))
        else:
            below = f"!{self._code(self.truth(self.compare(ast.Lt(), item, source.at(middle), node)))}"
        self.emit(f"if ({below}) {low} = {middle} + 1; else {high} = {middle};")
        self.emit("}")
        return Num("int", 0, source.limit, code=low)

    def _insort(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if not isinstance(values[0], Items) or values[0].grow is None:
            raise Refused(f"`{self._target}` of {self.describe(values[0])}", node)
        item = self.hold(values[1])
        self.changes(values[0])
        self._list_insert(node, values[0], self._bisect(node, [values[0], item], named), item)
        return self.data.constant(None, literal=True)

    def _nsmallest(self, node: ast.AST, values: list[Value], named: dict[str, Value], most: bool = False) -> Value:
        count, items, *key = values
        made = self.listed(items, node, tag="sorted")
        self._sort(made, key[0] if key else named.get("key"), self.data.constant(most, literal=True), node)
        none, count = self.data.constant(None, literal=True), self.number(count)
        if count is None or count.kind == "float":
            raise Refused("a number of items that is no int", node)
        count = Num("int", code=f"larger({self.convert(count, 'int')}, Int{{0}})")
        return self.sliced(made, (none, count, none), node)

    def _nlargest(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._nsmallest(node, values, named, most=True)

    # -- builtins: numbers ---------------------------------------------------------------------------------------------

    def _one(self, values: list[Value], node: ast.AST) -> Num:
        """The only argument, a number."""
        number = self.number(values[0]) if len(values) == 1 else None
        if number is None:
            raise Refused("a call with something else than one number", node)
        return number

    def _int(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if not values:
            return self.data.constant(0, literal=True)
        number = self._one(values, node)
        if number.kind == "float":
            return Num("int", code=f"truncate({number.code})")
        return Num(
            "int", *(number.bounds or (None, None)), number.numpy and number.kind == "int", self.convert(number, "int")
        )

    def _float(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if not values:
            return self.data.constant(0.0, literal=True)
        return Num("float", code=self.real(self._one(values, node)))

    def _bool(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        truth = self.truth(values[0], node) if values else False
        return self.data.constant(truth, literal=True) if isinstance(truth, bool) else Num("bool", code=truth)

    def _abs(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if self.is_array(values[0]):
            return self.numpy_call("abs", values, named, node)
        number = self._one(values, node)
        if number.kind == "float":
            return dataclasses.replace(number, code=f"std::fabs({number.code})")
        low = high = None
        if number.bounds:
            low, high = sorted(map(abs, number.bounds))
            low = 0 if number.bounds[0] <= 0 <= number.bounds[1] else low
        return Num("int", low, high, number.numpy, f"magnitude({self.convert(number, 'int')})")

    def _round(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        digits = values[1] if len(values) > 1 else named.get("ndigits")
        number = self._one(values[:1], node)
        if digits is None or isinstance(digits, Obj) and not digits.axes and digits.pool.items[0] is None:
            if number.kind == "float":
                return Num("int", code=f"round_to_int({number.code})")
            return Num("int", *(number.bounds or (None, None)), code=self.convert(number, "int"))
        places = self.number(digits)
        if (
            number.kind != "float"
            or places is None
            or not places.bounds
            or not 0 <= places.bounds[0] <= places.bounds[1] < 20
        ):
            raise Refused("round() to these digits", node)
        if number.numpy:  # numpy scales, rounds and scales back
            if places.bounds[0] != places.bounds[1]:
                raise Refused("round() of a numpy number to digits that are computed", node)
            scale = f"{10.0 ** places.bounds[0]!r}"
            return Num("float", numpy=True, code=f"(std::nearbyint({number.code} * {scale}) / {scale})")
        return Num("float", code=f"round_to_digits({number.code}, {places.code})")

    def _divmod(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        a, b = (self.hold(value) for value in values)
        return Tup((self.binary(ast.FloorDiv(), a, b, node), self.binary(ast.Mod(), a, b, node)))

    def _pow(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        a, b = values
        return self.binary(ast.Pow(), a, b, node)

    def _len(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        (value,) = values
        if isinstance(value, Tup):
            return self.data.constant(len(value.items), literal=True)
        if isinstance(value, Obj):
            return self.data.apply("len", len, value)
        if isinstance(value, Keyed):
            return Num("int", 0, code=self.size(value, node))
        source = self.elements(value, node)
        if isinstance(source, Stream) or source.once:
            raise Refused("len() of an iterator", node)
        return Num("int", 0, source.limit, code=source.size)

    # -- builtins: over the elements -----------------------------------------------------------------------------------

    def _sum(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        start = values[1] if len(values) > 1 else named.get("start")
        name, line = self.fresh("s"), Later()
        self.emit(line)
        key = self.frame.path, "sum", node
        first = self.number(start) if start is not None else Num("int", 0, 0, code="Int{0}")
        if first is None and not self.is_array(start):
            raise Refused(f"a sum that starts with {self.describe(start)}", node)
        if first is not None and (first.kind == "float" or first.kind == "int" and start is not None):
            self.widen(key, dataclasses.replace(first, code="", low=None, high=None))
        of_arrays: list[Array] = []

        def add(item: Value) -> None:
            if self.is_array(item):
                of_arrays[:] = [self._add_array(name, item, node)]
                return
            number = self.number(item)
            if number is None:
                raise Refused(f"a sum of {self.describe(item)}", node)
            kind = self.widen(key, dataclasses.replace(number, code=""))
            if kind.kind != "float":
                self.emit(f"{name}.add({self.convert(number, 'int')});")
                return
            plainly: Any = _INTS_ARE_ADDED_PLAINLY and number.kind != "float"
            if _INTS_ARE_ADDED_PLAINLY and isinstance(item, Obj) and number.kind == "float":
                plainly = self.truth(self.data.apply("is an int", lambda each: isinstance(each, int), item))
            if plainly is True:
                self.emit(f"{name}.total += {self.real(number)};")
            elif plainly is False:
                self.emit(f"{name}.add({self.real(number)});")
            else:
                real = self.hold(Num("float", code=self.real(number))).code
                self.emit(f"if ({self._code(plainly)}) {name}.total += {real};")
                self.emit(f"else {name}.add({real});")

        source = values[0] if isinstance(values[0], (Items, Keyed, Obj)) else self.elements(values[0], node)
        self.each(source, add, node)
        if of_arrays or first is None:
            return self._sum_of_arrays(name, line, of_arrays, start, node)
        kind = self.types.get(key, Num("int", 0, 0))
        if kind.kind == "float":
            line.text = f"{'PlainSum' if kind.numpy else _SUM} {name};"
            if start is not None:
                line.text += f" {name}.total = {self.real(first)};"
            return self.hold(Num("float", numpy=kind.numpy, code=f"{name}.value()"))
        line.text = f"IntSum {name};"
        if start is not None:
            line.text += f" {name}.total = {self.convert(first, 'int')};"
        low = high = None
        limit = self.elements(values[0], node).limit
        if start is None and kind.bounds and limit is not None:
            low, high = min(0, kind.bounds[0] * limit), max(0, kind.bounds[1] * limit)
            if max(-low, high) >= 2**62:
                low = high = None
        return self.hold(Num("int", low, high, kind.numpy, f"{name}.value()"))

    def _prod(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        name, line = self.fresh("v"), Later()
        self.emit(line)
        key = self.frame.path, "prod", node
        first = self.number(named["start"]) if "start" in named else Num("int", 1, 1, code="Int{1}")

        def take(item: Value) -> None:
            number = self.number(item)
            if number is None:
                raise Refused(f"a product of {self.describe(item)}", node)
            kind = self.widen(key, self.join(dataclasses.replace(number, code=""), dataclasses.replace(first, code="")))
            if kind.kind == "float":
                self.emit(f"{name} = {name} * {self.real(number)};")
            else:
                self.emit(f"{name} = multiply({name}, {self.convert(number, 'int')});")

        self.each(values[0], take, node)
        kind = "float" if self.types.get(key, first).kind == "float" else "int"
        line.text = f"{'double' if kind == 'float' else 'Int'} {name} = {self.convert(first, kind)};"
        return Num(kind, code=name)

    def _any(self, node: ast.AST, values: list[Value], named: dict[str, Value], until: bool = True) -> Value:
        name = self.fresh("b")
        self.emit(f"bool {name} = {self._code(not until)};")
        with self.leaving() as end:

            def test(item: Value) -> None:
                truth = self._code(self.truth(item, node))
                self.emit(f"if ({'' if until else '!'}{truth}) {{")
                self.emit(f"{name} = {self._code(until)};")
                self.leave(end)
                self.emit("}")

            self.each(values[0], test, node)
        return Num("bool", code=name)

    def _all(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._any(node, values, named, until=False)

    def _max(self, node: ast.AST, values: list[Value], named: dict[str, Value], most: bool = True) -> Value:
        key, default = named.get("key"), named.get("default")
        default = default and self.hold(default, node)
        if isinstance(key, Obj) and not key.axes and key.pool.items[0] is None:
            key = None
        if len(values) > 1:
            numbers = [self.number(value) for value in values]
            if key is None and None not in numbers:
                return self._extreme_of(numbers, most)
            source: Value = Stream(lambda body: [body(value) for value in values], len(values))
        else:
            source = values[0]
        best, held, has = self.fresh("v"), self.fresh("v"), self.fresh("b")
        lines = Later(), Later()
        self.emit(f"bool {has} = false;")
        for line in lines:
            self.emit(line)
        site, order_site = (self.frame.path, "best", node), (self.frame.path, "order", node)

        def compare(item: Value) -> None:
            item = self.hold(self.kept(item, node), node)
            order = item if key is None else self.called(key, [item], {}, node)
            order = self.hold(self.order(order, node), node)
            if isinstance(order, Never):
                self.ask()
                return
            kind, order_kind = self.widen(site, self.type_of(item)), self.widen(order_site, self.type_of(order))
            new = self.pack(order_kind, order, node)
            if isinstance(order_kind, Num):
                test = f"{new} {'>' if most else '<'} {held}"
            else:
                test = f"less({held}, {new})" if most else f"less({new}, {held})"
            self.emit(f"if (!{has} || {test}) {{")
            self.emit(f"{has} = true;")
            self.emit(f"{held} = {new};")
            if key is not None or not isinstance(kind, Num):
                self.emit(f"{best} = {self.pack(kind, item, node)};")
            self.emit("}")

        self.each(source, compare, node)
        kind, order_kind = self.types.get(site, NEVER), self.types.get(order_site, NEVER)
        lines[0].text = f"{cell_type(order_kind)} {held}{{}};"
        if key is not None or not isinstance(kind, Num):
            lines[1].text = f"{cell_type(kind)} {best}{{}};"
            found = self.read(kind, best)
        else:
            found = self.read(kind, held)
        if default is not None:
            return self._merged(has, found, [], default, [], node)
        if len(values) == 1:
            self.emit(f"if (!{has}) ask_python();")
        return found

    def _min(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._max(node, values, named, most=False)

    def _extreme_of(self, numbers: list[Num], most: bool) -> Num:
        """max(a, b, ...) and min(a, b, ...) of numbers."""
        kind = max((number.kind for number in numbers), key=("bool", "int", "float").index)
        code = self.convert(numbers[0], kind)
        for number in numbers[1:]:
            code = f"{'larger' if most else 'smaller'}({code}, {self.convert(number, kind)})"
        low = high = None
        pick = max if most else min
        if kind == "int":
            lows = [number.bounds and number.bounds[0] for number in numbers]
            highs = [number.bounds and number.bounds[1] for number in numbers]
            low = None if None in lows else pick(lows)
            high = None if None in highs else pick(highs)
        return Num(kind, low, high, any(number.numpy for number in numbers), code)

    def _sorted(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        made = self.listed(values[0], node, tag="sorted")
        self._sort(made, named.get("key"), named.get("reverse"), node)
        return made

    def _sort(self, items: Items, key: Value | None, reverse: Value | None, node: ast.AST) -> None:
        backwards = self.truth(reverse) if reverse is not None else False
        if not isinstance(backwards, bool):
            raise Refused("a sort whose direction is computed", node)
        if isinstance(items.item, Never):
            return
        backwards = "true" if backwards else "false"
        if isinstance(key, Obj) and not key.axes and key.pool.items[0] is None:
            key = None
        if key is None and isinstance(items.item, Num) and items.item.kind != "bool":
            self.emit(f"sort<{backwards}>({items.code});")
            return

        def ordered(item: Value) -> Value:
            return self.order(item if key is None else self.called(key, [item], {}, node), node)

        source = self.elements(items, node)
        keys = self.listed(Indexed(source.size, lambda i: ordered(self.hold(source.at(i)))), node, tag="keys")
        if not isinstance(keys.item, Never):
            self.emit(f"sort<{backwards}>({items.code}, {keys.code});")

    # -- builtins: iterators -------------------------------------------------------------------------------------------

    def _source(self, value: Value, node: ast.AST, number: int = 0) -> Indexed:
        """The elements by their place, which a stream has to be put in a list for."""
        source = self.elements(value, node)
        if isinstance(source, Stream):
            source = self.elements(self.listed(source, node, tag=f"source {number}"), node)
        size = self.hold(Num("int", 0, source.limit, code=source.size)).code
        return dataclasses.replace(source, size=size)

    def _range(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        numbers = [self.number(value) for value in values]
        if any(number is None or number.kind == "float" for number in numbers):
            raise Refused("range() of something else than ints", node)
        numbers = [
            self.hold(dataclasses.replace(number, kind="int", code=self.convert(number, "int"))) for number in numbers
        ]
        zero, one = (Num("int", i, i, code=f"Int{{{i}}}") for i in (0, 1))
        start, stop, step = ([zero, *numbers, one] if len(numbers) == 1 else [*numbers, one])[:3]
        low = high = limit = None
        if start.bounds and stop.bounds and step.bounds and step.bounds[0] == step.bounds[1] != 0:
            by = step.bounds[0]
            ends = (start.bounds[0], stop.bounds[1]) if by > 0 else (start.bounds[1], stop.bounds[0])
            limit = len(range(*ends, by))
            low, high = (ends[0], max(ends[1] - 1, ends[0])) if by > 0 else (min(ends[1] + 1, ends[0]), ends[0])
        by_one = step.code == "Int{1}"
        size = f"steps({start.code}, {stop.code}, {step.code})"
        if by_one and start.code == "Int{0}":
            size = stop.code if stop.bounds and stop.bounds[0] >= 0 else f"larger({stop.code}, Int{{0}})"
        size = self.hold(Num("int", code=size)).code

        def at(i: str) -> Value:
            offset = i if by_one else f"{i} * {step.code}"
            return Num(
                "int", low, high, code=offset if start.code == "Int{0}" and by_one else f"({start.code} + {offset})"
            )

        return Indexed(size, at, limit, span=(start.code, stop.code, step.code))

    def _enumerate(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        start = values[1] if len(values) > 1 else named.get("start")
        first = self.hold(self.number(start)) if start is not None else Num("int", 0, 0, code="Int{0}")
        source = self.elements(values[0], node)
        if isinstance(source, Stream):
            source = self._source(values[0], node)
        bounds = (
            first.bounds and source.limit is not None and (first.bounds[0], first.bounds[1] + max(source.limit - 1, 0))
        )

        def at(i: str) -> Value:
            code = i if first.code == "Int{0}" else f"({first.code} + {i})"
            return Tup((Num("int", *(bounds or (None, None)), code=code), source.at(i)))

        return Indexed(source.size, at, source.limit, once=True)

    def _zip(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        sources = [self._source(value, node, number) for number, value in enumerate(values)]
        if not sources:
            return Indexed("Int{0}", lambda _: NEVER, 0)
        size = sources[0].size
        strict = self.truth(named["strict"]) if "strict" in named else False
        for source in sources[1:]:
            if strict:
                self.emit(f"if ({self._code(strict)} && {source.size} != {sources[0].size}) ask_python();")
            size = f"smaller({size}, {source.size})"
        limits = [source.limit for source in sources if source.limit is not None]
        size = self.hold(Num("int", code=size)).code
        return Indexed(
            size, lambda i: Tup(tuple(source.at(i) for source in sources)), min(limits, default=None), once=True
        )

    def _reversed(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        source = self._source(values[0], node)
        return Indexed(source.size, lambda i: source.at(f"({source.size} - 1 - {i})"), source.limit, once=True)

    def _map(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        function, *rest = values
        if len(rest) == 1:
            source = self.elements(rest[0], node)
            run = lambda body: self.each(rest[0], lambda item: body(self.called(function, [item], {}, node)), node)  # noqa: E731
            return Stream(run, source.limit)
        source = self._zip(node, rest, {})
        run = lambda body: self.each(  # noqa: E731
            source, lambda items: body(self.called(function, list(items.items), {}, node)), node
        )
        return Stream(run, source.limit)

    def _filter(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        function, items = values

        def run(body: Callable[[Value], None]) -> None:
            def test(item: Value) -> None:
                none = isinstance(function, Obj) and not function.axes and function.pool.items[0] is None
                truth = self._code(self.truth(item if none else self.called(function, [item], {}, node)))
                self.emit(f"if ({truth}) {{")
                body(item)
                self.emit("}")

            self.each(items, test, node)

        return Stream(run, self.elements(items, node).limit)

    def _iter(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        (value,) = values
        source = self.elements(value, node)
        return source if isinstance(source, Stream) else dataclasses.replace(source, once=True)

    def _next(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        values = [values[0], *(self.hold(default, node) for default in values[1:])]
        has, name, line = self.fresh("b"), self.fresh("v"), Later()
        self.emit(f"bool {has} = false;")
        self.emit(line)
        key = self.frame.path, "next", node
        with self.leaving() as end:

            def take(item: Value) -> None:
                item = self.kept(item, node)
                kind = self.widen(key, self.type_of(item))
                self.emit(f"{name} = {self.pack(kind, item, node)};")
                self.emit(f"{has} = true;")
                self.leave(end)

            self.each(values[0], take, node)
        kind = self.types.get(key, NEVER)
        line.text = f"{cell_type(kind)} {name}{{}};"
        if len(values) > 1:
            return self._merged(has, self.read(kind, name), [], values[1], [], node)
        self.emit(f"if (!{has}) ask_python();")
        return self.read(kind, name)

    # -- builtins: containers ------------------------------------------------------------------------------------------

    def _list(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if not values:
            return self.listed(Stream(lambda body: None, 0), node)
        if isinstance(values[0], Items):
            return self.copied(values[0], node)
        return self.listed(values[0], node)

    def _tuple(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if values and isinstance(values[0], Tup):
            return values[0]
        return dataclasses.replace(self._list(node, values, named), like=tuple)

    def _set(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self.set_of(values[0] if values else Stream(lambda body: None, 0), node)

    def _dict(self, node: ast.AST, values: list[Value], named: dict[str, Value], default: Any = None) -> Value:
        if named:
            raise Refused("dict() with names", node)
        value = values[0] if values else Stream(lambda body: None, 0)
        if isinstance(value, Obj) and all(isinstance(item, dict) for item in value.pool.items):
            value = self._method_of_data(value, "items", [], {}, node)
        return self.keyed(value, node, default=default)

    def _defaultdict(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        make = values[0] if values else None
        if isinstance(make, Closure) and isinstance(make.node, ast.Lambda) and isinstance(make.node.body, ast.Constant):
            zero = make.node.body.value
            factory = type(zero) if zero in (0, 0.0) else None
        else:
            factory = make.pool.items[0] if isinstance(make, Obj) and not make.axes else None
        if factory not in (int, float, bool, list, set):
            raise Refused("a defaultdict of something else than int, float, bool, list or set", node)
        return self._dict(node, values[1:], named, factory)

    def _counter(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if named or values and (isinstance(values[0], Keyed) and values[0].value is not None):
            raise Refused("Counter() of a dict", node)
        name, line = self.fresh(), Later()
        self.emit(line)
        key = self.frame.path, "counter", node
        empty = Keyed(NEVER, Num("int"), 0)

        def count(item: Value) -> None:
            kind = self.widen(key, Keyed(self.as_key(item, node), Num("int"), 0))
            self.emit(f"{name}[{self.key_code(kind, item, node)}] += 1;")

        if values:
            if isinstance(values[0], Obj) and any(isinstance(item, dict) for item in values[0].pool.items):
                raise Refused("Counter() of a dict", node)
            self.each(values[0], count, node)
        made = self.types.get(key, empty)
        line.text = f"{cell_type(made)} {name};"
        return dataclasses.replace(made, code=name, fresh=True)

    # -- math ----------------------------------------------------------------------------------------------------------

    def _library(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        """A function of the C library, which Python's math calls too."""
        name = self._target
        numbers = [self.number(value) for value in values]
        if None in numbers or named:
            raise Refused(f"math.{name} of something else than numbers", node)
        held = [self.hold(Num("float", code=self.real(number))).code for number in numbers]
        if name == "log" and len(held) == 2:
            parts = [self.hold(Num("float", code=f"checked(std::log({code}), {code})")).code for code in held]
            return Num("float", code=f"divide({parts[0]}, {parts[1]})")
        return Num("float", code=f"checked(std::{name}({', '.join(held)}), {', '.join(held)})")

    def _whole(self, node: ast.AST, values: list[Value], named: dict[str, Value], how: str) -> Value:
        number = self._one(values, node)
        if number.kind != "float":
            return Num("int", *(number.bounds or (None, None)), code=self.convert(number, "int"))
        return Num("int", code=f"truncate(std::{how}({number.code}))")

    def _floor(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._whole(node, values, named, "floor")

    def _ceil(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._whole(node, values, named, "ceil")

    def _trunc(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._whole(node, values, named, "trunc")

    def _fsum(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        name = self.fresh("s")
        self.emit(f"ExactSum {name};")

        def add(item: Value) -> None:
            number = self.number(item)
            if number is None:
                raise Refused(f"a sum of {self.describe(item)}", node)
            self.emit(f"{name}.add({self.real(number)});")

        self.each(values[0], add, node)
        return self.hold(Num("float", code=f"{name}.value()"))

    def _fabs(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return Num("float", code=f"std::fabs({self.real(self._one(values, node))})")

    def _is_what(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return Num("bool", code=f"std::{self._target}({self.real(self._one(values, node))})")

    def _isclose(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        given = [
            *values,
            named.get("rel_tol", self.data.constant(1e-09)),
            named.get("abs_tol", self.data.constant(0.0)),
        ]
        numbers = [self.number(value) for value in given]
        if None in numbers or len(given) != 4:
            raise Refused("math.isclose of something else than numbers", node)
        return Num("bool", code=f"is_close({', '.join(map(self.real, numbers))})")

    def _degrees(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return Num("float", code=f"({self.real(self._one(values, node))} * {180.0 / math.pi!r})")

    def _radians(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return Num("float", code=f"({self.real(self._one(values, node))} * {math.pi / 180.0!r})")

    def _hypot(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        numbers = [self.number(value) for value in values]
        if None in numbers or not numbers:
            raise Refused("math.hypot of something else than numbers", node)
        return self._norm([self.real(number) for number in numbers])

    def _norm(self, codes: list[str]) -> Num:
        name = self.fresh("v")
        self.emit(f"double {name}[] = {{{', '.join(codes)}}};")
        return self.hold(Num("float", code=f"norm({name}, {len(codes)})"))

    def _dist(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        points = []
        for value in values:
            count = len(value.items) if isinstance(value, Tup) else 0
            if isinstance(value, Array):
                count = value.limits[0] if value.limits[0] == value.least[0] else 0
            if isinstance(value, Obj):
                counts = {len(item) for item in value.pool.items if hasattr(item, "__len__")}
                count = counts.pop() if len(counts) == 1 else 0
            points.append([self.number(item) for item in self.unpacked(value, count) or []])
        if len(points) != 2 or not points[0] or len(points[0]) != len(points[1]) or None in (*points[0], *points[1]):
            raise Refused("math.dist of something else than two points", node)
        return self._norm([f"{self.real(a)} - {self.real(b)}" for a, b in zip(*points)])

    # -- itertools -----------------------------------------------------------------------------------------------------

    def _pairwise(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        source = self._source(values[0], node)
        size = self.hold(Num("int", code=f"larger({source.size} - 1, Int{{0}})")).code
        limit = None if source.limit is None else max(source.limit - 1, 0)
        return Indexed(size, lambda i: Tup((source.at(i), source.at(f"({i} + 1)"))), limit, once=True)

    def _combinations(
        self, node: ast.AST, values: list[Value], named: dict[str, Value], ordered: bool = False
    ) -> Value:
        length = self.number(values[1]) if len(values) > 1 else None
        count = length.bounds[0] if length and length.bounds and length.bounds[0] == length.bounds[1] else 0
        if not 1 <= count <= (2 if ordered else 4):
            raise Refused("combinations of this many", node)
        source = self._source(values[0], node)

        def run(body: Callable[[Value], None]) -> None:
            began = len(self._altered)

            def level(items: tuple[Value, ...], places: tuple[str, ...]) -> None:
                if len(items) == count:
                    body(Tup(items))
                    return
                i = self.fresh("i")
                start = "0" if ordered or not places else f"{places[-1]} + 1"
                self.emit(f"for (Int {i} = {start}; {i} < {source.size}; ++{i}) {{")
                if ordered and places:
                    self.emit(f"if ({i} == {places[-1]}) continue;")
                level((*items, self.hold(source.at(i))), (*places, i))
                self.emit("}")

            level((), ())
            self.goes_through(began, source, node)

        limit = source.limit
        limit = limit and (math.perm if ordered else math.comb)(limit, count)
        return Stream(run, limit)

    def _permutations(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return self._combinations(node, values, named, ordered=True)

    def _product(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        sources = [self._source(value, node, number) for number, value in enumerate(values)]
        if "repeat" in named:
            times = self.number(named["repeat"])
            if not times.bounds or times.bounds[0] != times.bounds[1] or times.bounds[0] > 4:
                raise Refused("a product repeated this many times", node)
            sources *= times.bounds[0]

        def run(body: Callable[[Value], None]) -> None:
            def level(items: tuple[Value, ...]) -> None:
                if len(items) == len(sources):
                    body(Tup(items))
                else:
                    self.each(sources[len(items)], lambda item: level((*items, item)), node)

            level(())

        limits = [source.limit for source in sources]
        return Stream(run, None if None in limits else math.prod(limits))

    def _chain(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        limits = [self.elements(value, node).limit for value in values]

        def run(body: Callable[[Value], None]) -> None:
            for value in values:
                self.each(value, body, node)

        return Stream(run, None if None in limits else sum(limits))

    def _flattened(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        return Stream(lambda body: self.each(values[0], lambda row: self.each(row, body, node), node))

    def _groupby(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        key = values[1] if len(values) > 1 else named.get("key")
        if isinstance(key, Obj) and not key.axes and key.pool.items[0] is None:
            key = None
        source = self._source(values[0], node)

        def run(body: Callable[[Value], None]) -> None:
            def key_at(place: str) -> Value:
                item = self.hold(source.at(place))
                return self.hold(item if key is None else self.called(key, [item], {}, node))

            began = len(self._altered)
            start, first, end = self.fresh("v"), self.fresh(), self.fresh("v")
            self.emit(f"Int {start} = 0;")
            self.emit(f"while ({start} < {source.size}) {{")
            self.emit(f"const Int {first} = {start};")
            value = key_at(first)
            self.emit(f"Int {end} = {first} + 1;")
            self.emit(f"for (; {end} < {source.size}; ++{end}) {{")
            same = self._code(self.truth(self.compare(ast.Eq(), key_at(end), value, node)))
            self.emit(f"if (!{same}) break;")
            self.emit("}")
            self.emit(f"{start} = {end};")
            size = self.hold(Num("int", 1, source.limit, code=f"({end} - {first})")).code
            body(Tup((value, Indexed(size, lambda i: source.at(f"({first} + {i})"), source.limit, once=True))))
            self.emit("}")
            self.goes_through(began, source, node)

        return Stream(run, source.limit)

    def _islice(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        items, *parts = values
        none = self.data.constant(None, literal=True)
        start, stop, step = [none, *parts, none] if len(parts) == 1 else [*parts, none][:3]
        source = self._source(items, node)
        for part in (start, stop):
            number = self.number(part)
            if number is not None and not (number.bounds and number.bounds[0] >= 0):
                self.emit(f"if ({number.code} < 0) ask_python();")
        whole = dataclasses.replace(source, once=False)
        return dataclasses.replace(self.elements(self.sliced(whole, (start, stop, step), node), node), once=True)

    def _takewhile(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        function, items = values

        def run(body: Callable[[Value], None]) -> None:
            with self.leaving() as end:

                def step(item: Value) -> None:
                    truth = self._code(self.truth(self.called(function, [item], {}, node)))
                    self.emit(f"if (!{truth}) {{")
                    self.leave(end)
                    self.emit("}")
                    body(item)

                self.each(items, step, node)

        return Stream(run, self.elements(items, node).limit)

    def _starmap(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        function, rows = values

        def run(body: Callable[[Value], None]) -> None:
            self.each(rows, lambda row: body(self.called(function, self._spread_out(row, node), {}, node)), node)

        return Stream(run, self.elements(rows, node).limit)

    # -- statistics ----------------------------------------------------------------------------------------------------

    def _mean(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        items = self._numbers_of(values, node)
        return self.hold(Num("float", code=f"mean({items.code})"))

    def _spread(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        """variance, stdev and those of a whole population."""
        name = self._target
        items = self._numbers_of(values, node)
        code = f"variance({items.code}, {0 if name.startswith('p') else 1})"
        return self.hold(Num("float", code=f"std::sqrt({code})" if name.endswith("stdev") else code))

    def _numbers_of(self, values: list[Value], node: ast.AST) -> Items:
        """A list of floats."""
        source = self.elements(values[0], node)

        def run(body: Callable[[Value], None]) -> None:
            def give(item: Value) -> None:
                number = self.number(item)
                if number is None:
                    raise Refused(f"a mean of {self.describe(item)}", node)
                body(Num("float", code=self.convert(number, "float")))

            self.each(values[0] if isinstance(values[0], (Items, Keyed, Obj)) else source, give, node)

        if len(values) != 1:
            raise Refused("a mean with more than the numbers", node)
        return self.listed(Stream(run, source.limit), node, tag="numbers")

    def _reduce(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        function, items, *initial = values
        key = self.frame.path, "reduce", node
        name, has, line = self.fresh("v"), self.fresh("b"), Later()
        self.emit(line)
        self.emit(f"bool {has} = {self._code(bool(initial))};")

        def put(value: Value) -> None:
            value = self.kept(value, node)
            self.emit(f"{name} = {self.pack(self.widen(key, self.type_of(value)), value, node)};")

        if initial:
            put(initial[0])

        def step(item: Value) -> None:
            if not initial:
                self.emit(f"if (!{has}) {{")
                put(item)
                self.emit(f"{has} = true;")
                self.emit("} else {")
            put(self.called(function, [self.hold(self.read(self.types.get(key, NEVER), name)), item], {}, node))
            if not initial:
                self.emit("}")

        self.each(items, step, node)
        kind = self.types.get(key, NEVER)
        line.text = f"{cell_type(kind)} {name}{{}};"
        self.emit(f"if (!{has}) ask_python();")
        return self.read(kind, name)

    def _operator(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        """operator.add(a, b) and the like."""
        a, b = values
        op = _OPERATIONS[self._target]()
        return self.compare(op, a, b, node) if isinstance(op, ast.cmpop) else self.binary(op, a, b, node)

    def _fromkeys(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        keys, *value = values
        value = value[0] if value else self.data.constant(None, literal=True)
        if isinstance(value, (Items, Keyed)):
            raise Refused("dict.fromkeys with one list for every key", node)
        source = self.elements(keys, node)
        pairs = Stream(lambda body: self.each(source, lambda key: body(Tup((key, value))), node), source.limit)
        return self.keyed(pairs, node)

    def _accumulate(self, node: ast.AST, values: list[Value], named: dict[str, Value]) -> Value:
        if len(values) > 1 or "func" in named:
            raise Refused("accumulate with a function", node)
        initial = named.get("initial")
        key = self.frame.path, "accumulate", node

        def run(body: Callable[[Value], None]) -> None:
            total, has, line = self.fresh("v"), self.fresh("b"), Later()
            self.emit(line)
            self.emit(f"bool {has} = {self._code(initial is not None)};")
            if initial is not None:
                kind = self.widen(key, self._running(self.number(initial)))
                self.emit(f"{total} = {self.pack(kind, initial, node)};")
                body(self.hold(self.read(kind, total)))

            def add(item: Value) -> None:
                number = self.number(item)
                if number is None:
                    raise Refused(f"accumulate of {self.describe(item)}", node)
                kind = self.widen(key, self._running(number))
                number = self.hold(number)
                more = self.binary(ast.Add(), self.read(kind, total), number, node)
                self.emit(f"{total} = {has} ? {self.pack(kind, more, node)} : {self.pack(kind, number, node)};")
                self.emit(f"{has} = true;")
                body(self.hold(self.read(kind, total)))

            self.each(values[0], add, node)
            kind = self.types.get(key, NEVER)
            line.text = f"{cell_type(kind)} {total}{{}};"

        limit = self.elements(values[0], node).limit
        return Stream(run, limit if limit is None or initial is None else limit + 1)

    @staticmethod
    def _running(number: Num) -> Num:
        return Num("float" if number.kind == "float" else "int", numpy=number.numpy)


_OPERATIONS: dict[str, type] = {
    "add": ast.Add, "sub": ast.Sub, "mul": ast.Mult, "truediv": ast.Div, "floordiv": ast.FloorDiv, "mod": ast.Mod,
    "pow": ast.Pow, "eq": ast.Eq, "ne": ast.NotEq, "lt": ast.Lt, "le": ast.LtE, "gt": ast.Gt, "ge": ast.GtE,
}  # fmt: skip


def _truths(node: ast.GeneratorExp | ast.ListComp) -> ast.expr:
    """The same, with `not not element` for an element that is an `and` or an `or`."""
    if not isinstance(node.elt, ast.BoolOp):
        return node
    opposite = ast.copy_location(ast.UnaryOp(ast.Not(), node.elt), node.elt)
    element = ast.copy_location(ast.UnaryOp(ast.Not(), opposite), node.elt)
    return ast.copy_location(type(node)(element, node.generators), node)


class Elsewhere(Refused):
    """What stops a function in one that it calls: the node is the call, and the message has the place."""


def _name(function: Any) -> str:
    return getattr(function, "__name__", type(function).__name__)


def _yields(function: ast.FunctionDef | ast.Lambda) -> bool:
    waiting = [] if isinstance(function, ast.Lambda) else list(function.body)
    while waiting:
        part = waiting.pop()
        if isinstance(part, (ast.Yield, ast.YieldFrom)):
            return True
        if not isinstance(part, (ast.FunctionDef, ast.Lambda)):
            waiting += ast.iter_child_nodes(part)
    return False


def _defaults(node: ast.FunctionDef | ast.Lambda, function: FunctionType) -> dict[str, Any]:
    positional = [argument.arg for argument in (*node.args.posonlyargs, *node.args.args)]
    values = function.__defaults__ or ()
    return dict(zip(positional[len(positional) - len(values) :], values))


_HANDLERS: dict[Any, str] = {
    **{
        getattr(builtins, name): f"_{name}"
        for name in (
            "abs all any bool dict divmod enumerate filter float int iter len list map max min next pow range reversed round "
            "set sorted sum zip"
        ).split()
    },
    tuple: "_tuple",
    frozenset: "_set",
    collections.Counter: "_counter",
    collections.defaultdict: "_defaultdict",
    **{
        getattr(math, name): f"_{name}"
        for name in "ceil degrees dist fabs floor fsum hypot isclose prod radians trunc".split()
    },
    **{getattr(math, name): "_is_what" for name in ("isnan", "isinf", "isfinite")},
    **{
        getattr(math, name): "_library"
        for name in (
            "acos asin atan atan2 cbrt copysign cos cosh exp exp2 expm1 fmod log log10 log1p log2 pow sin sinh sqrt "
            "tan tanh"
        ).split()
    },
    **{
        getattr(itertools, name): f"_{name}"
        for name in (
            "accumulate chain combinations groupby islice pairwise permutations product starmap takewhile"
        ).split()
    },
    itertools.chain.from_iterable: "_flattened",
    dict.fromkeys: "_fromkeys",
    functools.reduce: "_reduce",
    **{getattr(operator, name): "_operator" for name in _OPERATIONS},
    **{getattr(heapq, name): "_heap" for name in "heapify heappop heappush heappushpop heapreplace".split()},
    heapq.nsmallest: "_nsmallest",
    heapq.nlargest: "_nlargest",
    **{getattr(bisect, name): "_bisect" for name in ("bisect_left", "bisect_right")},
    **{getattr(bisect, name): "_insort" for name in ("insort_left", "insort_right")},
    **{getattr(statistics, name): "_mean" for name in ("mean", "fmean")},
    **{getattr(statistics, name): "_spread" for name in ("pstdev", "pvariance", "stdev", "variance")},
}
