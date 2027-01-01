"""The methods of lists, dicts and sets as C++, and those of the caller's own objects."""

from __future__ import annotations

import ast
import collections
import dataclasses
import inspect
import operator
from types import FunctionType
from typing import Any

from .containers import Containers
from .flow import CHANGING, Refused
from .tables import FEW, is_array
from .values import RAISED, Array, Indexed, Items, Keyed, Maybe, Num, Obj, Stream, Tup, Value, cell_type

__all__ = ["ContainerMethods"]


class ContainerMethods(Containers):
    """One method per type and name, such as `_list_append`, `_dict_get` and `_set_union`. `_method` finds it."""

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
        """The index of a value in a list. Python is asked when it is not there, to raise its ValueError."""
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
