"""Python's builtin functions as C++, each by a method `_<name>` that `calls.py` finds by the function."""

from __future__ import annotations

import ast
import dataclasses
import sys
from collections.abc import Callable
from typing import Any

from .container_methods import ContainerMethods
from .containers import Later
from .flow import Refused
from .values import NEVER, Array, Closure, Indexed, Items, Keyed, Never, Num, Obj, Stream, Tup, Value, cell_type

__all__ = ["BuiltinCalls"]

#: sum() of floats adds what rounding lost since Python 3.12.
_SUM = "CompensatedSum" if sys.version_info >= (3, 12) else "PlainSum"
#: Whether an int among them is added as it is, and what that loses is forgotten.
_INTS_ARE_ADDED_PLAINLY = sys.version_info < (3, 14)


class BuiltinCalls(ContainerMethods):
    """A method for each function; `_HANDLERS` in `calls.py` says which."""

    # -- numbers -------------------------------------------------------------------------------------------------------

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

    # -- over the elements ---------------------------------------------------------------------------------------------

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

    # -- iterators -----------------------------------------------------------------------------------------------------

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

    # -- containers ----------------------------------------------------------------------------------------------------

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
