"""Python's expressions as C++. Calls are in `calls.py`."""

from __future__ import annotations

import ast
import builtins
import collections
import contextlib
import dataclasses
import operator
import re
from collections.abc import Callable, Mapping
from typing import Any

from .calls import Calls
from .effects import effect_of_expression
from .flow import Refused, free_names
from .frame import Frame
from .tables import MOST, is_array
from .values import (
    CONTAINERS,
    NEVER,
    Array,
    Closure,
    Indexed,
    Items,
    Keyed,
    Later,
    Maybe,
    Never,
    Num,
    Obj,
    Tup,
    Value,
    cell_type,
)

__all__ = ["CHANGEABLE", "Expressions", "is_changeable"]

_LOOPS = (ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)
#: A loop over the data that depends on this few combinations is run by Python beforehand.
_FEW_LOOPS = 1 << 12
CHANGEABLE = (list, dict, set, bytearray, collections.deque)
_WIDE = 2**62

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


class Expressions(Calls):
    """One method per kind of expression."""

    def expression(self, node: ast.expr, own: bool = False) -> Value:
        """The value of an expression. `own` says that a list it makes is changed later."""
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

    def places(self, node: ast.Subscript) -> tuple[Value, list[Any]]:
        """The base of base[a, b:c, ...] and the parts between the brackets: values, slices as tuples of three, and
        `...`.
        """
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

    def _is_range(self, node: ast.expr) -> bool:
        """Whether an expression is a call of range(), which becomes a loop and not a list of ints."""
        if not isinstance(node, ast.Call) or not isinstance(node.func, ast.Name):
            return False
        function = self.lookup(node.func, quiet=True)
        return isinstance(function, Obj) and function.pool.items[0] is range

    def _worked_out(self, node: ast.expr, inputs: dict[str, Value], most: int, own: bool) -> Value:
        """Let Python compute the expression for all values its names can have, and read the result from a table."""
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
        if own and any(map(is_changeable, value.pool.items)):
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
        """A copy of the frame, as a function defined at this point sees it."""
        frame = Frame(
            self.frame.node, self.frame.names, outer=self.frame.outer, scopes=self.frame.scopes, path=self.frame.path
        )
        frame.bound, frame.declared = self.frame.bound, self.frame.declared
        return frame

    def _walrus(self, node: ast.NamedExpr, value: Value) -> None:
        self.store(node.target, value)

    def operands(self, *nodes: ast.expr, own: bool = False) -> list[Value]:
        """The values of the parts of an expression, in the order Python computes them."""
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
        """Whether a value counts as true: a bool when that is known now, otherwise C++."""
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
        """`truth` of an expression of which only the truth is used. Its parts need no common type, as in a list `and` a
        comparison.
        """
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
        """The C++ of `truth or other` when it `stops` at a true value, otherwise of `truth and other`. `lines` compute
        `other` and run only when it is needed.
        """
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
        """`and`, `or`: the value of the first operand that decides."""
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
        """The C++ of `a if truth else b`. `first` and `second` are the lines that compute a and b."""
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
        """Mark the value of a temporary variable as new: nothing else refers to it."""
        if isinstance(value, Array):
            return dataclasses.replace(value, whose="")
        return dataclasses.replace(value, fresh=True) if isinstance(value, CONTAINERS) else value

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
        """Compute an expression after `left`, and return both values."""
        start = len(self._altered)
        with self.apart() as lines:
            right = self.expression(node)
            right = self.hold(right, node) if hold else right
        left = self.settled(left, start)
        self.lines += lines
        return left, right

    def _chained(self, node: ast.Compare, left: Value, i: int) -> bool | str:
        """The truth of a < b < c from the operator `i` on. b is computed once, and c only when a < b."""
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

    # Arithmetic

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
    """Return the smallest and largest result of an operation on ints."""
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
    """Whether a part between brackets is a slice or `...`."""
    return isinstance(node, ast.Slice) or isinstance(node, ast.Constant) and node.value is ...


def is_changeable(item: Any) -> bool:
    return isinstance(item, CHANGEABLE) or is_array(item)


def _in_a_list(answer: Any) -> Any:
    """Turn an iterator into a list, because the first reader would use it up."""
    return list(answer) if hasattr(type(answer), "__next__") else answer
