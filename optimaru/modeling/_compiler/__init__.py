"""Cost functions written in Python, as C++.

`translate` turns the cost functions of a model into one C++ source and the block of data it reads. What has no
translation raises `Refused` with the line that stopped it. Where Python would raise, or an int would pass 64
bits, the compiled function returns NaN and the engine asks Python.

- `source.py`: the syntax tree of a function, and what the names in it are;
- `flow.py`: which assignments of a name are one variable;
- `tables.py`: what Python can compute beforehand, in tables;
- `values.py`: what the compiler knows of a value, and `frame.py`: the variables of one run through a function.

A `Translator` writes the rest as C++ on `cpp/modeling/cost_runtime.hpp`. Its class is split into modules. Each
adds a subclass to the one before, in this order:

- `writer.py`: the lines of the C++ function, and values and their types in them;
- `arrays.py`, `numpy_calls.py`: numpy's arrays and functions;
- `containers.py`, `container_methods.py`: lists, tuples, dicts and sets, and their methods;
- `builtin_calls.py`, `library_calls.py`: Python's builtins and the standard library;
- `calls.py`: which of these a call is, and the caller's own functions;
- `expressions.py`, `translator.py`: Python's expressions, its variables and statements.

Most calls go to the same class or to one before it. The others are the recursion: a list or a call asks
`expression`, `truth` or `called` for its parts.
"""

from __future__ import annotations

import ast
import dataclasses
import math
import warnings
from collections.abc import Mapping, Sequence
from typing import Any

from .._native_cost import Function, Shape
from .calls import defaults_of
from .flow import Refused
from .source import NoSource, source_of, unwrapped
from .tables import Data
from .translator import Translator
from .values import Indexed, Items, Num, Obj, Value

__all__ = ["Function", "Refused", "Shape", "Translation", "translate", "where"]

_HEADER = """\
// Written by optimaru.modeling from the cost functions of a model.
#include "modeling/cost_runtime.hpp"
using namespace modeling::compiled;
"""


@dataclasses.dataclass
class Translation:
    text: str  # the C++ source, which only code and types decide: other data gives the same
    names: list[str | None]  # the C function of each function, None where there is none
    refused: list[Refused | None]  # why
    data: Data

    @property
    def slots(self) -> Mapping[str, Any]:
        return self.data.slots


def translate(functions: Sequence[Function], shape: Shape, deadline: float = math.inf) -> Translation:
    """Translate the functions of a model to one C++ source. Reading their data stops at `deadline`
    (time.perf_counter()).
    """
    data = Data(deadline)
    texts, names, refused = [_HEADER], [], []
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")  # of what Python is asked for and no solution has
        for number, function in enumerate(functions):
            name, reason = f"cost_{number}", None
            try:
                texts.append(_translated(name, function, shape, data))
            except Refused as error:
                name, reason = None, error
            except NoSource as error:
                name, reason = None, Refused(str(error))
            except RecursionError:
                name, reason = None, Refused("it is nested too deep")
            except Exception as error:  # the function runs in Python, as every function that is refused
                name, reason = (
                    None,
                    Refused(f"the compiler failed on it ({type(error).__name__}: {error}), a fault of optimaru's"),
                )
                reason.__cause__ = error
            names.append(name)
            refused.append(reason)
    return Translation("\n".join(texts), names, refused, data)


def _translated(name: str, function: Function, shape: Shape, data: Data) -> str:
    call, before, named = unwrapped(function.call)
    if not hasattr(call, "__code__"):
        raise Refused("it is not a Python function")
    source = data.once(("source", call), lambda: source_of(call))
    signature, prologue, values = _arguments(function, shape, data)
    given = [*map(data.constant, before), *values]
    arguments = source.node.args
    positional = [*arguments.posonlyargs, *arguments.args]
    defaults = {**defaults_of(source.node, call), **(call.__kwdefaults__ or {}), **named}
    for argument in (*positional[len(given) :], *arguments.kwonlyargs):
        if argument.arg not in defaults:
            raise Refused(f"it needs `{argument.arg}`", source.node)
        given.append(data.constant(defaults[argument.arg]))
    if len(given) > len(positional) + len(arguments.kwonlyargs):
        raise Refused(f"it takes {len(positional)} arguments", source.node)
    try:
        lines = Translator(data).function(source.node, source.names, given)
    except Refused as refused:
        if refused.node is None:
            refused.node = source.node
        raise
    text = [
        f'extern "C" __attribute__((visibility("default"))) double {name}({signature}) noexcept try {{',
        "const Slot* const slots = static_cast<const Slot*>(data);",
        *prologue,
        *lines,
    ]
    return "\n".join([*_indented(text), "} catch (...) {", "    return NAN;", "}", ""])


def _arguments(function: Function, shape: Shape, data: Data) -> tuple[str, list[str], list[Value]]:
    """Return the C++ parameters, the lines that read them, and the values they are in the translation."""
    scenario: list[Value] = []
    read = []
    if function.scenario:
        pool = data.once("scenarios", lambda: Obj(data.constant(list(shape.scenarios)).pool))
        scenario = [data.rows(pool).at("scenario_")]
        read = ["const Int scenario_ = scenario;"]
    if function.kind == "distance":
        member = Num("int", 0, max(shape.members - 1, 0))
        read = ["const Int t01 = a, t02 = b;"]
        return (
            "int a, int b, const void* data",
            read,
            [dataclasses.replace(member, code=name) for name in ("t01", "t02")],
        )
    members = Items(Num("int", 0, max(shape.members - 1, 0)), shape.members, "int", owned=False)
    if function.kind == "unit":
        unit = Num("int", 0, max(shape.units - 1, 0), code="unit_")
        read = ["const Int unit_ = unit;", "const View<int> members_{members, count};", *read]
        signature = "int unit, const int* members, int count, int scenario, const void* data"
        return signature, read, [unit, dataclasses.replace(members, code="members_"), *scenario]
    signature = "const int* members, const int* starts, int count, int scenario, const void* data"
    size = data.slot("units" if shape.lists else "members", shape.units if shape.lists else shape.members)
    if shape.lists:

        def solution(i: str) -> Value:
            code = f"View<int>{{members + starts[{i}], starts[{i} + 1] - starts[{i}]}}"
            return dataclasses.replace(members, code=code)

        return signature, read, [Indexed(size, solution, shape.units, shape.units, like=list), *scenario]
    value = Num("int", 0, max(shape.units - 1, 0))

    def solution(i: str) -> Value:
        if shape.unassigned:
            return data.variable(data.optional(0, value.high), f"(Int(members[{i}]) + 1)")
        return dataclasses.replace(value, code=f"Int(members[{i}])")

    return signature, read, [Indexed(size, solution, shape.members, shape.members, like=list), *scenario]


def _indented(lines: Sequence[str]) -> list[str]:
    depth, out = 0, []
    for line in lines:
        depth -= line.startswith("}")
        out.append("    " * depth + line)
        depth += line.count("{") - line.count("}") + line.startswith("}")
    return out


def where(refused: Refused) -> int | None:
    """Return the line of the source file that a refusal is about, when it is known."""
    return getattr(refused.node, "lineno", None) if isinstance(refused.node, ast.AST) else None
