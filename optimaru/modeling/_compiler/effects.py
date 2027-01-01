"""Decides whether Python can compute the result of a call beforehand.

It cannot when the call has a side effect (it appends to a log, it prints) or a different result every time (a random
number, the clock). Filling a memo dict is allowed.
"""

from __future__ import annotations

import ast
import datetime
import dis
from collections.abc import Iterator, Mapping
from types import CodeType, FunctionType, ModuleType
from typing import Any

from .flow import CHANGING, Refused, flow_of
from .source import NoSource, source_of, unwrapped

__all__ = ["effect_of", "effect_of_expression"]

_DIFFERENT = "answers differently every time"
_MORE = "does more than answer"
_MODULES = {
    **dict.fromkeys(("random", "_random", "numpy.random", "time", "secrets", "uuid"), _DIFFERENT),
    **dict.fromkeys(("io", "_io", "logging", "os", "posix", "nt", "subprocess", "sys", "warnings", "_warnings"), _MORE),
}
_FUNCTIONS = {
    "builtins": "breakpoint compile delattr eval exec input next open print setattr",
    "_heapq": "heapify heappop heappush heappushpop heapreplace "
    "heapify_max heappop_max heappush_max heappushpop_max heapreplace_max",
    "_bisect": "insort insort_left insort_right",
    "_operator": "delitem setitem iadd iconcat iand ior ixor isub imul",
    "numpy": "copyto fill_diagonal place put put_along_axis putmask",
}
_STORES = {"STORE_GLOBAL", "DELETE_GLOBAL", "STORE_ATTR", "DELETE_ATTR", "STORE_SUBSCR", "DELETE_SUBSCR", "STORE_SLICE"}


def effect_of(function: Any, known: dict[int, str | None]) -> str | None:
    """Return why the function cannot be computed beforehand, as words that follow its name, or None when it can.
    `known` stores the results by the id of the function.
    """
    if id(function) in known:
        return known[id(function)]
    known[id(function)] = None  # as long as it is being looked at: it can call itself
    known[id(function)] = _effect(function, known)
    return known[id(function)]


def _effect(function: Any, known: dict[int, str | None]) -> str | None:
    owner = getattr(function, "__self__", None)
    kinds = (type(owner), *type(owner).__mro__) if owner is not None and not isinstance(owner, ModuleType) else ()
    for module in (getattr(function, "__module__", None) or "", *(kind.__module__ for kind in kinds)):
        found = _MODULES.get(module) or _MODULES.get(module.rpartition(".")[0])
        if found:
            return found
    if isinstance(function, type):
        return None
    name = getattr(function, "__name__", "")
    if isinstance(owner, type) and issubclass(owner, datetime.date) and name in ("now", "today", "utcnow"):
        return _DIFFERENT
    if name in _FUNCTIONS.get(getattr(function, "__module__", None) or "", "").split():
        return _MORE
    if name == "at" and type(owner).__name__ == "ufunc":  # np.add.at
        return _MORE
    plain, _, _ = unwrapped(function)
    if not isinstance(plain, FunctionType):
        return None if plain is function else effect_of(plain, known)
    if _is_suspect(plain.__code__):
        try:
            source = source_of(plain)
        except NoSource:
            return "may do more than answer (its source is not there to look at)"
        found = _done(source.node, source.names, known, inside=True)
        if found:
            return found
    for name in _names_of(plain.__code__):  # what it calls
        other = plain.__globals__.get(name)
        if callable(other) and not isinstance(other, type):
            found = effect_of(other, known)
            if found:
                return f"calls `{name}`, which {found}"
    return None


def effect_of_expression(node: ast.expr, names: Mapping[str, Any], known: dict[int, str | None]) -> str | None:
    """Return why an expression cannot be computed beforehand, or None. `names` are the caller's names, and the text
    begins with the call or name at fault.
    """
    return _done(node, names, known, inside=False)


def _codes(code: CodeType) -> Iterator[CodeType]:
    yield code
    for constant in code.co_consts:
        if isinstance(constant, CodeType):
            yield from _codes(constant)


def _names_of(code: CodeType) -> list[str]:
    return list(dict.fromkeys(name for part in _codes(code) for name in part.co_names))


def _is_suspect(code: CodeType) -> bool:
    """Whether the bytecode stores into an object or an outer variable, or uses the name of a method or a module that
    may have a side effect.
    """
    if not CHANGING.isdisjoint(_names_of(code)) or not set(_names_of(code)).isdisjoint(_MODULES):
        return True
    for part in _codes(code):
        for instruction in dis.get_instructions(part):
            if instruction.opname in _STORES:
                return True
            if instruction.opname in ("STORE_DEREF", "DELETE_DEREF") and instruction.argval in part.co_freevars:
                return True
    return False


