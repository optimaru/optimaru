"""numpy's arrays: the caller's, read where they are used, and those that are computed from them.

An array is not computed when its expression is reached: it knows how each of its elements is, and a sum
over ``np.maximum(0, load - capacity)`` is one loop. One that a variable keeps is put in memory first,
unless reading an element is only reading memory (``demand[members]``).

numpy itself is never imported here. Its functions are known by their names, its arrays by their type.
"""

from __future__ import annotations

import ast
import dataclasses
import math
import re
import sys
from collections.abc import Callable, Sequence
from typing import Any

from .flow import Refused
from .values import NEVER, Array, Indexed, Items, Maybe, Never, Num, Obj, Stream, Tup, Value, cell_type

__all__ = ["Arrays", "numpy_name", "scalars"]

_ONE = "Int{1}"
_KINDS = ("bool", "int", "float")
#: The numbers of arrays that Python works out beforehand, at most.
_MOST_NUMBERS = 1 << 18


class Arrays:
    # -- what is an array ----------------------------------------------------------------------------------------------

    def is_array(self, value: Value) -> bool:
        return isinstance(value, Array) or isinstance(value, Obj) and self.data.arrays(value.pool) is not None

    def _go_by_element(self, a: Value, b: Value) -> bool:
        """Whether an operator is numpy's: one of the two is an array, and Python cannot be asked for a few answers."""
        if isinstance(a, Array) or isinstance(b, Array):
            return True
        return (self.is_array(a) or self.is_array(b)) and any(
            isinstance(x, Num) or isinstance(x, Obj) and x.axes for x in (a, b)
        )

    def is_number(self, value: Value) -> bool:
        return isinstance(value, (Num, Maybe)) or isinstance(value, Obj) and self.data.number(value) is not None

    def as_array(self, value: Value, node: ast.AST) -> Array:
        """What numpy makes of an array, or of a list of numbers or of rows."""
        if isinstance(value, Array):
            return value
        if isinstance(value, Obj) and self.data.arrays(value.pool) is not None:
            return self._array_of_data(value)
        if isinstance(value, (Stream, Never)) or isinstance(value, Indexed) and value.once:
            raise Refused(f"an array of {self.describe(value)}", node)
        source = self._source(value, node, "array")
        with self.apart():
            item = source.at("i0")
        if self.is_number(item) and not self._can_be_none(item):
            kind = self.number(item).kind
            memory = isinstance(value, (Items, Obj))
            at = lambda i: dataclasses.replace(self.number(source.at(i)), numpy=True)  # noqa: E731
            unsure = not source.least and kind != "float"
            return Array(kind, 1, (source.size,), at, (source.limit,), (source.least,), light=memory, unsure=unsure)
        return self._array_of_rows(source, item, node)

    def _array_of_data(self, value: Obj) -> Array:
        table = self.data.arrays(value.pool)
        index = self.data.index(value) if value.axes else ""

        def at(*places: str) -> Num:
            code = index
            for place, length in zip(places, table.lengths):
                code = f"({code} * {length} + {place})" if code else place
            code = f"{table.name}[{code}]"
            code = f"({code} != 0)" if table.kind == "bool" else f"Int({code})" if table.kind == "int" else code
            return Num(table.kind, *(table.bounds or (None, None)), numpy=True, code=code)

        sizes = table.lengths
        if table.sizes is not None:  # rows of different lengths
            sizes = (self.hold(self.data.number(Obj(table.sizes, value.axes))).code,)
        return Array(table.kind, len(table.shape), sizes, at, table.shape, table.least, light=True, whose=table.name)

    def _array_of_rows(self, source: Indexed, item: Value, node: ast.AST) -> Array:
        if isinstance(item, Tup):
            width: str | None = f"Int{{{len(item.items)}}}"
            kinds = [self.number(part).kind if self.is_number(part) else "" for part in item.items]
        elif isinstance(item, (Items, Array, Obj)):
            with self.apart():
                row = self.as_array(item, node)
            if row.dims != 1:
                raise Refused("an array of tables", node)
            width, kinds = None, [row.kind]
        else:
            raise Refused(f"an array of {self.describe(item)}", node)
        if "" in kinds or not kinds:
            raise Refused(f"an array of {self.describe(item)}", node)
        self.emit(f"if ({source.size} == 0) ask_python();")  # which is no table then
        if width is None:
            width = self.hold(Num("int", code=self.as_array(source.at("Int{0}"), node).sizes[0])).code
        made = self._new(max(kinds, key=_KINDS.index), (source.size, width), (source.limit, None))
        i = self.fresh("i")
        self.emit(f"for (Int {i} = 0; {i} < {source.size}; ++{i}) {{")
        row = source.at(i)
        if isinstance(row, Tup):
            for j, part in enumerate(row.items):
                self._put_element(made, (i, f"Int{{{j}}}"), self.number(part))
        else:
            row = self.as_array(row, node)
            self.emit(f"together({row.sizes[0]}, {width});")
            self._loops(row.sizes, lambda j: self._put_element(made, (i, j), row.at(j)))
        self.emit("}")
        return made

    # -- arrays in memory ----------------------------------------------------------------------------------------------

    def _new(self, kind: str, sizes: Sequence[str], limits: Sequence[int | None] = ()) -> Array:
        """A new one of zeros."""
        made = Array(kind, len(sizes))
        name = self.fresh()
        self.emit(f"{cell_type(made)} {name}({', '.join(sizes)});")
        limits = tuple(limits) or (None,) * len(sizes)
        return dataclasses.replace(self.read_array(made, name), sizes=tuple(sizes), limits=limits, whose="")

    def read_array(self, kind: Array, code: str) -> Array:
        """The array that a C++ variable has."""
        sizes = tuple(f"{code}.sizes[{d}]" for d in range(kind.dims))
        at = lambda *places: Num(kind.kind, numpy=True, code=f"{code}.at({', '.join(places)})")  # noqa: E731
        none = (None,) * kind.dims
        return Array(kind.kind, kind.dims, sizes, at, none, (0,) * kind.dims, True, code, root=code, whose=code)

    def _put_element(self, array: Array, places: Sequence[str], number: Num) -> None:
        self.emit(f"{array.at(*places).code} = {self._converted(number, array.kind)};")

    def _converted(self, number: Num, kind: str) -> str:
        if kind == "bool" and number.kind != "bool":
            return f"({number.code} != 0)"
        if kind == "int" and number.kind == "float":
            return f"truncate({number.code})"
        return self.convert(number, kind)

    def in_memory(self, value: Array) -> Array:
        """The array with every element computed, in memory of its own."""
        if value.fresh:
            return value
        made = self._new(value.kind, value.sizes, value.limits)
        self._loops(value.sizes, lambda *places: self._put_element(made, places, value.at(*places)))
        return dataclasses.replace(made, least=value.least, unsure=value.unsure)

    def held_array(self, value: Array) -> Array:
        """The array as it is now, whatever changes after."""
        if value.light:
            changing = self.reads(value) & self.changing
            if not changing:
                return value
            if value.whose:
                raise Refused(f"a view of `{self.python_name(min(changing))}`, which is changed")
        return self.in_memory(value)

    def _loops(self, sizes: Sequence[str], body: Callable[..., None]) -> None:
        places = []
        for size in sizes:
            i = self.fresh("i")
            self.emit(f"for (Int {i} = 0; {i} < {size}; ++{i}) {{")
            places.append(i)
        body(*places)
        for _ in sizes:
            self.emit("}")

    # -- element by element --------------------------------------------------------------------------------------------

    def _operand(self, value: Value, node: ast.AST) -> Array | Num:
        if self.is_number(value):
            return self.hold(self.number(value))
        return self.as_array(value, node)

    def elementwise(
        self, make: Callable[..., Num], values: Sequence[Value], node: ast.AST, *, often: bool = False
    ) -> Value:
        """An array of what `make` answers for the elements of all; `often`: it uses one more than once."""
        parts = [self._operand(value, node) for value in values]
        arrays = [part for part in parts if isinstance(part, Array)]
        if not arrays:
            return dataclasses.replace(make(*parts), numpy=True)
        dims = max(array.dims for array in arrays)
        sizes, limits, least = [], [], []
        for d in range(-dims, 0):
            there = [array for array in arrays if -d <= array.dims and array.sizes[d] != _ONE]
            size = there[0].sizes[d] if there else _ONE
            for other in there[1:]:
                if other.sizes[d] != size:
                    size = self.hold(Num("int", code=f"together({size}, {other.sizes[d]})")).code
            sizes.append(size)
            known = [array.limits[d] for array in there if array.limits[d] is not None]
            limits.append(min(known) if known else None if there else 1)
            least.append(max((array.least[d] for array in there), default=1))

        def at(*places: str) -> Num:
            numbers = []
            for part in parts:
                if isinstance(part, Array):
                    own = places[dims - part.dims :]
                    part = part.at(*("Int{0}" if size == _ONE else i for i, size in zip(own, part.sizes)))
                    part = self.hold(part) if often else part
                numbers.append(part)
            return dataclasses.replace(make(*numbers), numpy=True)

        with self.apart():
            kind = make(
                *(part if isinstance(part, Num) else Num(part.kind, numpy=True, code="x0") for part in parts)
            ).kind
        return Array(kind, dims, tuple(sizes), at, tuple(limits), tuple(least))

    def array_binary(self, op: ast.operator, a: Value, b: Value, node: ast.AST) -> Value:
        if isinstance(op, ast.MatMult):
            return self._np_dot([a, b], {}, node)
        square = isinstance(op, ast.Pow) and self.is_number(b) and self.number(b).code in ("Int{2}", "2.0")
        if square:
            return self.elementwise(lambda x: self._array_arithmetic(ast.Mult(), x, x, node), [a], node, often=True)
        return self.elementwise(lambda x, y: self._array_arithmetic(op, x, y, node), [a, b], node)

    def _array_arithmetic(self, op: ast.operator, a: Num, b: Num, node: ast.AST) -> Num:
        """As numpy computes it: a division by zero is no exception, and `+` of two bools is `or`."""
        if a.kind == b.kind == "bool":
            sign = {ast.Add: "|", ast.BitOr: "|", ast.Mult: "&", ast.BitAnd: "&", ast.BitXor: "^"}.get(type(op))
            if sign:
                return Num("bool", code=f"bool({a.code} {sign} {b.code})")
            if not isinstance(op, ast.Div):
                raise Refused("arithmetic of numpy's bools", node)
        if isinstance(op, ast.Div):
            return Num("float", code=f"({self.convert(a, 'float')} / {self.convert(b, 'float')})")
        return self._arithmetic(op, dataclasses.replace(a, numpy=False), dataclasses.replace(b, numpy=False), node)

    def array_compare(self, op: ast.cmpop, a: Value, b: Value, node: ast.AST) -> Value:
        return self.elementwise(lambda x, y: self.compare(op, x, y, node), [a, b], node)

    def array_unary(self, op: ast.unaryop, value: Value, node: ast.AST) -> Value:
        def make(x: Num) -> Num:
            if x.kind == "bool":
                if isinstance(op, ast.Invert):
                    return Num("bool", code=f"(!{x.code})")
                raise Refused("arithmetic of numpy's bools", node)
            if isinstance(op, ast.UAdd):
                return x
            if isinstance(op, ast.Invert):
                if x.kind == "float":
                    raise Refused("`~` of a float", node)
                return Num("int", code=f"(~{x.code})")
            return Num(x.kind, code=f"(-{x.code})" if x.kind == "float" else f"subtract(0, {x.code})")

        return self.elementwise(make, [value], node)

    # -- places --------------------------------------------------------------------------------------------------------

    def array_item(self, base: Value, parts: Sequence[Any], node: ast.AST) -> Value:
        """base[parts]. A part is an int, a list or an array of ints or bools, None, `...`, or a slice (a tuple of three)."""
        if any(isinstance(part, Never) for part in parts):
            return NEVER
        base = self.as_array(base, node)
        if len(parts) == 1 and isinstance(parts[0], Tup):
            parts = parts[0].items
        elif len(parts) == 1 and isinstance(parts[0], Obj):
            counts = {len(item) if type(item) is tuple else None for item in parts[0].pool.items}
            if counts != {None}:
                parts = self.unpacked(parts[0], self._count_of(parts[0], node))
        whole = (None, None, None)
        rest = [part for part in parts if part is not Ellipsis and not self._is_nothing(part)]
        if len(rest) > base.dims:
            raise Refused(f"{len(rest)} places in an array of {base.dims} dimensions", node)
        fill = [whole] * (base.dims - len(rest))
        if Ellipsis in [part for part in parts if part is Ellipsis]:
            at = next(i for i, part in enumerate(parts) if part is Ellipsis)
            parts = [*parts[:at], *fill, *parts[at + 1 :]]
        else:
            parts = [*parts, *fill]
        # Of every part: the sizes that it gives the result, and the place in the base for places there.
        steps: list[tuple[str, Any]] = []
        d = 0
        for part in parts:
            if self._is_nothing(part):
                steps.append(("new", None))
                continue
            size, least = base.sizes[d], base.least[d]
            if isinstance(part, tuple):
                steps.append(("slice", self._slice(part, size, base.limits[d], node)))
            elif self.is_number(part) and self.number(part).kind != "bool":
                steps.append(("int", self._place(part, Indexed(size, lambda i: NEVER, base.limits[d], least), node)))
            else:
                steps.append(("list", self._places(part, size, least, node)))
            d += 1
        return self._picked(base, steps, node)

    def _is_nothing(self, part: Any) -> bool:
        return isinstance(part, Obj) and not part.axes and part.pool.items[0] is None

    def _slice(self, part: tuple, size: str, limit: int | None, node: ast.AST) -> tuple[str, int, str, int | None]:
        """Start, step, count, and how many there are at most."""
        part = [None if self._is_nothing(end) else end for end in part]
        step = 1 if part[2] is None else part[2].pool.items[0] if isinstance(part[2], Obj) and not part[2].axes else 0
        if type(step) is not int or step == 0:
            raise Refused("a slice with a step that is computed", node)
        if part[0] is part[1] is None and step == 1:
            return "Int{0}", 1, size, limit
        ends = ["Int{0}", size] if step > 0 else [f"({size} - 1)", "Int{-1}"]
        for i, end in enumerate(part[:2]):
            if end is not None:
                number = self.number(end)
                if number is None or number.kind == "float":
                    raise Refused(f"a slice up to {self.describe(end)}", node)
                ends[i] = f"{'bound' if step > 0 else 'bound_down'}({self.convert(number, 'int')}, {size})"
        start = self.hold(Num("int", code=ends[0])).code
        return start, step, self.hold(Num("int", code=f"steps({start}, {ends[1]}, {step})")).code, limit

    def _places(self, part: Value, size: str, least: int, node: ast.AST) -> Array:
        """The places that a list or an array of ints or bools picks, all of them there."""
        index = self.as_array(part, node)
        if index.kind == "float":
            raise Refused("an array of floats as an index", node)
        if index.unsure and self.is_array(part):  # an empty array is one of floats, which numpy refuses
            self.emit(f"if ({index.sizes[0]} == 0) ask_python();")
        if index.kind == "bool":
            if index.dims != 1:
                raise Refused("a table of bools as an index", node)
            self.emit(f"together({index.sizes[0]}, {size});")
            name = self.fresh()
            self.emit(f"List<Int> {name};")
            self._loops(index.sizes, lambda i: self.emit(f"if ({index.at(i).code}) {name}.push({i});"))
            at = lambda i: Num("int", code=f"{name}[{i}]")  # noqa: E731
            return Array(
                "int", 1, (self.hold(Num("int", code=f"{name}.size()")).code,), at, index.limits, (0,), light=True
            )
        with self.apart():
            bounds = index.at(*["i0"] * index.dims).bounds
        if bounds and 0 <= bounds[0] and bounds[1] < least:
            return index if index.light else self.in_memory(index)
        checked = lambda *places: Num("int", code=f"place({index.at(*places).code}, {size})")  # noqa: E731
        return self.in_memory(dataclasses.replace(index, at=checked, light=False, code=""))

    def _picked(self, base: Array, steps: list[tuple[str, Any]], node: ast.AST) -> Value:
        lists = [step for kind, step in steps if kind == "list"]
        shape: tuple[str, ...] = ()
        limits: tuple[int | None, ...] = ()
        if lists:  # they go together, and the ints with them
            whole = self.elementwise(lambda *numbers: numbers[0], lists, node)
            shape, limits = whole.sizes, whole.limits
        together = [i for i, (kind, _) in enumerate(steps) if kind == "list" or lists and kind == "int"]
        beside = not together or together[-1] - together[0] + 1 == len(together)
        first = together[0] if beside and together else 0
        # The result's dimensions in order: of the lists once, where the first of them is (or in front).
        order: list[int | None] = []
        for i, (kind, _) in enumerate(steps):
            if lists and i == first:
                order += [None] * len(shape)
            if kind in ("new", "slice"):
                order.append(i)
        sizes, most, column, start = [], [], {}, 0
        for place, i in enumerate(order):
            if i is None:
                if start == 0:
                    column["lists"] = place
                sizes.append(shape[start])
                most.append(limits[start])
                start += 1
            else:
                kind, step = steps[i]
                column[i] = place
                sizes.append(_ONE if kind == "new" else step[2])
                most.append(1 if kind == "new" else step[3])

        def at(*places: str) -> Num:
            begin = column.get("lists", 0)
            shared = places[begin : begin + len(shape)]
            own = []
            for i, (kind, step) in enumerate(steps):
                if kind == "int":
                    own.append(step)
                elif kind == "list":
                    mine = shared[len(shape) - step.dims :]
                    own.append(step.at(*("Int{0}" if size == _ONE else p for p, size in zip(mine, step.sizes))).code)
                elif kind == "slice":
                    begins, by, _, _ = step
                    i = places[column[i]]
                    own.append(
                        i
                        if begins == "Int{0}" and by == 1
                        else f"({begins} + {i} * {by})"
                        if by != 1
                        else f"({begins} + {i})"
                    )
            return base.at(*own)

        if not sizes:
            return at()
        light = base.light and all(step.light for step in lists)
        root, whose = ("", "") if lists else (base.root, base.whose)
        least = tuple(1 if size == _ONE else 0 for size in sizes)
        if not lists and all(kind != "slice" or step[2] in base.sizes for kind, step in steps):
            taken = dict(zip(base.sizes, base.least))
            least = tuple(1 if size == _ONE else taken.get(size, 0) for size in sizes)
        return Array(base.kind, len(sizes), tuple(sizes), at, tuple(most), least, light, root=root, whose=whose)

    # -- changes in place ----------------------------------------------------------------------------------------------

    def array_set(
        self,
        base: Value,
        parts: Sequence[Any],
        value: Value,
        node: ast.AST,
        op: ast.operator | None = None,
        again: bool = False,
    ) -> None:
        """base[parts] = value, or with an operator before the `=`; `again`: a place that is there twice, twice."""
        if not isinstance(base, Array) or not base.root:
            raise self.not_its_own(node.value if isinstance(node, ast.Subscript) else node)
        target = self.array_item(base, parts, node)
        if isinstance(target, Never) or isinstance(value, Never):
            self.ask()
            return
        value = self._operand(value, node)
        if isinstance(value, Array) and re.match(r"\w+", base.root)[0] in self.reads(value):
            value = self.in_memory(value)
        if isinstance(target, Num):
            if isinstance(value, Array):
                raise Refused("an array in the place of a number", node)
            new = value if op is None else self._array_arithmetic(op, target, value, node)
            self._check_kind(base, new.kind, node)
            self._changes_array(base)
            self.emit(f"{target.code} = {self._converted(new, base.kind)};")
            return
        new = value
        if op is not None:
            new = self.array_binary(op, target, value, node)
            if not target.root and not again:  # a place that is there twice gets the last of the numbers
                new = self.in_memory(new)
        self._check_kind(base, new.kind, node)
        if isinstance(new, Array):
            if new.dims > target.dims:
                raise Refused("an array of more dimensions than its place", node)
            for size, other in zip(target.sizes[target.dims - new.dims :], new.sizes):
                if size != other and other != _ONE:
                    self.emit(f"together({size}, {other});")
        self._changes_array(base)

        def put(*places: str) -> None:
            number = new
            if isinstance(new, Array):
                own = places[target.dims - new.dims :]
                number = new.at(*("Int{0}" if size == _ONE else i for i, size in zip(own, new.sizes)))
            self.emit(f"{target.at(*places).code} = {self._converted(number, base.kind)};")

        self._loops(target.sizes, put)

    def _changes_array(self, base: Array) -> None:
        self.alters(base.root)
        self._changed_inside |= not base.root.isidentifier()  # it is in a list

    # -- sums of arrays ------------------------------------------------------------------------------------------------

    def _add_array(self, name: str, item: Value, node: ast.AST) -> Array:
        """One more array for the sum that `name` has; a first one when nothing is there yet."""
        item = self.as_array(item, node)
        item = self._as_kind(item, "int") if item.kind == "bool" else item
        total = self.read_array(Array(item.kind, item.dims), name)
        self.emit(f"if (!{name}_begun) {{")
        self.emit(f"{name} = {self.pack(total, item, node)};")
        self.emit(f"{name}_begun = true;")
        self.emit("} else {")
        for size, other in zip(total.sizes, item.sizes):
            self.emit(f"together({size}, {other});")
        self._loops(
            total.sizes,
            lambda *places: self._put_element(
                total, places, self._array_arithmetic(ast.Add(), total.at(*places), item.at(*places), node)
            ),
        )
        self.emit("}")
        return dataclasses.replace(total, limits=item.limits, least=item.least)

    def _sum_of_arrays(self, name: str, line: Any, found: list[Array], start: Value | None, node: ast.AST) -> Value:
        """The end of a sum() of arrays, whose declaration goes in `line`."""
        first = None if start is None else self.as_array(start, node) if self.is_array(start) else self.number(start)
        kind = found[0] if found else first
        if (
            isinstance(first, Num)
            and first.code not in ("Int{0}", "0.0")
            or first is not None
            and first.kind != kind.kind
        ):
            raise Refused("a sum of arrays that starts with something else than zeros of their type", node)
        line.text = f"{cell_type(kind)} {name}; bool {name}_begun = false;"
        if isinstance(first, Array):
            with self.apart() as lines:
                code = self.pack(kind, first, node)
            line.text = "\n".join([line.text, *map(str, lines), f"{name} = {code}; {name}_begun = true;"])
        else:
            self.emit(f"if (!{name}_begun) ask_python();")  # the sum of nothing is no array
        made = self.read_array(Array(kind.kind, kind.dims), name)
        return dataclasses.replace(made, limits=kind.limits, least=kind.least, whose="")

    def _check_kind(self, base: Array, kind: str, node: ast.AST) -> None:
        if _KINDS.index(kind) > _KINDS.index(base.kind):
            raise Refused(f"{'floats' if kind == 'float' else 'ints'} in an array of {base.kind}s", node)

    # -- one number of many --------------------------------------------------------------------------------------------

    def _np_reduce(self, name: str, values: list[Value], named: dict[str, Value], node: ast.AST) -> Value:
        """sum, mean, max, any and the like, of all or along an axis."""
        name = {"amax": "max", "amin": "min"}.get(name, name)
        whole, *rest = values
        named = dict(named)
        axis = rest[0] if rest else named.pop("axis", None)
        ddof, first = named.pop("ddof", None), named.pop("initial", None)
        keep = named.pop("keepdims", None)
        if len(rest) > 1 or named:
            raise Refused(f"`{name}` of numpy with {', '.join(named) or 'more arguments'}", node)
        array = self.as_array(Tup((whole,)) if self.is_number(whole) else whole, node)
        free = 0 if ddof is None else self._constant_int(ddof, node)
        if first is not None:
            first = self.number(first)
            if name not in ("max", "min") or first is None or array.kind == "bool":
                raise Refused(f"`{name}` of numpy with an initial value", node)
            first = self.hold(first)
        along = None if axis is None or self._is_nothing(axis) else self._constant_int(axis, node)
        if along is not None and not -array.dims <= along < array.dims:
            return NEVER
        if along is None or array.dims == 1:
            if array.dims > 1:
                array = self._flat(array)
            result = self._reduced(name, array.sizes[0], array.at, free, node, first=first)
            if keep is not None and self.truth(keep) is not False:
                raise Refused("keepdims for a whole array", node)
            return result
        along %= array.dims
        kept = keep is not None and self.truth(keep) is True

        def at(*places: str) -> Num:
            places = tuple(place for d, place in enumerate(places) if not (kept and d == along))
            inner = lambda i: array.at(*places[:along], i, *places[along:])  # noqa: E731
            return self._reduced(name, array.sizes[along], inner, free, node, along + 1 < array.dims, first)

        with self.apart():
            kind = at(*["i0"] * (array.dims - (not kept))).kind
        shape = [
            (_ONE, 1, 1) if d == along else row
            for d, row in enumerate(zip(array.sizes, array.limits, array.least))
            if kept or d != along
        ]
        sizes, limits, least = map(tuple, zip(*shape))
        return Array(kind, len(sizes), sizes, at, limits, least)

    def _constant_int(self, value: Value, node: ast.AST) -> int:
        item = value.pool.items[0] if isinstance(value, Obj) and not value.axes else None
        if type(item) is not int:
            raise Refused("an axis that is computed", node)
        return item

    def _flat(self, array: Array) -> Array:
        """All elements in one row."""
        if array.dims == 1:
            return array
        held = array if array.code else self.in_memory(array)
        size = self.hold(Num("int", code=" * ".join(held.sizes))).code
        limit = None if None in array.limits else math.prod(array.limits)
        at = lambda i: Num(array.kind, numpy=True, code=f"{held.code}.items[{i}]")  # noqa: E731
        return Array(array.kind, 1, (size,), at, (limit,), (math.prod(array.least),), light=True)

    def _reduced(
        self,
        name: str,
        size: str,
        at: Callable[[str], Num],
        free: int,
        node: ast.AST,
        plain: bool = False,
        first: Num | None = None,
    ) -> Num:
        """One number of the `size` numbers; `plain`: numpy adds them up one after the other."""
        size = self.hold(Num("int", code=size)).code
        if name in ("sum", "mean", "count_nonzero"):
            total = self._total(size, at, plain, name == "count_nonzero")
            if name != "mean":
                return total
            return self.hold(Num("float", numpy=True, code=f"({self.convert(total, 'float')} / double({size}))"))
        if name in ("var", "std"):
            self.emit(f"if ({size} <= {free}) ask_python();")
            mean = self._reduced("mean", size, at, 0, node, plain)

            def squared(i: str) -> Num:
                off = self.hold(Num("float", code=f"({self.convert(at(i), 'float')} - {mean.code})")).code
                return Num("float", numpy=True, code=f"({off} * {off})")

            code = f"({self._total(size, squared, plain).code} / double({size} - {free}))"
            return self.hold(Num("float", numpy=True, code=f"std::sqrt({code})" if name == "std" else code))
        if name == "ptp":
            most, least = (self._reduced(which, size, at, 0, node) for which in ("max", "min"))
            return self.hold(self._array_arithmetic(ast.Sub(), most, least, node))
        if name in ("any", "all"):
            found = self.fresh("b")
            self.emit(f"bool {found} = {'false' if name == 'any' else 'true'};")
            self._loops([size], lambda i: self.emit(f"{found} {'|=' if name == 'any' else '&='} {self.truth(at(i))};"))
            return Num("bool", numpy=True, code=found)
        if name != "prod" and first is None:
            self.emit(f"if ({size} == 0) ask_python();")
        with self.apart():
            element = at("i0")
        if element.kind == "bool":
            if name in ("max", "min"):
                return self._reduced("any" if name == "max" else "all", size, at, 0, node)
            number = lambda i: Num("int", 0, 1, code=self.convert(at(i), "int"))  # noqa: E731
        else:
            number = at
        kind = "float" if "float" in (element.kind, first and first.kind) else "int"
        best, place = self.fresh("v"), self.fresh("v")
        cell = cell_type(Num(kind))
        if name == "prod":
            self.emit(f"{cell} {best} = 1;")
            step = f"{best} * {{0}}" if kind == "float" else f"multiply({best}, {{0}})"
            self._loops([size], lambda i: self.emit(f"{best} = {step.format(number(i).code)};"))
            return Num(kind, numpy=True, code=best)
        self.emit(f"{cell} {best} = {number('Int{0}').code if first is None else self.convert(first, kind)};")
        if name in ("max", "min"):
            pick = "at_least" if name == "max" else "at_most"
            self._loops([size], lambda i: self.emit(f"{best} = {pick}({best}, {self.convert(number(i), kind)});"))
            bounds = element.bounds if kind == "int" and element.kind == "int" and first is None else None
            return Num(kind, *(bounds or (None, None)), numpy=True, code=best)
        if name in ("argmax", "argmin"):
            self.emit(f"Int {place} = 0;")

            def step(i: str) -> None:
                item = self.hold(number(i)).code
                if kind == "float":
                    self.emit(f"if ({item} != {item}) ask_python();")
                self.emit(
                    f"if ({item} {'>' if name == 'argmax' else '<'} {best}) {{ {best} = {item}; {place} = {i}; }}"
                )

            self._loops([size], step)
            return Num("int", numpy=True, code=place)
        raise Refused(f"`{name}` of numpy", node)

    def _total(self, size: str, at: Callable[[str], Num], plain: bool = False, count: bool = False) -> Num:
        with self.apart():
            kind = "bool" if count else at("i0").kind
        name = self.fresh("s")
        if kind != "float":
            self.emit(f"IntSum {name};")

            def add(i: str) -> None:
                number = at(i)
                code = self.truth(number) if count else number.code
                self.emit(f"{name}.add({f'Int({code})' if kind == 'bool' else code});")

            self._loops([size], add)
            return self.hold(Num("int", numpy=True, code=f"{name}.value()"))
        if plain:
            self.emit(f"double {name} = 0.0;")
            self._loops([size], lambda i: self.emit(f"{name} += {at(i).code};"))
            return Num("float", numpy=True, code=name)
        i = self.fresh("i")
        self.emit(f"const double {name} = pairwise([&](Int {i}) -> double {{")
        self.emit(f"return {at(i).code};")
        self.emit(f"}}, 0, {size});")
        return Num("float", numpy=True, code=name)

    # -- numpy's functions ---------------------------------------------------------------------------------------------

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
            kind = max(a.kind, b.kind, key=_KINDS.index)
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
        kind = max((part.kind for part in parts), key=_KINDS.index)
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

    def few_numbers(self, values: Sequence[Value], most: int) -> int:
        """How many combinations Python works out at most: each of an array is all its numbers."""
        size = 1
        for value in values:
            table = self.data.arrays(value.pool) if isinstance(value, Obj) else None
            if table is not None:
                size = max(size, math.prod(table.shape))
        return min(most, max(_MOST_NUMBERS // size, 1)) if size > 1 else most


# -- functions of one element ------------------------------------------------------------------------------------------


def _library(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    """A function of the C library. What it cannot answer is NaN in numpy, and no exception."""

    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        return Num("float", code=f"std::{name}({', '.join(self.real(number) for number in numbers)})")

    return make


def _of_two(name: str) -> Callable[[Arrays, Sequence[Num], ast.AST], Num]:
    def make(self: Arrays, numbers: Sequence[Num], node: ast.AST) -> Num:
        kind = max((number.kind for number in numbers), key=_KINDS.index)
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


def scalars(items: Sequence[int], numpy: bool) -> Sequence[Any]:
    """Ints or bools as they are, or as numpy's own, which are no ints of Python's."""
    if not numpy:
        return items
    kind = sys.modules["numpy"].bool_ if isinstance(items[0], bool) else sys.modules["numpy"].int64
    return [kind(item) for item in items]


def numpy_name(function: Any) -> str | None:
    """The name that numpy has a function or a type of its own under; None for anything else."""
    numpy, name = sys.modules.get("numpy"), getattr(function, "__name__", None)
    if numpy is None or not isinstance(name, str):
        return None
    if vars(numpy).get(name) is function:
        return name
    return name if name == "norm" and numpy.linalg.norm is function else None
