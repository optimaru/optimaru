"""Python functions as C++: variables and statements (expressions: `expressions.py`).

The function is gone through as Python would run it, with values that stand for everything a value can be
(`values.py`). What has finitely many values is worked out by Python itself and read from a table
(`tables.py`); loops, sums and the variables that change in them become C++. It is gone through again
until the types of its variables no longer change.
"""

from __future__ import annotations

import ast
import collections
import dataclasses
import re
from collections.abc import Callable, Mapping, Sequence
from typing import Any

from .containers import Later
from .expressions import CHANGEABLE, Expressions, is_changeable
from .flow import Refused, Variable
from .frame import Frame
from .tables import Data
from .values import (
    CONTAINERS,
    NEVER,
    Array,
    Closure,
    Indexed,
    Items,
    Keyed,
    Never,
    Num,
    Obj,
    Stream,
    Tup,
    Value,
    cell_type,
)

__all__ = ["Translator"]

_PASSES = 16
#: What has no translation once it changes, and what does the same.
_LIKE_PLAIN = {
    collections.deque: "a deque that changes (a list can: `row.pop(0)`)",
    collections.OrderedDict: "an OrderedDict that changes (a dict can, and keeps its order too)",
}


class Translator(Expressions):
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
            if not isinstance(value, (*CONTAINERS, Array)) or not value.fresh:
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
            foreign = isinstance(value, Obj) and any(map(is_changeable, value.pool.items))
            if foreign and type(value.pool.items[0]) in _LIKE_PLAIN:
                raise Refused(_LIKE_PLAIN[type(value.pool.items[0])], node)
            if foreign or isinstance(value, CONTAINERS) and not value.fresh or isinstance(value, Array) and value.whose:
                raise Refused(f"it changes `{variable.name}`, which is not its own", node)
        if isinstance(value, Closure) or variable.constant:
            if isinstance(value, Closure) and variable.assigned > 1:
                raise Refused(f"`{variable.name}` is more than one function", node)
            value = self.hold(value, node)
            if isinstance(value, CONTAINERS):  # from here on it is the variable's
                value = dataclasses.replace(value, fresh=False)
            elif isinstance(value, Array):
                value = dataclasses.replace(value, whose=value.whose or variable.name)
            elif isinstance(value, Obj) and value.pool.literal and isinstance(value.pool.items[0], CHANGEABLE):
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
        if isinstance(value, (*CONTAINERS, Array)) and not value.fresh and "std::move" not in code:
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
        if isinstance(value, CONTAINERS):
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
            if isinstance(old, (*CONTAINERS, Array)) and node in self.frame.flow.held:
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


def _is_iterator(value: Value) -> bool:
    return isinstance(value, Stream) or isinstance(value, Indexed) and value.once
