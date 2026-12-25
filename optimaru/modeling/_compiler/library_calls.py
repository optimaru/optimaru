"""Functions of the standard library as C++: heapq, bisect, math, itertools, statistics, functools and operator."""

from __future__ import annotations

import ast
import dataclasses
import math
from collections.abc import Callable

from .builtin_calls import BuiltinCalls
from .containers import Later
from .flow import Refused
from .values import NEVER, Array, Indexed, Items, Keyed, Never, Num, Obj, Stream, Tup, Value, cell_type

__all__ = ["OPERATIONS", "LibraryCalls"]

OPERATIONS: dict[str, type] = {
    "add": ast.Add, "sub": ast.Sub, "mul": ast.Mult, "truediv": ast.Div, "floordiv": ast.FloorDiv, "mod": ast.Mod,
    "pow": ast.Pow, "eq": ast.Eq, "ne": ast.NotEq, "lt": ast.Lt, "le": ast.LtE, "gt": ast.Gt, "ge": ast.GtE,
}  # fmt: skip


class LibraryCalls(BuiltinCalls):
    """A method for each function; `_HANDLERS` in `calls.py` says which."""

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
        op = OPERATIONS[self._target]()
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
