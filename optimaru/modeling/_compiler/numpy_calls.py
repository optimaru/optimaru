"""numpy's functions, its ufuncs' methods, and the methods and attributes of an array (`arrays.py`)."""

from __future__ import annotations

import ast
import dataclasses
import sys
from collections.abc import Callable, Sequence
from typing import Any

from .arrays import KINDS, Arrays
from .flow import Refused
from .values import NEVER, Array, Indexed, Never, Num, Obj, Tup, Value, cell_type

__all__ = ["NumpyCalls", "numpy_name"]


class NumpyCalls(Arrays):
    """`numpy_call` finds the method of a function: `_np_<name>`."""

    def numpy_call(self, name: str, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        """np.name(*values, **named), or a method of the array `values[0]`."""
        if name in _REDUCTIONS:
            return self._np_reduce(name, values, named, node)
        if name in _ELEMENTS:
            if named:
                raise Refused(f"`{name}` of numpy with {', '.join(named)}", node)
            count, make = _ELEMENTS[name]
            if len(values) != count:
                raise Refused(f"`{name}` of numpy with {len(values)} arguments", node)
            return self.elementwise(lambda *numbers: make(self, numbers, node), values, node, often=name in _OFTEN)
        if name in _BINARY:
            if named or len(values) != 2:
                raise Refused(f"`{name}` of numpy with these arguments", node)
            op = _BINARY[name]()
            if isinstance(op, ast.cmpop):
                return self.array_compare(op, *values, node)
            return self.array_binary(op, *values, node)
        method = getattr(self, f"_np_{name}", None)
        if method is None:
            raise Refused(f"`{name}` of numpy, of what depends on the members", node)
        return method(values, named, node)

    def _kind_of(self, value: Value | None, node: ast.AST) -> str | None:
        """What dtype= says."""
        if value is None:
            return None
        item = value.pool.items[0] if isinstance(value, Obj) and not value.axes else NEVER
        name = item if isinstance(item, str) else getattr(item, "name", getattr(item, "__name__", ""))
        kind = {
            "float": "float",
            "float64": "float",
            "int": "int",
            "int64": "int",
            "bool": "bool",
            "bool_": "bool",
        }.get(name)
        if kind is None:
            raise Refused(f"an array of the type {name or item!r}: float, int or bool can be read", node)
        return kind

    def _as_kind(self, array: Array, kind: str | None) -> Array:
        if kind is None or kind == array.kind:
            return array if kind is None else dataclasses.replace(array, unsure=False)
        at = lambda *places: Num(kind, numpy=True, code=self._converted(array.at(*places), kind))  # noqa: E731
        return Array(kind, array.dims, array.sizes, at, array.limits, array.least)

    def _np_array(self, values: list[Value], named: dict[str, Value], node: ast.AST, copy: bool = True) -> Value:
        named = dict(named)
        kind = self._kind_of(values[1] if len(values) > 1 else named.pop("dtype", None), node)
        if named or len(values) > 2:
            raise Refused("an array with more than a type", node)
        array = self._as_kind(self.as_array(values[0], node), kind)
        if not copy:
            return array
        return self.in_memory(array) if array.root else dataclasses.replace(array, whose="")

    def _np_asarray(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._np_array(values, named, node, copy=False)

    _np_asanyarray = _np_ascontiguousarray = _np_asarray

    def _np_copy(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self.in_memory(self.as_array(values[0], node))

    def _np_astype(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) != 2:
            raise Refused("astype with these arguments", node)
        return self.in_memory(self._as_kind(self.as_array(values[0], node), self._kind_of(values[1], node)))

    def _np_tolist(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array = self.as_array(values[0], node)
        if array.dims != 1:
            raise Refused("the lists of a table", node)
        at = lambda i: dataclasses.replace(array.at(i), numpy=False)  # noqa: E731
        return self.listed(Indexed(array.sizes[0], at, array.limits[0], array.least[0]), node)

    def _np_item(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array = self.as_array(values[0], node)
        if len(values) == 1:
            flat = self._flat(array)
            self.emit(f"if ({flat.sizes[0]} != 1) ask_python();")
            return dataclasses.replace(flat.at("Int{0}"), numpy=False)
        return dataclasses.replace(self.number(self.array_item(array, values[1:], node)), numpy=False)

    def _shape(self, value: Value, node: ast.AST) -> list[str]:
        parts = [value] if self.is_number(value) else self.unpacked(value, self._count_of(value, node))
        numbers = [self.number(part) for part in parts]
        if None in numbers or any(number.kind != "int" for number in numbers) or not 1 <= len(numbers) <= 3:
            raise Refused("a shape that is no tuple of ints", node)
        for number in numbers:
            if not (number.bounds and number.bounds[0] >= 0):
                self.emit(f"if ({number.code} < 0) ask_python();")
        return [self.hold(number).code for number in numbers]

    def _count_of(self, value: Value, node: ast.AST) -> int:
        if isinstance(value, Tup):
            return len(value.items)
        counts = (
            {len(item) for item in value.pool.items if hasattr(item, "__len__")} if isinstance(value, Obj) else set()
        )
        if len(counts) != 1:
            raise Refused("a shape that is computed", node)
        return counts.pop()

    def _filled(self, values: list[Value], named: dict[str, Value], node: ast.AST, fill: Num | None) -> Value:
        shape, *rest = values
        named = dict(named)
        kind = self._kind_of(rest[0] if rest else named.pop("dtype", None), node)
        if named or len(rest) > 1:
            raise Refused("a new array with more than a shape and a type", node)
        made = self._new(kind or (fill.kind if fill else "float"), self._shape(shape, node))
        if fill is not None:
            self._loops(made.sizes, lambda *places: self._put_element(made, places, fill))
        return made

    def _np_zeros(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._filled(values, named, node, None)

    def _np_ones(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._filled(values, named, node, Num("float", code="1.0"))

    def _np_full(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        fill = self.number(values[1]) if len(values) > 1 else None
        if fill is None:
            raise Refused("np.full with something else than a number", node)
        return self._filled([values[0], *values[2:]], named, node, self.hold(fill))

    def _made_like(self, values: list[Value], named: dict[str, Value], node: ast.AST, one: bool) -> Value:
        array = self.as_array(values[0], node)
        kind = self._kind_of(named.get("dtype"), node) or array.kind
        made = self._new(kind, array.sizes, array.limits)
        if one:
            self._loops(made.sizes, lambda *places: self._put_element(made, places, Num("int", code="Int{1}")))
        return made

    def _np_zeros_like(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._made_like(values, named, node, one=False)

    def _np_ones_like(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._made_like(values, named, node, one=True)

    def _np_arange(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named:
            raise Refused("np.arange with a type", node)
        source = self._range(node, values, {})
        at = lambda i: dataclasses.replace(source.at(i), numpy=True)  # noqa: E731
        return Array("int", 1, (source.size,), at, (source.limit,), (0,))

    def _np_where(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if len(values) == 1:
            return Tup((self._np_flatnonzero(values, named, node),))

        def choose(test: Num, a: Num, b: Num) -> Num:
            kind = max(a.kind, b.kind, key=KINDS.index)
            return Num(kind, code=f"({self.truth(test)} ? {self.convert(a, kind)} : {self.convert(b, kind)})")

        return self.elementwise(choose, values, node)

    def _np_flatnonzero(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array = self.as_array(values[0], node)
        if array.dims != 1:
            raise Refused("the places in a table", node)
        there = lambda i: Num("bool", code=self.truth(array.at(i)))  # noqa: E731
        return self._places(
            dataclasses.replace(array, kind="bool", at=there, code="", unsure=False), array.sizes[0], 0, node
        )

    def _np_nonzero(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return Tup((self._np_flatnonzero(values, named, node),))

    def _np_clip(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array, *ends = values
        ends += [named[name] for name in ("a_min", "min") if name in named]
        ends += [named[name] for name in ("a_max", "max") if name in named]
        if len(ends) != 2:
            raise Refused("np.clip without both ends", node)
        for end, name in zip(ends, ("maximum", "minimum")):
            if not self._is_nothing(end):
                array = self.numpy_call(name, [array, end], {}, node)
        return array

    def _np_round(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        digits = values[1] if len(values) > 1 else named.get("decimals", self.data.constant(0, literal=True))
        places = self._constant_int(digits, node)
        scale = f"{10.0**places!r}"

        def make(x: Num) -> Num:
            if x.kind != "float" or places < 0:
                raise Refused("np.round of ints", node)
            return Num(
                "float",
                code=f"std::nearbyint({x.code})" if not places else f"(std::nearbyint({x.code} * {scale}) / {scale})",
            )

        return self.elementwise(make, values[:1], node)

    _np_around = _np_round

    def _row(self, value: Value, node: ast.AST, what: str) -> Array:
        array = self.as_array(value, node)
        if array.dims != 1:
            raise Refused(f"`{what}` of a table", node)
        return array

    def _np_sort(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        made = self.in_memory(self._row(values[0], node, "sort"))
        self._sort_numbers(made)
        return made

    def _sort_numbers(self, array: Array) -> None:
        if array.kind == "float":
            self._loops(array.sizes, lambda i: self.emit(f"if (std::isnan({array.at(i).code})) ask_python();"))
        self.emit(f"sort<false>({array.code}.items);")

    def _np_argsort(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        """Numbers that are equal are in no order that can be told, except for kind="stable"."""
        stable = named.get("kind")
        stable = isinstance(stable, Obj) and stable.pool.items[0] in ("stable", "mergesort")
        source = self._row(values[0], node, "argsort")
        source = source if source.light else self.in_memory(source)
        keys = self.in_memory(dataclasses.replace(source, whose=source.whose or "it"))
        made = self._new("int", keys.sizes, keys.limits)
        self._loops(made.sizes, lambda i: self.emit(f"{made.at(i).code} = {i};"))
        if keys.kind == "float":
            self._loops(keys.sizes, lambda i: self.emit(f"if (std::isnan({keys.at(i).code})) ask_python();"))
        self.emit(f"sort<false>({made.code}.items, {keys.code}.items);")
        if not stable:
            i = self.fresh("i")
            self.emit(f"for (Int {i} = 1; {i} < {made.sizes[0]}; ++{i}) {{")
            pair = [source.at(f"{made.code}.at({place})").code for place in (f"{i} - 1", i)]
            self.emit(f"if ({pair[0]} == {pair[1]}) ask_python();")
            self.emit("}")
        return made

    def _np_unique(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        counted = "return_counts" in named and self.truth(named["return_counts"]) is True
        if len(values) > 1 or named.keys() - {"return_counts"}:
            raise Refused("np.unique with these arguments", node)
        items = self.in_memory(self._flat(self.as_array(values[0], node)))
        self._sort_numbers(items)
        kept, counts = self.fresh(), self.fresh()
        self.emit(f"List<{cell_type(Num(items.kind))}> {kept};")
        self.emit(f"List<Int> {counts};")

        def step(i: str) -> None:
            item = items.at(i).code
            self.emit(
                f"if ({i} == 0 || {item} != {kept}[{kept}.size() - 1]) {{ {kept}.push({item}); {counts}.push(0); }}"
            )
            self.emit(f"++{counts}[{counts}.size() - 1];")

        self._loops(items.sizes, step)
        size = self.hold(Num("int", code=f"{kept}.size()")).code
        made = [
            Array(
                kind,
                1,
                (size,),
                lambda i, name=name, kind=kind: Num(kind, numpy=True, code=f"{name}[{i}]"),
                items.limits,
                (0,),
                light=True,
            )
            for name, kind in ((kept, items.kind), (counts, "int"))
        ]
        return Tup(tuple(made)) if counted else made[0]

    def _np_bincount(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        named = dict(named)
        items = self._row(values[0], node, "bincount")
        weights = values[1] if len(values) > 1 else named.pop("weights", None)
        least = values[2] if len(values) > 2 else named.pop("minlength", None)
        if named or items.kind == "float":
            raise Refused("np.bincount with these arguments", node)
        size = self.fresh("v")
        number = None if least is None else self.number(least)
        self.emit(f"Int {size} = {'0' if number is None else self.convert(number, 'int')};")
        self.emit(f"if ({size} < 0) ask_python();")

        def widen(i: str) -> None:
            item = self.hold(Num("int", code=self.convert(items.at(i), "int"))).code
            self.emit(f"if ({item} < 0) ask_python();")
            self.emit(f"if ({item} >= {size}) {size} = {item} + 1;")

        self._loops(items.sizes, widen)
        by = None if weights is None else self._row(weights, node, "bincount")
        made = self._new("int" if by is None else "float", (self.hold(Num("int", code=f"({size} + 0)")).code,))
        if by is not None:
            self.emit(f"together({by.sizes[0]}, {items.sizes[0]});")

        def add(i: str) -> None:
            more = "1" if by is None else self.convert(by.at(i), "float")
            self.emit(f"{made.at(self.convert(items.at(i), 'int')).code} += {more};")

        self._loops(items.sizes, add)
        return made

    def _np_diff(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named.keys() - {"axis"} or len(values) > 1:
            raise Refused("np.diff with more than an array and an axis", node)
        array = self.as_array(values[0], node)
        array = array if array.light else self.in_memory(array)
        along = self._constant_int(named["axis"], node) if "axis" in named else -1
        if not -array.dims <= along < array.dims:
            return NEVER
        along %= array.dims
        size = self.hold(Num("int", code=f"larger({array.sizes[along]} - 1, Int{{0}})")).code

        def at(*places: str) -> Num:
            after = (*places[:along], f"({places[along]} + 1)", *places[along + 1 :])
            return self._array_arithmetic(ast.Sub(), array.at(*after), array.at(*places), node)

        def but(all_of: tuple, one: Any) -> tuple:
            return (*all_of[:along], one, *all_of[along + 1 :])

        limits = but(array.limits, array.limits[along] and array.limits[along] - 1)
        return Array(
            array.kind, array.dims, but(array.sizes, size), at, limits, but(array.least, max(array.least[along] - 1, 0))
        )

    def _np_cumsum(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) > 1:
            raise Refused("np.cumsum with more than an array", node)
        array = self._row(values[0], node, "cumsum")
        kind = "float" if array.kind == "float" else "int"
        made = self._new(kind, array.sizes, array.limits)
        total = self.fresh("v")
        self.emit(f"{cell_type(Num(kind))} {total} = 0;")

        def step(i: str) -> None:
            code = self.convert(array.at(i), kind)
            self.emit(f"{total} = {f'({total} + {code})' if kind == 'float' else f'add({total}, {code})'};")
            self.emit(f"{made.at(i).code} = {total};")

        self._loops(made.sizes, step)
        return made

    def _np_dot(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        a, b = (self.as_array(value, node) for value in values)
        if "bool" in (a.kind, b.kind) or a.dims > 2 or b.dims > 2:
            raise Refused("a product of these arrays", node)
        a, b = (array if array.light else self.in_memory(array) for array in (a, b))
        inner = (a.sizes[-1], b.sizes[-min(b.dims, 2)])
        size = (
            inner[0] if inner[0] == inner[1] else self.hold(Num("int", code=f"together({inner[0]}, {inner[1]})")).code
        )

        def at(*places: str) -> Num:
            row = places[: a.dims - 1]
            column = places[a.dims - 1 :]
            product = lambda i: self._array_arithmetic(ast.Mult(), a.at(*row, i), b.at(i, *column), node)  # noqa: E731
            return self._total(size, product, plain=True)

        sizes = (*a.sizes[:-1], *b.sizes[1:])
        if not sizes:
            return at()
        kind = "float" if "float" in (a.kind, b.kind) else "int"
        return Array(kind, len(sizes), sizes, at, (*a.limits[:-1], *b.limits[1:]), (*a.least[:-1], *b.least[1:]))

    _np_matmul = _np_inner = _np_dot

    def _np_average(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        weights = values[1] if len(values) == 2 else named.get("weights")
        if len(values) > 2 or named.keys() - {"weights"}:
            raise Refused("np.average along an axis", node)
        if weights is None or self._is_nothing(weights):
            return self._np_reduce("mean", values[:1], {}, node)
        array, by = (self._row(value, node, "average") for value in (values[0], weights))
        whole = self.number(self._np_reduce("sum", [by], {}, node))
        self.emit(f"if ({whole.code} == 0) ask_python();")
        parts = self.number(self._np_reduce("sum", [self.array_binary(ast.Mult(), array, by, node)], {}, node))
        return self._array_arithmetic(ast.Div(), parts, whole, node)

    def _np_outer(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        a, b = (self._row(value, node, "outer") for value in values)
        new = self.data.constant(None, literal=True)
        return self.array_binary(ast.Mult(), self.array_item(a, [(None, None, None), new], node), b, node)

    def _np_norm(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if len(values) > 1 or named.keys() - {"axis"}:
            raise Refused("a norm of another kind", node)
        squares = self.elementwise(
            lambda x: Num("float", code=f"({self.real(x)} * {self.real(x)})"), values, node, often=True
        )
        return self.numpy_call("sqrt", [self._np_reduce("sum", [squares], named, node)], {}, node)

    def _np_concatenate(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) != 1:
            raise Refused("np.concatenate with an axis", node)
        whole = values[0]
        parts = self.unpacked(whole, self._count_of(whole, node))
        return self._joined([self._row(part, node, "concatenate") for part in parts], node)

    def _np_append(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self.in_a_row(values, node)

    _np_hstack = _np_concatenate

    def _np_vstack(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        rows = values[0] if len(values) == 1 and not named else NEVER
        if isinstance(rows, (Never, Obj)) or isinstance(rows, Array) and rows.dims != 2:
            raise Refused("np.vstack of something else than a list of rows", node)
        return self.as_array(rows, node)

    _np_stack = _np_vstack

    def in_a_row(self, values: Sequence[Value], node: ast.AST) -> Value:
        """What np.r_[...] makes of numbers and arrays."""
        parts = [Tup((value,)) if self.is_number(value) else value for value in values]
        return self._joined([self._row(part, node, "append") for part in parts], node)

    def _joined(self, parts: list[Array], node: ast.AST) -> Array:
        kind = max((part.kind for part in parts), key=KINDS.index)
        if kind != "float" and any(part.unsure for part in parts):
            for part in parts:
                if part.unsure:  # an empty list among them makes floats of all
                    self.emit(f"if ({part.sizes[0]} == 0) ask_python();")
        size = self.hold(Num("int", code=" + ".join(part.sizes[0] for part in parts))).code
        limits = [part.limits[0] for part in parts]
        made = self._new(kind, (size,), (None if None in limits else sum(limits),))
        place = self.fresh("v")
        self.emit(f"Int {place} = 0;")
        for part in parts:
            self._loops(part.sizes, lambda i, part=part: self._put_element(made, (f"{place}++",), part.at(i)))
        return made

    def _np_ix_(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        """Of a table's rows and columns: one next to the other."""
        a, b = (self._row(value, node, "ix_") for value in values)
        new = self.data.constant(None, literal=True)
        return Tup((self.array_item(a, [(None, None, None), new], node), self.array_item(b, [new], node)))

    def _np_isin(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) != 2:
            raise Refused("np.isin with these arguments", node)
        among = values[1] if isinstance(values[1], Array) else self.as_array(values[1], node)
        among = among if among.light else self.in_memory(among)

        def make(x: Num) -> Num:
            return self._reduced("any", among.sizes[0], lambda i: self.compare(ast.Eq(), x, among.at(i), node), 0, node)

        return self.elementwise(make, values[:1], node, often=True)

    def _np_triu(self, values: list[Value], named: dict[str, Value], node: ast.AST, lower: bool = False) -> Value:
        array = self.as_array(values[0], node)
        k = values[1] if len(values) > 1 else named.get("k", self.data.constant(0, literal=True))
        if array.dims != 2:
            raise Refused("a triangle of what is no table", node)
        off = self._constant_int(k, node)
        zero = {"bool": "false", "int": "Int{0}", "float": "0.0"}[array.kind]

        def at(i: str, j: str) -> Num:
            test = f"({j} - {i} {'<=' if lower else '>='} {off})"
            return Num(array.kind, numpy=True, code=f"({test} ? {array.at(i, j).code} : {zero})")

        return Array(array.kind, 2, array.sizes, at, array.limits, array.least)

    def _np_tril(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        return self._np_triu(values, named, node, lower=True)

    def _np_ravel(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array = self.as_array(values[0], node)
        return array if array.dims == 1 else self._flat(array)

    _np_flatten = _np_ravel

    def _np_take(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) != 2:
            raise Refused("take along an axis", node)
        return self.array_item(self._row(values[0], node, "take"), values[1:], node)

    def _np_transpose(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        array = self.as_array(values[0], node)
        if len(values) > 1 or named or array.dims > 2:
            raise Refused("a transpose with axes", node)
        at = lambda *places: array.at(*reversed(places))  # noqa: E731
        turned = {name: getattr(array, name)[::-1] for name in ("sizes", "limits", "least")}
        return dataclasses.replace(array, at=at, code="", **turned)

    def _np_median(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        if named or len(values) > 1:
            raise Refused("a median along an axis", node)
        items = self._np_sort([self._flat(self.as_array(values[0], node))], {}, node)
        size = items.sizes[0]
        self.emit(f"if ({size} == 0) ask_python();")
        low, high = (self.convert(items.at(place), "float") for place in (f"(({size} - 1) / 2)", f"({size} / 2)"))
        return self.hold(Num("float", numpy=True, code=f"({size} % 2 ? {high} : ({low} + {high}) / 2.0)"))

    def _np_searchsorted(self, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        side = named.get("side")
        right = isinstance(side, Obj) and side.pool.items[0] == "right"
        if len(values) != 2 or named.keys() - {"side"}:
            raise Refused("np.searchsorted with these arguments", node)
        among = self._row(values[0], node, "searchsorted")
        among = among if among.light else self.in_memory(among)
        source = Indexed(among.sizes[0], among.at, among.limits[0])

        def make(x: Num) -> Num:
            before, self._target = self._target, "bisect_right" if right else "bisect_left"
            try:
                return self.number(self._bisect(node, [source, x], {}))
            finally:
                self._target = before

        return self.elementwise(make, values[1:], node, often=True)

    def ufunc_method(
        self, function: Obj, method: str, values: list[Value], named: dict[str, Value], node: ast.Call
    ) -> Value:
        """np.add.at(...), np.maximum.accumulate(...) and the like."""
        name = numpy_name(function.pool.items[0])
        if method == "at" and name in _BINARY and len(values) == 3:
            self.array_set(values[0], [values[1]], values[2], node.args[0], _BINARY[name](), again=True)
            return self.data.constant(None, literal=True)
        if method == "reduce" and name in _REDUCED and not named and len(values) == 1:
            return self._np_reduce(_REDUCED[name], [*values, self.data.constant(0, literal=True)], {}, node)
        if method == "outer" and len(values) == 2 and not named:
            new = self.data.constant(None, literal=True)
            columns = self.array_item(self._row(values[0], node, "outer"), [(None, None, None), new], node)
            return self.numpy_call(name, [columns, self._row(values[1], node, "outer")], {}, node)
        if method == "accumulate" and name == "add":
            return self._np_cumsum(values, named, node)
        if method == "accumulate" and name in ("maximum", "minimum") and len(values) == 1 and not named:
            return self._running_extreme(self._row(values[0], node, "accumulate"), name)
        raise Refused(f"`{name}.{method}` of numpy", node)

    def _running_extreme(self, array: Array, name: str) -> Array:
        made = self._new("int" if array.kind == "int" else "float", array.sizes, array.limits)
        pick = "at_least" if name == "maximum" else "at_most"

        def step(i: str) -> None:
            item = self.hold(array.at(i))
            self._put_element(made, (i,), item)
            self.emit(f"if ({i} > 0) {made.at(i).code} = {pick}({made.at(f'({i} - 1)').code}, {made.at(i).code});")

        if array.kind == "bool":
            raise Refused(f"the running {name} of bools")
        self._loops(made.sizes, step)
        return made

    def array_attribute(self, value: Array, name: str, node: ast.AST) -> Value:
        if name == "T":
            return self._np_transpose([value], {}, node)
        numbers = [Num("int", 0, limit, code=size) for size, limit in zip(value.sizes, value.limits)]
        if name == "shape":
            return Tup(tuple(numbers))
        if name == "size":
            total = numbers[0]
            for number in numbers[1:]:
                total = self._arithmetic(ast.Mult(), total, number, node)
            return total
        if name == "ndim":
            return self.data.constant(value.dims, literal=True)
        raise Refused(f"`.{name}` of an array", node)

    def array_method(
        self, base: Array, name: str, values: list[Value], named: dict[str, Value], node: ast.Call
    ) -> Value:
        if name in ("sort", "fill"):
            if name == "sort" and not values and not named and base.dims == 1 and base.code:
                self._changes_array(base)
                self._sort_numbers(base)
            elif name == "fill" and len(values) == 1 and not named:
                self.array_set(base, [], values[0], node.func)
            else:
                raise Refused(f"`.{name}()` with these arguments, or of a view", node)
            return self.data.constant(None, literal=True)
        if name not in _METHODS:
            raise Refused(f"`.{name}()` of an array", node)
        return self.numpy_call(name, [base, *values], named, node)


# -- functions of one element ------------------------------------------------------------------------------------------


def _library(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    """A function of the C library. What it cannot answer is NaN in numpy, and no exception."""

    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        return Num("float", code=f"std::{name}({', '.join(self.real(number) for number in numbers)})")

    return make


def _of_two(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        kind = max((number.kind for number in numbers), key=KINDS.index)
        if kind == "bool":
            sign = "||" if name == "at_least" else "&&"
            return Num("bool", code=f"({numbers[0].code} {sign} {numbers[1].code})")
        low = high = None
        if kind == "int" and all(number.bounds for number in numbers):
            pick = max if name == "at_least" else min
            low, high = (pick(number.bounds[i] for number in numbers) for i in (0, 1))
        return Num(kind, low, high, code=f"{name}({', '.join(self.convert(number, kind) for number in numbers)})")

    return make


def _absolute(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
    (x,) = numbers
    if x.kind == "float":
        return Num("float", code=f"std::fabs({x.code})")
    return x if x.kind == "bool" else Num("int", code=f"magnitude({x.code})")


def _signed(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
    (x,) = numbers
    if x.kind == "bool":
        raise Refused("arithmetic of numpy's bools", node)
    return Num(x.kind, code=f"sign({x.code})")


def _squared(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
    return self._array_arithmetic(ast.Mult(), numbers[0], numbers[0], node)


def _whole(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        if numbers[0].kind != "float":
            raise Refused(f"np.{name} of ints", node)
        return Num("float", code=f"std::{name}({numbers[0].code})")

    return make


def _truths(sign: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        codes = [self.truth(number) for number in numbers]
        return Num("bool", code=f"(!{codes[0]})" if sign == "!" else f"({f' {sign} '.join(codes)})")

    return make


def _tested(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    return lambda self, numbers, node: Num("bool", code=f"std::{name}({self.real(numbers[0])})")


_REDUCTIONS = frozenset("sum mean max min amax amin prod any all var std ptp argmax argmin count_nonzero".split())
_METHODS = _REDUCTIONS - {"amax", "amin", "count_nonzero"} | frozenset(
    "argsort astype clip copy cumsum dot flatten item nonzero ravel round take tolist transpose".split()
)
_ELEMENTS: dict[str, tuple[int, Callable[..., Num]]] = {
    **{
        name: (1, _library(name))
        for name in "sqrt cbrt exp exp2 expm1 log log2 log10 log1p sin cos tan sinh cosh tanh fabs".split()
    },
    **{name: (2, _library(own)) for name, own in {"arctan2": "atan2", "hypot": "hypot"}.items()},
    **{name: (1, _library(own)) for name, own in {"arcsin": "asin", "arccos": "acos", "arctan": "atan"}.items()},
    "maximum": (2, _of_two("at_least")),
    "minimum": (2, _of_two("at_most")),
    "abs": (1, _absolute),
    "absolute": (1, _absolute),
    "sign": (1, _signed),
    "square": (1, _squared),
    "floor": (1, _whole("floor")),
    "ceil": (1, _whole("ceil")),
    "trunc": (1, _whole("trunc")),
    "rint": (1, _whole("nearbyint")),
    "logical_and": (2, _truths("&&")),
    "logical_or": (2, _truths("||")),
    "logical_not": (1, _truths("!")),
    **{name: (1, _tested(name)) for name in ("isnan", "isinf", "isfinite")},
}
#: Those that use an element more than once.
_OFTEN = frozenset(["square"])
#: What `reduce` of a function is.
_REDUCED = {
    "add": "sum",
    "multiply": "prod",
    "maximum": "max",
    "minimum": "min",
    "logical_and": "all",
    "logical_or": "any",
}
_BINARY: dict[str, type] = {
    "add": ast.Add, "subtract": ast.Sub, "multiply": ast.Mult, "divide": ast.Div, "true_divide": ast.Div,
    "floor_divide": ast.FloorDiv, "mod": ast.Mod, "remainder": ast.Mod, "power": ast.Pow, "equal": ast.Eq,
    "not_equal": ast.NotEq, "less": ast.Lt, "less_equal": ast.LtE, "greater": ast.Gt, "greater_equal": ast.GtE,
    "bitwise_and": ast.BitAnd, "bitwise_or": ast.BitOr, "bitwise_xor": ast.BitXor,
}  # fmt: skip


def numpy_name(function: Any) -> str | None:
    """The name that numpy has a function or a type of its own under; None for anything else."""
    numpy, name = sys.modules.get("numpy"), getattr(function, "__name__", None)
    if numpy is None or not isinstance(name, str):
        return None
    if vars(numpy).get(name) is function:
        return name
    return name if name == "norm" and numpy.linalg.norm is function else None
