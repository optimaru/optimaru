"""The state of one function while it is translated: its variables and the meaning of its names."""

from __future__ import annotations

import ast
from collections.abc import Callable, Mapping, Sequence
from typing import Any

from .flow import Flow, Variable, flow_of
from .values import Value

__all__ = ["Frame"]


class Frame:
    """One function being translated: the cost function itself, or one that it calls."""

    def __init__(
        self,
        node: ast.FunctionDef | ast.Lambda,
        names: Mapping[str, Any],
        *,
        outer: Frame | None = None,
        scopes: Sequence[dict[str, Value]] = (),
        path: tuple = (),
    ) -> None:
        self.node = node
        self.flow: Flow = flow_of(node)
        self.names = names  # what it reads of the caller's
        self.outer = outer  # the function it is defined in
        self.scopes = list(scopes)  # what comprehensions assign, the innermost last
        self.path = path  # the calls that lead here: the same in every pass
        self.bound: dict[Variable, Value] = {}  # the variables that need no C++ variable
        self.declared: dict[str, Any] = {}  # those of the C++ function that its variables are in
        self.yields: tuple[Callable[[Value], None], str] | None = None  # of a generator: who gets a value; its end