def _done(node: ast.AST, names: Mapping[str, Any], known: dict[int, str | None], *, inside: bool) -> str | None:
    """Return the side effect of a function (`inside`) or of an expression, or None."""
    own = {part.id for part in ast.walk(node) if isinstance(part, ast.Name) and isinstance(part.ctx, ast.Store)}
    given = _changed_parameters(node) if inside else set()
    memos = {id(target) for part in ast.walk(node) if isinstance(part, ast.Assign) for target in _memo(part)}
    for part in ast.walk(node):
        memo = False
        match part:
            case ast.Global() | ast.Nonlocal():
                return f"changes `{part.names[0]}`"
            case ast.Attribute(ctx=ast.Store() | ast.Del()):
                return f"changes `{ast.unparse(part)}`"
            case ast.Subscript(ctx=ast.Store() | ast.Del()):
                changed, memo = part.value, inside and id(part) in memos
            case ast.Call(keywords=keywords) if any(keyword.arg == "out" for keyword in keywords):  # of numpy's
                changed = next(keyword.value for keyword in keywords if keyword.arg == "out")
            case ast.Call(func=ast.Attribute(attr=method)) if method in CHANGING:
                target = _resolved(part.func, names, own)
                if target is not None and effect_of(target, known) is None and not _is_container(part.func, names, own):
                    continue
                changed, memo = part.func.value, inside and method == "setdefault"
            case ast.Call():
                target = _resolved(part.func, names, own)
                fresh = target is next and part.args and isinstance(part.args[0], ast.GeneratorExp)
                found = None if target is None or fresh else effect_of(target, known)
                if found:
                    return (
                        f"calls `{ast.unparse(part.func)}`, which {found}"
                        if inside
                        else (f"`{ast.unparse(part.func)}` {found}")
                    )
                continue
            case _:
                continue
        root = _root(changed)
        if not isinstance(root, ast.Name):
            continue  # it is made here
        whose = isinstance(changed, ast.Attribute) or root.id not in own and root.id not in given
        if root.id in own and root.id not in given or memo and whose:
            continue
        return f"changes `{ast.unparse(changed)}`" if inside else f"it changes `{ast.unparse(changed)}`"
    return None


def _root(node: ast.expr) -> ast.expr:
    """Return the name at the start of `name.part[index].part`, or the expression there when it is not a name."""
    while True:
        if isinstance(node, (ast.Subscript, ast.Attribute)):
            node = node.value
        elif isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute):
            node = node.func.value
        else:
            return node


def _memo(node: ast.Assign) -> list[ast.expr]:
    """Return the places an assignment fills without reading the container they are in, as a memo dict is filled."""
    read = {ast.dump(part) for part in ast.walk(node.value) if isinstance(part, (ast.Name, ast.Attribute))}
    return [
        part
        for part in node.targets
        if isinstance(part, ast.Subscript) and ast.dump(part.value).replace("Store()", "Load()") not in read
    ]


def _changed_parameters(node: ast.FunctionDef | ast.Lambda) -> set[str]:
    """Return the parameters whose list or dict a function changes, or all of them when that is unknown."""
    arguments = node.args
    every = [*arguments.posonlyargs, *arguments.args, *arguments.kwonlyargs]
    try:
        flow = flow_of(node)
    except Refused:
        return {argument.arg for argument in every}
    return {argument.arg for argument in every if (variable := flow.variable(argument)) and variable.changed}


def _is_container(node: ast.Attribute, names: Mapping[str, Any], own: set[str]) -> bool:
    return isinstance(_resolved(node.value, names, own), (list, dict, set, bytearray))


def _resolved(node: ast.expr, names: Mapping[str, Any], own: set[str]) -> Any:
    """Return the caller's object behind a name or an attribute, or None when it is unknown."""
    if isinstance(node, ast.Name):
        return None if node.id in own else names.get(node.id)
    if isinstance(node, ast.Attribute):
        base = _resolved(node.value, names, own)
        if base is None:
            return None
        if isinstance(base, (ModuleType, type)):
            return getattr(base, node.attr, None)
        function = getattr(type(base), node.attr, None)
        return function.__get__(base) if hasattr(function, "__get__") and callable(function) else None
    return None
