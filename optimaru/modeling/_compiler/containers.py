"""Lists, tuples, dicts and sets: the caller's, which are read from tables, and the function's own."""

from __future__ import annotations

import ast
import contextlib
import dataclasses
import operator
from collections.abc import Callable, Iterator, Sequence
from typing import Any

from .arrays import Arrays
from .flow import Refused
from .tables import FEW
from .values import (
    NEVER,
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
    Pool,
    Stream,
    Tup,
    Value,
    cell_type,
)

__all__ = ["Containers", "Later"]

_LISTS = {"list", "tuple", "range", "ndarray", "array", "str", "deque"}


class Later:
    """A line that is written before all of it is known."""

    text = ""

    def __str__(self) -> str:
        return self.text


class Containers(Arrays):
    # -- one element after the other -----------------------------------------------------------------------------------

    def elements(self, value: Value, node: ast.AST) -> Indexed | Stream:
        """What a loop over the value goes through."""
        match value:
            case Indexed() | Stream():
                return value
            case Never():
                return Indexed("Int{0}", lambda _: NEVER, 0)
            case Items():
                return Indexed(f"{value.code}.size()", lambda i: self._element(value, i), value.limit)
            case Keyed(value=None):
                return Stream(lambda body: self._slots(value, body, node))
            case Keyed():
                return Indexed(
                    f"{value.code}.size()", lambda i: self.read(value.key, f"{value.code}.key({i})"), live=True
                )
            case Array():
                every = (None,) * 3
                row = lambda i: self.array_item(value, [Num("int", 0, code=i), *[every] * (value.dims - 1)], node)  # noqa: E731
                return Indexed(value.sizes[0], value.at if value.dims == 1 else row, value.limits[0], value.least[0])
            case Obj() if self.is_array(value):
                return self.elements(self.as_array(self.hold(value, node), node), node)
            case Obj():
                return self.data.rows(self.hold(value, node))
            case Tup():
                whole = self.finite(value) if all(isinstance(item, Obj) for item in value.items) else None
                if whole is not None and not whole.axes:
                    return self.data.rows(whole)
                items = Stream(lambda body: [body(item) for item in value.items], len(value.items))
                return self.elements(self.listed(items, node), node)
        raise Refused(f"a loop over {self.describe(value)}", node)

    def _element(self, value: Items, i: str) -> Value:
        code = f"{value.code}[{i}]"
        item = self.read(value.item, f"Int({code})" if value.cell else code)
        if isinstance(item, (Items, Keyed)) and value.grow is not None:
            return dataclasses.replace(item, grow=lambda wider: value.grow(dataclasses.replace(value, item=wider)))
        return item

    def each(self, value: Value, body: Callable[[Value], None], node: ast.AST) -> None:
        """Writes the loop over a value, with what `body` writes for an element."""
        if isinstance(value, Never):
            self.ask()
            return
        source = self.elements(value, node)
        if isinstance(source, Stream):
            source.run(body)
            return
        size = self.hold(Num("int", code=source.size)).code
        i, start, line = self.fresh("i"), len(self._altered), Later()
        self.emit(line)
        item, aliased = source.at(i), False
        if isinstance(item, (Items, Keyed)) and not self.steady(item.code) and cell_type(item)[0] != "V":
            name, aliased = self.fresh(), True
            self.emit(f"const {cell_type(item)}& {name} = {item.code};")
            item = dataclasses.replace(item, code=name, grow=None)
        body(self.hold(item, node))
        self.emit("}")
        changed = self.altered(start, self.reads(source))
        if changed:  # a loop over a list or a dict itself goes on with what it is by then
            if aliased or any(changed.values()) or not (isinstance(value, Items) or source.live):
                raise Refused(f"`{self.python_name(min(changed))}` is changed in a loop over it", node)
            size = f"unchanged({source.size}, {size})" if source.live else source.size
        line.text = f"for (Int {i} = 0; {i} < {size}; ++{i}) {{"

    def _slots(self, value: Keyed, body: Callable[[Value], None], node: ast.AST) -> None:
        """The loop over a set, in the order that Python has the keys in."""
        before, line, i, start = Later(), Later(), self.fresh("i"), len(self._altered)
        self.emit(before)
        self.emit(line)
        body(self.hold(self.read(value.key, f"{value.code}.key({i})"), node))
        self.emit("}")
        changed, size = self.altered(start, self.reads(value)), ""
        if any(changed.values()):
            raise Refused(f"`{self.python_name(min(changed))}` is changed in a loop over it", node)
        if changed:
            size = self.fresh()
            before.text = f"const Int {size} = {value.code}.size();"
        step = f"{value.code}.next({i}{size and ', '}{size})"
        line.text = f"for (Int {i} = {value.code}.next(-1); {i} >= 0; {i} = {step}) {{"

    def goes_through(self, start: int, source: Indexed, node: ast.AST) -> None:
        """After a loop of another form over the elements: nothing that they are read from has changed in it."""
        changed = self.altered(start, self.reads(source))
        if changed:
            raise Refused(f"`{self.python_name(min(changed))}` is changed in a loop over it", node)

    @staticmethod
    def python_name(code: str) -> str:
        """The name of a variable without the number that C++ has it with."""
        return code.rpartition("_")[0] or code

    def kept(self, value: Value, node: ast.AST | None = None) -> Value:
        """The value as something that a variable or a list can have."""
        match value:
            case Indexed(once=False):
                return self.listed(value, node)
            case Indexed() | Stream() | Closure() | Method():
                raise Refused(f"{self.describe(value)} is kept", node)
            case Tup():
                return Tup(tuple(self.kept(item, node) for item in value.items))
            case Items() | Keyed() if not value.fresh and value.grow is not None:
                self._shared_inside = True
            case Array(code=""):
                return self.in_memory(value)
            case Array() if value.root and not value.fresh:
                self._shared_inside = True
        return value

    def listed(self, value: Value, node: ast.AST | None, kind: Items | None = None, tag: str = "") -> Items:
        """A new list of the elements."""
        source = self.elements(value, node)
        name, line = self.fresh(), Later()
        key = self.frame.path, "list", node, tag
        self.emit(line)

        def add(item: Value) -> None:
            item = self.kept(item, node)
            wider = self.widen(key, self.type_of(item)) if kind is None else kind.item
            self.emit(f"{name}.push({self.pack(wider, item, node)});")

        self.each(value if isinstance(value, (Items, Keyed, Obj)) else source, add, node)
        made = Items(kind.item if kind else self.types.get(key, NEVER), source.limit, code=name, fresh=True)
        line.text = f"{cell_type(made)} {name};"
        return made

    def copied(self, value: Items, node: ast.AST | None) -> Items:
        name = self.fresh()
        made = Items(value.item, value.limit, code=name, fresh=True, like=value.like)
        self.emit(f"{cell_type(made)} {name}({value.code});")
        return made

    # -- places --------------------------------------------------------------------------------------------------------

    def _place(self, index: Value, source: Indexed, node: ast.AST) -> str:
        """The place of an index, from the end when it is negative."""
        number = self.number(index)
        if number is None or number.kind == "float":
            raise Refused(f"{self.describe(index)} as an index", node)
        code = self.convert(number, "int")
        if number.bounds and 0 <= number.bounds[0] and number.bounds[1] < source.least:
            return code
        return self.hold(Num("int", code=f"place({code}, {source.size})")).code

    def item(self, base: Value, index: Value, node: ast.AST) -> Value:
        """base[index]"""
        if isinstance(base, Never) or isinstance(index, Never):
            return NEVER
        if self.is_array(base):
            return self.array_item(base, [index], node)
        match base:
            case Tup():
                base = self.hold(base, node)
                if isinstance(index, Obj) and not index.axes:
                    try:
                        return base.items[index.pool.items[0]]
                    except (IndexError, TypeError):
                        return NEVER
                return self.item(self.listed(base, node), index, node)
            case Items() | Indexed():
                source = self.elements(base, node)
                if source.once:
                    raise Refused("an iterator has no places", node)
                return source.at(self._place(index, source, node))
            case Keyed():
                return self._looked_up(base, index, node)
            case Obj():
                return self._item_of_data(base, index, node)
        raise Refused(f"an element of {self.describe(base)}", node)

    def _item_of_data(self, base: Obj, index: Value, node: ast.AST) -> Value:
        kinds = self.data.once(("kinds", base.pool), lambda: {type(item).__name__ for item in base.pool.items})
        number = self.number(index)
        listed = kinds <= _LISTS
        if listed and number is not None and number.kind == "float":
            return NEVER  # a TypeError
        if listed and number is not None:
            rows = self.data.rows(base)
            if isinstance(index, Num) and number.bounds and 0 <= number.bounds[0] and number.bounds[1] < rows.least:
                return rows.at(self.convert(number, "int"))
        if kinds == {"ndarray"} and isinstance(index, Tup):
            for part in index.items:
                base = self.item(base, part, node)
            return base
        key = self.finite(index)
        if key is not None:
            most = FEW if listed else 1 << 20
            with contextlib.suppress(Refused) if listed else contextlib.nullcontext():
                return self.data.apply("item", operator.getitem, base, key, most=most)
        if listed and number is not None:
            return rows.at(self.hold(Num("int", code=self._place(index, rows, node))).code)
        if number is not None and number.kind == "int" and not base.axes and type(base.pool.items[0]) is dict:
            return self._item_by_int(base, number, node)
        if kinds == {"ndarray"}:
            raise Refused(
                f"it computes with an array of the type {base.pool.items[0].dtype}, not float64, int64 or bool", node
            )
        raise Refused(f"a lookup with {self.describe(index)} that is computed", node)

    def _item_by_int(self, base: Obj, number: Num, node: ast.AST) -> Value:
        """A dict with int keys, by an int that can be anything."""
        keys = [key for key in base.pool.items[0] if type(key) is int]
        if not keys or max(keys) - min(keys) > FEW:
            raise Refused("a lookup with an int that is computed", node)
        low, high = min(keys), max(keys)
        span = self.data.once(("keys of", base.pool), lambda: Pool(range(low, high + 1)))
        first, size = self.data.slot(("first key", base.pool), low), self.data.slot(("keys", base.pool), high - low + 1)
        code = self.hold(Num("int", code=f"inside({number.code}, {first}, {size})")).code
        return self.data.apply("item", operator.getitem, base, self.data.variable(span, code))

    def sliced(self, base: Value, parts: Sequence[Value], whole: ast.AST) -> Value:
        """base[lower:upper:step], None where nothing is said."""
        if any(isinstance(part, Never) for part in (base, *parts)):
            return NEVER
        none = self.data.constant(None, literal=True)
        parts = [None if isinstance(part, Obj) and part.pool.items[0] is None else part for part in parts]
        if isinstance(base, Obj) and all(part is None or isinstance(part, Obj) and not part.axes for part in parts):
            given = [part or none for part in parts]
            return self.data.apply("slice", lambda items, *part: items[slice(*part)], base, *given)
        if isinstance(base, Tup) and all(part is None or isinstance(part, Obj) and not part.axes for part in parts):
            return Tup(base.items[slice(*(part and part.pool.items[0] for part in parts))])
        if isinstance(base, Items) and base.grow is not None:
            base = self.copied(base, whole)  # a slice is a copy of what the list is now
        source = self.elements(base, whole)
        if isinstance(source, Stream) or source.once or isinstance(base, Keyed):
            raise Refused(f"a slice of {self.describe(base)}", whole)
        step = (
            1 if parts[2] is None else parts[2].pool.items[0] if isinstance(parts[2], Obj) and not parts[2].axes else 0
        )
        if type(step) is not int or step == 0:
            raise Refused("a slice with a step that is computed", whole)
        bound = "bound" if step > 0 else "bound_down"
        size = self.hold(Num("int", 0, source.limit, code=source.size)).code
        ends = [size, "Int{0}"] if step < 0 else ["Int{0}", size]
        ends = [f"({size} - 1)", "Int{-1}"] if step < 0 else ends
        for i, part in enumerate(parts[:2]):
            if part is not None:
                number = self.number(part)
                if number is None or number.kind == "float":
                    raise Refused(f"a slice up to {self.describe(part)}", whole)
                ends[i] = f"{bound}({self.convert(number, 'int')}, {size})"
        start = self.hold(Num("int", code=ends[0])).code
        count = self.hold(Num("int", 0, source.limit, code=f"steps({start}, {ends[1]}, {step})")).code
        if step == 1 and isinstance(base, Items) and not base.owned:
            code = f"{cell_type(base)}{{{base.code}.data() + {start}, {count}}}"
            return self.hold(dataclasses.replace(base, code=code))
        by = f" * {step}" if step not in (1, -1) else ""
        sign = "-" if step == -1 else "+"
        return Indexed(count, lambda i: source.at(f"({start} {sign} {i}{by})"), source.limit, like=self._like(base))

    def _like(self, value: Value) -> type | None:
        """list or tuple, when the value certainly is one."""
        match value:
            case Items() | Indexed():
                return value.like
            case Tup():
                return tuple
            case Obj():
                kinds = {type(item) for item in value.pool.items}
                return kinds.pop() if len(kinds) == 1 and kinds <= {list, tuple} else None
        return None

    def equal_lists(self, a: Value, b: Value, unequal: bool, node: ast.AST) -> Value:
        """a == b of two lists or two tuples."""
        likes = self._like(a), self._like(b)
        if None in likes:
            raise Refused(f"{self.describe(a)} == {self.describe(b)}", node)
        if likes[0] is not likes[1]:
            return self.data.constant(unequal, literal=True)
        first, second = (self._source(value, node, number) for number, value in enumerate((a, b)))
        name, i = self.fresh("b"), self.fresh("i")
        self.emit(f"bool {name} = {first.size} == {second.size};")
        self.emit(f"for (Int {i} = 0; {name} && {i} < {first.size}; ++{i}) {{")
        self.emit(f"{name} = {self._code(self.truth(self.compare(ast.Eq(), first.at(i), second.at(i), node)))};")
        self.emit("}")
        return Num("bool", code=f"(!{name})" if unequal else name)

    # -- changes in place ----------------------------------------------------------------------------------------------

    def cell(self, base: Value, index: Value, node: ast.AST) -> tuple[str, Value, Callable[[Value], None]]:
        """The place base[index] in C++, what is in it, and whom to tell when something wider goes in."""
        if isinstance(base, Items) and base.grow is not None:
            self.changes(base)
            source = self.elements(base, node)
            kind = base.item
            code = f"{base.code}[{self._place(index, source, node)}]"
            grow = lambda wider: base.grow(dataclasses.replace(base, item=wider))  # noqa: E731
        elif isinstance(base, Keyed) and base.value is not None and base.grow is not None:
            self.changes(base)
            kind = base.value
            key = self.key_code(base, index, node)
            if base.default is not None:
                base.grow(dataclasses.replace(base, key=self.as_key(index, node)))
                if isinstance(kind, Never):
                    kind = self.type_of(self._default(base, node))
                code = f"{base.code}[{key}]"
            else:
                code = f"{base.code}.at({key})"
            grow = lambda wider: base.grow(dataclasses.replace(base, value=wider))  # noqa: E731
        else:
            raise (
                self.not_its_own(node.value)
                if isinstance(base, Obj)
                else Refused(f"it changes {self.describe(base)}", node)
            )
        name = self.fresh("c")
        self.emit(f"{cell_type(kind)}& {name} = {code};")
        return name, kind, grow

    @staticmethod
    def not_its_own(node: ast.expr) -> Refused:
        return Refused(f"it changes `{ast.unparse(node)}`, which is not its own", node)

    def changes(self, base: Items | Keyed) -> None:
        """Notes that a container is changed in place."""
        self.alters(base.code)
        self._changed_inside |= not base.code.isidentifier()  # it is in another one

    def set_item(self, base: Value, index: Value, value: Value, node: ast.AST) -> None:
        """base[index] = value"""
        if Never in (type(base), type(index), type(value)):
            self.ask()
            return
        value = self.kept(value, node)
        if isinstance(base, Keyed) and base.value is not None and base.grow is not None:
            self.changes(base)
            key, kind = self.as_key(index, node), self.join(base.value, self.type_of(value))
            base.grow(dataclasses.replace(base, key=self.type_of(key), value=kind))
            wider = dataclasses.replace(base, key=self.join(base.key, self.type_of(key)))
            self.emit(f"{base.code}[{self.key_code(wider, index, node)}] = {self.pack(kind, value, node)};")
            return
        name, kind, grow = self.cell(base, index, node)
        kind = self.join(kind, self.type_of(value))
        grow(kind)
        self.emit(f"{name} = {self.pack(kind, value, node)};")

    def delete(self, target: ast.Subscript) -> None:
        base, index = self.operands(target.value, target.slice)
        if isinstance(base, Items) and base.grow is not None:
            self.emit(f"{base.code}.take_out({self._place(index, self.elements(base, target), target)});")
        elif isinstance(base, Keyed) and base.grow is not None:
            self.emit(f"{base.code}.remove({self.key_code(base, index, target)});")
        else:
            raise self.not_its_own(target.value) if isinstance(base, Obj) else Refused("`del`", target)
        self.changes(base)

    # -- lists ---------------------------------------------------------------------------------------------------------

    def concatenated(self, op: ast.operator, a: Value, b: Value, node: ast.AST) -> Value:
        """a + b and a * n of lists."""
        if isinstance(op, ast.Add):
            parts = [self.elements(a, node), self.elements(b, node)]
            limits = [part.limit for part in parts]

            def run(body: Callable[[Value], None]) -> None:
                self.each(a, body, node)
                self.each(b, body, node)

            return self.listed(Stream(run, None if None in limits else sum(limits)), node)
        if isinstance(op, ast.Mult):
            a, times = (a, self.number(b)) if self.number(b) is not None else (b, self.number(a))
            if times is not None and times.kind != "float":
                times = self.hold(times)
                source = self.elements(a, node)
                limit = None if None in (source.limit, times.high) else source.limit * max(times.high, 0)

                def repeat(body: Callable[[Value], None]) -> None:
                    i = self.fresh("i")
                    self.emit(f"for (Int {i} = 0; {i} < {times.code}; ++{i}) {{")
                    self.each(a, body, node)
                    self.emit("}")

                return self.listed(Stream(repeat, limit), node)
        raise Refused(f"{self.describe(a)} and {self.describe(b)}", node)

    def _display(self, node: ast.List | ast.Tuple | ast.ListComp) -> Items:
        """[a, *b, c] and [f(x) for x in y]"""
        if isinstance(node, ast.ListComp):
            return self.listed(self._stream(node), node)
        starred = [isinstance(part, ast.Starred) for part in node.elts]
        inner = [part.value if star else part for part, star in zip(node.elts, starred)]
        parts = list(zip(self.operands(*inner, own=True), starred))

        def run(body: Callable[[Value], None]) -> None:
            for value, starred in parts:
                if starred:
                    self.each(value, body, node)
                else:
                    body(value)

        limits = [self.elements(value, node).limit if starred else 1 for value, starred in parts]
        return self.listed(Stream(run, None if None in limits else sum(limits)), node)

    def _stream(self, node: ast.ListComp | ast.SetComp | ast.DictComp | ast.GeneratorExp) -> Stream:
        """The elements of a comprehension; of a dict's, pairs."""
        frame, scopes = self.frame, list(self.frame.scopes)
        first = self.expression(node.generators[0].iter)
        limit = self.elements(first, node).limit if len(node.generators) == 1 and not isinstance(first, Never) else None

        def run(body: Callable[[Value], None]) -> None:
            reader, reading, scope = self.frame, self.frame.scopes, {}

            def run_from(number: int) -> None:
                if number == len(node.generators):
                    parts = (node.key, node.value) if isinstance(node, ast.DictComp) else (node.elt,)
                    values = tuple(self.operands(*parts, own=True))
                    with self.within(reader, reading):
                        body(Tup(values) if isinstance(node, ast.DictComp) else values[0])
                    return
                generator = node.generators[number]

                def step(item: Value) -> None:
                    with self.within(frame, [*scopes, scope]):
                        self._bind(generator.target, item, scope)
                        opened = 0
                        for test in generator.ifs:
                            truth = self.condition(test)
                            if truth is not True:
                                self.emit(f"if ({self._code(truth)}) {{")
                                opened += 1
                        run_from(number + 1)
                        for _ in range(opened):
                            self.emit("}")

                self.each(first if number == 0 else self.expression(generator.iter), step, generator.iter)

            with self.within(frame, [*scopes, scope]):
                run_from(0)

        return Stream(run, limit)

    @contextlib.contextmanager
    def within(self, frame: Any, scopes: list[dict[str, Value]]) -> Iterator[None]:
        """Names mean what they do in `frame`, inside these comprehensions."""
        before, before_scopes = self.frame, frame.scopes
        self.frame, frame.scopes = frame, scopes
        try:
            yield
        finally:
            frame.scopes = before_scopes
            self.frame = before

    def _bind(self, target: ast.expr, value: Value, scope: dict[str, Value]) -> None:
        if isinstance(target, ast.Name):
            scope[target.id] = value
        else:
            self.unpack(target, value, lambda part, item: self._bind(part, item, scope))

    # -- dicts and sets ------------------------------------------------------------------------------------------------

    def as_key(self, value: Value, node: ast.AST | None) -> Value:
        """How a dict keeps a key: an int as it is, any other object by its number."""
        if isinstance(value, (Never, Num)):
            if isinstance(value, Num) and value.kind == "float":
                raise Refused("a float that is computed as a key", node)
            return value if isinstance(value, Never) else Num("int", *(value.bounds or (None, None)))
        if isinstance(value, Obj):
            number = self.data.number(value)
            if number is not None and number.kind != "float" and not value.pool.raises and not self._can_be_none(value):
                return Num("int", *(number.bounds or (None, None)))
        found = self.finite(value)
        if found is None:
            raise Refused(f"{self.describe(value)} as a key", node)
        return Obj(found.pool.flat)

    def key_code(self, base: Keyed, value: Value, node: ast.AST | None) -> str:
        """The key as the dict keeps it, or a number that no key has."""
        if isinstance(value, Never):
            return "ask<Int>()"
        if isinstance(base.key, Never):
            return "Int{-1}"
        if isinstance(base.key, Num):
            number = self.number(value)
            if number is None or number.kind == "float" or self._can_be_none(value):
                raise Refused(f"{self.describe(value)} as a key among ints", node)
            return self.convert(number, "int")
        if not isinstance(base.key, Obj):  # None among ints that have no bounds
            raise Refused(f"{self.describe(base.key)} as a key", node)
        found = self.finite(value)
        if found is None:
            raise Refused(f"{self.describe(value)} as a key", node)
        return self.data.key(found, base.key.pool)

    def keyed(self, value: Value, node: ast.AST | None, kind: Keyed | None = None, default: Any = None) -> Keyed:
        """A new dict of the pairs."""
        name, line = self.fresh(), Later()
        key = self.frame.path, "dict", node
        self.emit(line)

        def add(item: Value) -> None:
            if isinstance(item, Never):
                self.ask()
                return
            parts = self.unpacked(item, 2)
            if parts is None:
                raise Refused("a dict of what are not pairs", node)
            into = kind
            if kind is None:
                parts[1] = self.kept(parts[1], node)
                into = self.widen(key, Keyed(self.as_key(parts[0], node), self.type_of(parts[1]), default))
            self.emit(f"{name}[{self.key_code(into, parts[0], node)}] = {self.pack(into.value, parts[1], node)};")

        self.each(self.pairs(value) if isinstance(value, Keyed) else value, add, node)
        made = kind if kind is not None else self.types.get(key, Keyed(NEVER, NEVER, default))
        line.text = f"{cell_type(made)} {name};"
        return dataclasses.replace(made, code=name, fresh=True, grow=None)

    # -- sets ----------------------------------------------------------------------------------------------------------

    def set_of(self, value: Value, node: ast.AST | None) -> Keyed:
        """A new set of the elements."""
        if self._is_set(value):
            return self.copied_set(value, node)
        name, key = self.fresh(), (self.frame.path, "set", node)
        self.emit(f"Set {name};")
        if isinstance(value, Obj) and all(isinstance(item, dict) for item in value.pool.items):
            self.emit(f"{name}.expect({self.elements(value, node).size});")

        def add(item: Value) -> None:
            into = self.widen(key, Keyed(self.as_key(item, node), None))
            self.emit(f"{name}.add({self.entry(into, item, node)});")

        self.each(value, add, node)
        return dataclasses.replace(self.types.get(key, Keyed(NEVER, None)), code=name, fresh=True)

    def copied_set(self, value: Value, node: ast.AST | None, kind: Keyed | None = None) -> Keyed:
        """set(value) of a set; `kind`: with these keys, and otherwise the very same."""
        name = self.fresh()
        if not isinstance(value, Keyed):
            self.emit(f"Set {name};")
            made = Keyed(
                self.as_key(self.elements(value, node).at("0"), node) if kind is None else kind.key, None, code=name
            )
            self.set_update(made, value, node)
            return dataclasses.replace(made, fresh=True)
        if kind is None:
            self.emit(f"Set {name};")
            self.emit(f"{name}.update({value.code});")
        else:
            self.emit(f"Set {name}({value.code});")
        key = value.key if kind is None else kind.key
        made = Keyed(key, None, code=name, fresh=True)
        if key != value.key and not isinstance(value.key, Never):
            i = self.fresh("i")
            self.emit(f"for (Int {i} = {name}.next(-1); {i} >= 0; {i} = {name}.next({i})) {{")
            self.emit(f"{name}.rename({i}, {self.key_code(made, self.read(value.key, f'{name}.key({i})'), node)});")
            self.emit("}")
        return made

    def entry(self, base: Keyed, value: Value, node: ast.AST | None) -> str:
        """The key and its hash, as a set wants them."""
        if isinstance(base.key, Never) or isinstance(value, Never):
            return f"{self.key_code(base, value, node)}, Int{{0}}"
        key = self.hold(Num("int", code=self.key_code(base, value, node))).code
        return f"{key}, {f'hash_of({key})' if isinstance(base.key, Num) else self.data.hash(self.finite(value))}"

    def set_update(self, base: Keyed, other: Value, node: ast.AST | None) -> None:
        """base |= other; the type of `base` has the keys of both."""
        if isinstance(other, Keyed) and other.value is None and other.key == base.key:
            self.emit(f"{base.code}.update({other.code});")
            return
        if self._is_set(other):
            self.emit(f"{base.code}.expect({self.size(other, node)});")
        self.each(other, lambda item: self.emit(f"{base.code}.add({self.entry(base, item, node)});"), node)

    def size(self, value: Value, node: ast.AST | None) -> str:
        """len() of a list, a dict or a set."""
        return f"{value.code}.size()" if isinstance(value, (Items, Keyed)) else self.elements(value, node).size

    @staticmethod
    def _is_set(value: Value) -> bool:
        if isinstance(value, Obj):
            return all(isinstance(item, (set, frozenset)) for item in value.pool.items)
        return isinstance(value, Keyed) and value.value is None

    def pairs(self, value: Keyed) -> Indexed:
        """What .items() goes through."""

        def at(i: str) -> Value:
            return Tup((self.read(value.key, f"{value.code}.key({i})"), self._value_at(value, i)))

        return Indexed(f"{value.code}.size()", at, live=True)

    def _value_at(self, value: Keyed, i: str) -> Value:
        return self.read(value.value, f"{value.code}.value({i})")

    def _keyed_display(self, node: ast.Set | ast.SetComp | ast.Dict | ast.DictComp) -> Keyed:
        if isinstance(node, (ast.SetComp, ast.DictComp)):
            return (self.set_of if isinstance(node, ast.SetComp) else self.keyed)(self._stream(node), node)
        if isinstance(node, ast.Dict):
            if None in node.keys:
                raise Refused("`**` in a dict", node)
            every = self.operands(*(part for pair in zip(node.keys, node.values) for part in pair), own=True)
            parts = [Tup(pair) for pair in zip(every[::2], every[1::2])]
        elif any(isinstance(part, ast.Starred) for part in node.elts):
            return self.set_of(self._display(ast.copy_location(ast.List(node.elts, ast.Load()), node)), node)
        else:
            parts = self.operands(*node.elts)
        items = Stream(lambda body: [body(part) for part in parts], len(parts))
        return self.keyed(items, node) if isinstance(node, ast.Dict) else self.set_of(items, node)

    def _default(self, base: Keyed, node: ast.AST) -> Value:
        """What a key that is not there reads as."""
        make = base.default
        if make in (0, int):
            return Num("int", 0, 0, code="Int{0}")
        if make is float:
            return Num("float", code="0.0")
        if make is bool:
            return Num("bool", code="false")
        if make is list:
            return Items(NEVER, 0)
        if make is set:
            return Keyed(NEVER, None)
        raise Refused("a defaultdict of something else than int, float, bool, list or set", node)

    def _looked_up(self, base: Keyed, index: Value, node: ast.AST) -> Value:
        if base.value is None:
            raise Refused("an element of a set", node)
        if base.default is None:
            return self._inner(base, f"{base.code}.at({self.key_code(base, index, node)})")
        default = self._default(base, node)
        if base.default == 0:  # a Counter does not keep what is only looked at
            return self.value_or(base, index, default, node)
        if base.grow is None:
            raise Refused("a defaultdict that is not in a variable", node)
        kind = self.join(base.value, self.type_of(default))
        wider = dataclasses.replace(base, key=self.join(base.key, self.as_key(index, node)), value=kind)
        base.grow(wider)
        self.changes(base)  # the key is there from now on
        key = self.hold(Num("int", code=self.key_code(wider, index, node))).code
        self.emit(f"{base.code}[{key}];")
        return self._inner(wider, f"{base.code}.at({key})")

    def _inner(self, base: Keyed, code: str) -> Value:
        value = self.read(base.value, code)
        if isinstance(value, (Items, Keyed)) and base.grow is not None:
            return dataclasses.replace(value, grow=lambda wider: base.grow(dataclasses.replace(base, value=wider)))
        return value

    def value_or(self, base: Keyed, index: Value, default: Value, node: ast.AST) -> Value:
        """base.get(index, default)"""
        default = self.hold(default, node)
        if isinstance(base.value, Never):
            return default
        place = self.hold(Num("int", code=f"{base.code}.find({self.key_code(base, index, node)})"))
        there = self._value_at(base, place.code)
        return self._merged(f"({place.code} >= 0)", there, [], default, [], node)

    # -- membership and set operations ---------------------------------------------------------------------------------

    def contains(self, item: Value, container: Value, node: ast.AST) -> Value:
        """item in container"""
        if isinstance(item, Never) or isinstance(container, Never):
            return NEVER
        match container:
            case Keyed():
                if isinstance(container.key, Never):
                    self.hold(item, node)
                    return self.data.constant(False, literal=True)
                key = self.key_code(container, item, node) if container.value else self.entry(container, item, node)
                return Num("bool", code=f"{container.code}.has({key})")
            case Obj():
                found = self.finite(item)
                if found is None:
                    return self._int_among(item, container, node)
                return self.data.apply("in", lambda x, items: x in items, found, container)
            case Indexed(span=(str(), str(), str())):
                number = self.number(item)
                if number is not None and number.kind != "float":
                    start, stop, step = container.span
                    return Num("bool", code=f"in_range({self.convert(number, 'int')}, {start}, {stop}, {step})")
        name = self.fresh("b")
        self.emit(f"bool {name} = false;")
        item = self.hold(item, node)
        with self.leaving() as end:

            def test(other: Value) -> None:
                same = self.truth(self.compare(ast.Eq(), item, other, node))
                self.emit(f"if ({self._code(same)}) {{")
                self.emit(f"{name} = true;")
                self.leave(end)
                self.emit("}")

            if isinstance(container, Tup):
                for other in container.items:
                    test(other)
            else:
                self.each(container, test, node)
        return Num("bool", code=name)

    def _int_among(self, item: Value, container: Obj, node: ast.AST) -> Value:
        """An int that can be anything, in a set or list of the caller's."""
        number = self.number(item)
        items = container.pool.items[0]
        if number is None or number.kind != "int" or container.axes or not hasattr(items, "__len__"):
            raise Refused(f"{self.describe(item)} that is computed, in {self.describe(container)}", node)
        ints = [other for other in items if type(other) is int]
        low, high = (min(ints), max(ints)) if ints else (0, 0)
        if len(ints) < len(items) or high - low > FEW:
            raise Refused(f"{self.describe(item)} that is computed, in {self.describe(container)}", node)
        span = self.data.once(("ints of", container.pool), lambda: Pool(range(low, high + 1)))
        first = self.data.slot(("least of", container.pool), low)
        size = self.data.slot(("spread of", container.pool), high - low + 1)
        held = self.hold(number).code
        at = self.data.variable(span, f"({held} - {first})")
        there = self.data.apply("in", lambda x, among: x in among, at, container)
        return Num("bool", code=f"({held} >= {first} && {held} - {first} < {size} && {self._code(self.truth(there))})")

    def compare_sets(self, op: ast.cmpop, a: Value, b: Value, node: ast.AST) -> Value:
        """<=, <, >=, >, == and != of sets."""
        if isinstance(op, (ast.Gt, ast.GtE)):
            return self.compare_sets(ast.Lt() if isinstance(op, ast.Gt) else ast.LtE(), b, a, node)
        self._only_sets(a, b, node)
        name = self.fresh("b")
        sizes = [self.size(value, node) for value in (a, b)]
        starts = {ast.LtE: "true", ast.Lt: f"{sizes[0]} < {sizes[1]}"}.get(type(op), f"{sizes[0]} == {sizes[1]}")
        self.emit(f"bool {name} = {starts};")
        with self.leaving() as end:

            def test(item: Value) -> None:
                self.emit(f"if (!{self._code(self.truth(self.contains(item, b, node)))}) {{")
                self.emit(f"{name} = false;")
                self.leave(end)
                self.emit("}")

            self.each(a, test, node)
        return Num("bool", code=f"(!{name})" if isinstance(op, ast.NotEq) else name)

    def _only_sets(self, *values: Value | ast.AST) -> None:
        *values, node = values
        for value in values:
            if not self._is_set(value):
                raise Refused(f"{self.describe(value)} where a set is needed", node)

    def combined(self, op: ast.operator, a: Value, b: Value, node: ast.AST) -> Value:
        """|, &, - and ^ of sets, by the steps of setobject.c, which decide the order of the result."""
        self._only_sets(a, b, node)
        keys = [
            value.key if isinstance(value, Keyed) else self.as_key(self.elements(value, node).at("0"), node)
            for value in (a, b)
        ]
        kind = Keyed(keys[0] if isinstance(op, ast.Sub) else self.join(*keys), None)
        if isinstance(op, ast.BitOr):
            made = self.copied_set(a, node, None if kind.key == keys[0] else kind)
            self.set_update(made, b, node)
            return made
        if isinstance(op, ast.BitXor):
            made = self.copied_set(b, node, None if kind.key == keys[1] else kind)
            self._toggle(made, a, node)
            return made
        made = dataclasses.replace(kind, code=self.fresh(), fresh=True)
        self.emit(f"Set {made.code};")
        sizes = [self.size(value, node) for value in (a, b)]

        def only(others: Value, there: str) -> Callable[[Value], None]:
            def test(item: Value) -> None:
                self.emit(f"if ({there}{self._code(self.truth(self.contains(item, others, node)))}) {{")
                self.emit(f"{made.code}.add({self.entry(made, item, node)});")
                self.emit("}")

            return test

        if isinstance(op, ast.BitAnd):
            self.emit(f"if ({sizes[1]} > {sizes[0]}) {{")
            self.each(a, only(b, ""), node)
            self.emit("} else {")
            self.each(b, only(a, ""), node)
            self.emit("}")
        elif isinstance(op, ast.Sub):
            self.emit(f"if ({sizes[0]} / 4 > {sizes[1]}) {{")
            self.set_update(made, a, node)
            self._take_from(made, b, node)
            self.emit("} else {")
            self.each(a, only(b, "!"), node)
            self.emit("}")
        else:
            raise Refused("an operation on sets", node)
        return made

    def combined_into(self, op: ast.operator, base: Keyed, other: Value, node: ast.AST) -> Keyed:
        """base |= other and the like: the same set, changed."""
        if isinstance(op, ast.BitAnd):
            return self.combined(op, base, other, node)
        self._only_sets(base, other, node)
        key = other.key if isinstance(other, Keyed) else self.as_key(self.elements(other, node).at("0"), node)
        kind = Keyed(base.key if isinstance(op, ast.Sub) else self.join(base.key, key), None)
        made = self.copied_set(base, node, kind)
        change = {ast.BitOr: self.set_update, ast.Sub: self._take_from, ast.BitXor: self._toggle}.get(type(op))
        if change is None:
            raise Refused("an operation on sets", node)
        change(made, other, node)
        return made

    def _take_from(self, base: Keyed, other: Value, node: ast.AST) -> None:
        self.each(other, lambda item: self.emit(f"{base.code}.discard({self.entry(base, item, node)});"), node)
        self.emit(f"{base.code}.tidy();")

    def _toggle(self, base: Keyed, other: Value, node: ast.AST) -> None:
        def step(item: Value) -> None:
            entry = self.entry(base, item, node)
            self.emit(f"if (!{base.code}.discard({entry})) {base.code}.add({entry});")

        self.each(other, step, node)

    # -- order ---------------------------------------------------------------------------------------------------------

    def order(self, value: Value, node: ast.AST) -> Value:
        """Numbers that are in the order of the values."""
        match value:
            case Never():
                return value
            case Num():
                return value if value.kind != "bool" else Num("int", 0, 1, code=self.convert(value, "int"))
            case Maybe():
                return self.number(value)
            case Obj():
                number = self.data.number(value) or self.data.rank(value)
                if number is not None:
                    return self.order(number, node)
            case Tup():
                return Tup(tuple(self.order(item, node) for item in value.items))
        raise Refused(f"the order of {self.describe(value)}", node)
