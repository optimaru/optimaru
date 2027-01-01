"""Calls: finds the method that translates one of Python's own functions, and tabulates or inlines the caller's."""

from __future__ import annotations

import ast
import bisect
import builtins
import collections
import contextlib
import dataclasses
import functools
import heapq
import itertools
import math
import operator
import statistics
from collections.abc import Callable, Iterable, Mapping, Sequence
from types import FunctionType, ModuleType
from typing import Any

from .effects import effect_of
from .flow import CHANGING, DoesMore, Refused, flow_of
from .frame import Frame
from .library_calls import OPERATIONS, LibraryCalls
from .numpy_calls import numpy_name
from .source import NoSource, source_of, unwrapped
from .tables import FEW
from .values import NEVER, Array, Closure, Indexed, Items, Keyed, Method, Never, Obj, Stream, Tup, Value, cell_type

__all__ = ["Calls", "defaults_of"]

_DEEPEST = 12


class Calls(LibraryCalls):
    """Translates calls and attributes."""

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
        """The result of a call. `own` says that the list or array it returns is changed later."""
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
        """Whether the function is any() or all(), which only need to know whether an element is true."""
        if not isinstance(function, ast.Name) or function.id not in ("any", "all"):
            return False
        found = self.lookup(function, quiet=True)
        return isinstance(found, Obj) and found.pool.items[0] in (any, all)

    def _spread_out(self, value: Value, node: ast.AST) -> list[Value]:
        """The arguments that `*value` stands for in a call."""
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

    # The caller's functions

    def _tabulated(
        self,
        key: Any,
        function: Callable[..., Any],
        values: Sequence[Value],
        named: Mapping[str, Value],
        node: ast.AST,
        most: int,
    ) -> Value:
        """Let Python compute the call for all values the arguments can have, and read the result from a table."""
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
        """Refuse functions with side effects or changing results, which Python cannot compute beforehand."""
        for function in functions:
            effect = effect_of(function, self.data.once("effects", dict)) if callable(function) else None
            if effect:
                raise DoesMore(f"`{_name(function)}` {effect}", node)

    def _python(
        self, target: Any, values: list[Value], named: dict[str, Value], node: ast.AST, own: bool = False
    ) -> Value:
        """Call a Python function: from a table when the table is small, otherwise by translating its source."""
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
            defaults = {**defaults_of(source.node, function), **(function.__kwdefaults__ or {})}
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
        """Write the body of a function in place of its call."""
        flow_of(function)
        frame = Frame(function, names, outer=outer, path=(*self.frame.path, node))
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
        """The elements that a generator function yields. Its body is written with the code of the reader at every
        yield.
        """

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
        """Compute an argument once. A list is not copied, so a function that changes a list it was given is refused."""
        if isinstance(value, (Items, Keyed)) and not self.steady(value.code):
            if value.code.isidentifier():
                return value
            if cell_type(value)[0] != "V" and not value.fresh:
                name = self.fresh()
                self.emit(f"const {cell_type(value)}& {name} = {value.code};")
                return dataclasses.replace(value, code=name, grow=None)
        return value if isinstance(value, (Indexed, Stream, Closure)) else self.hold(value, node)


def _truths(node: ast.GeneratorExp | ast.ListComp) -> ast.expr:
    """Write the element of a comprehension as `not not element` when it is an `and` or an `or`: only its truth is
    needed.
    """
    if not isinstance(node.elt, ast.BoolOp):
        return node
    opposite = ast.copy_location(ast.UnaryOp(ast.Not(), node.elt), node.elt)
    element = ast.copy_location(ast.UnaryOp(ast.Not(), opposite), node.elt)
    return ast.copy_location(type(node)(element, node.generators), node)


class Elsewhere(Refused):
    """A refusal inside a function that is called. `node` is the call, and the message names the place in the called
    function.
    """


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


def defaults_of(node: ast.FunctionDef | ast.Lambda, function: FunctionType) -> dict[str, Any]:
    positional = [argument.arg for argument in (*node.args.posonlyargs, *node.args.args)]
    values = function.__defaults__ or ()
    return dict(zip(positional[len(positional) - len(values) :], values))


#: The method of `Calls` that translates a function of Python's.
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
    **{getattr(operator, name): "_operator" for name in OPERATIONS},
    **{getattr(heapq, name): "_heap" for name in "heapify heappop heappush heappushpop heapreplace".split()},
    heapq.nsmallest: "_nsmallest",
    heapq.nlargest: "_nlargest",
    **{getattr(bisect, name): "_bisect" for name in ("bisect_left", "bisect_right")},
    **{getattr(bisect, name): "_insort" for name in ("insort_left", "insort_right")},
    **{getattr(statistics, name): "_mean" for name in ("mean", "fmean")},
    **{getattr(statistics, name): "_spread" for name in ("pstdev", "pvariance", "stdev", "variance")},
}
