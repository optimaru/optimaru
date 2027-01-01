"""The source of a Python function: its syntax tree, and the values of the names it reads."""

from __future__ import annotations

import ast
import builtins
import functools
import linecache
from collections.abc import Callable, Iterable, Iterator
from types import CodeType, FunctionType, MethodType
from typing import Any, NamedTuple

__all__ = ["NoSource", "Source", "source_of", "unwrapped"]


class NoSource(Exception):
    """The source of a function cannot be found, or may not be what the function was made from."""


class Source(NamedTuple):
    node: ast.FunctionDef | ast.Lambda
    names: dict[str, Any]
    """Every name the function reads and does not set itself: its closure's, then the module's, then the builtins."""
    lines: list[str]


def unwrapped(function: Callable[..., Any]) -> tuple[Callable[..., Any], tuple, dict[str, Any]]:
    """Return the plain function behind a method, a `functools.partial` or a cache, and the arguments already bound to
    it.
    """
    before: tuple = ()
    named: dict[str, Any] = {}
    while True:
        if isinstance(function, MethodType):
            before = (function.__self__, *before)
            function = function.__func__
        elif isinstance(function, functools.partial):
            before = (*function.args, *before)
            named = {**function.keywords, **named}
            function = function.func
        elif isinstance(function, functools._lru_cache_wrapper):
            function = function.__wrapped__
        elif not isinstance(function, FunctionType) and isinstance(
            getattr(type(function), "__call__", None), FunctionType
        ):
            before = (function, *before)
            function = type(function).__call__
        else:
            return function, before, named


def source_of(function: FunctionType) -> Source:
    """Return the source of a function. It is compiled again and compared, so a file that was edited after the import is
    refused.
    """
    code = function.__code__
    lines = linecache.getlines(code.co_filename, function.__globals__)
    if not lines:
        raise NoSource("its source is not in a file (it was typed at a prompt, or made by exec)")
    functions, compiled = _module("".join(lines), code.co_filename)
    node = _node(functions.get((code.co_name, code.co_firstlineno), ()), code)
    if node is None or not any(_same(other, code) for other in compiled if other.co_name == code.co_name):
        raise NoSource(f"{code.co_filename} is not what it was when the function was defined")
    return Source(node, _names(function), lines)


@functools.lru_cache(maxsize=32)
def _module(text: str, filename: str) -> tuple[dict[tuple[str, int], list], list[CodeType]]:
    """Return the functions of a module by name and first line, outer ones first, and all its code objects."""
    try:
        tree = ast.parse(text, filename)
        # A notebook's cell can `await` outside of a function.
        codes = list(_codes(compile(tree, filename, "exec", ast.PyCF_ALLOW_TOP_LEVEL_AWAIT, dont_inherit=True)))
    except (SyntaxError, ValueError) as error:
        raise NoSource(f"{filename} does not parse: {error}") from None
    functions: dict[tuple[str, int], list] = {}
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.Lambda)):
            first = min([node.lineno, *(decorator.lineno for decorator in getattr(node, "decorator_list", ()))])
            functions.setdefault((getattr(node, "name", "<lambda>"), first), []).append(node)
    return functions, codes


def _codes(code: CodeType) -> Iterator[CodeType]:
    for constant in code.co_consts:
        if isinstance(constant, CodeType):
            yield constant
            yield from _codes(constant)


def _node(nodes: Iterable[ast.FunctionDef | ast.Lambda], code: CodeType) -> ast.FunctionDef | ast.Lambda | None:
    """Return the innermost of the functions that contains every position of the bytecode."""
    places = [
        ((line, column), (end, last))
        for line, end, column, last in code.co_positions()
        if None not in (line, end, column, last) and (line, column) != (end, last)
    ]
    found = None
    for node in nodes:
        first, last = (node.lineno, node.col_offset), (node.end_lineno, node.end_col_offset)
        if all(first <= start and end <= last for start, end in places):
            found = node
    return found


def _same(a: CodeType, b: CodeType) -> bool:
    if (a.co_code, a.co_names, a.co_varnames, a.co_freevars, a.co_firstlineno, len(a.co_consts)) != (
        b.co_code,
        b.co_names,
        b.co_varnames,
        b.co_freevars,
        b.co_firstlineno,
        len(b.co_consts),
    ):
        return False
    return all(
        _same(x, y) if isinstance(x, CodeType) and isinstance(y, CodeType) else (type(x), repr(x)) == (type(y), repr(y))
        for x, y in zip(a.co_consts, b.co_consts)
    )


def _names(function: FunctionType) -> dict[str, Any]:
    code = function.__code__
    read = {name for part in (code, *_codes(code)) for name in (*part.co_names, *part.co_freevars)}
    found = {name: vars(builtins)[name] for name in read if name in vars(builtins)}
    found.update({name: function.__globals__[name] for name in read if name in function.__globals__})
    for name, cell in zip(code.co_freevars, function.__closure__ or ()):
        try:
            found[name] = cell.cell_contents
        except ValueError:  # not set yet
            found.pop(name, None)
    return found
