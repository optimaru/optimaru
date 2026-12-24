"""Cost functions for `test_compiler.py`: what their copies have to answer is what they answer in Python.

Every module has one way in which a translation can go wrong, its functions and the data they read. `Cases.add`
takes a function that has to be compiled, `Cases.refused` one that has to stay in Python, with the reason and the
line that a user is told.
"""

import inspect
from collections.abc import Callable
from dataclasses import dataclass
from typing import Any

#: The size of the model that the functions belong to: its values or lists, and its entities or elements.
UNITS, MEMBERS = 5, 24


@dataclass(frozen=True, eq=False)
class Case:
    function: Callable[..., Any]
    kind: str = "unit"
    """What it is called with: "unit", "global" or "distance"."""
    lists: bool = True
    """Whether it is a list model's, whose members come in their order."""
    unassigned: bool = False
    scenarios: tuple = ()
    close: bool = False
    """Whether the copy may be off by a rounding: C++ adds up in an order of its own there, or numpy
    computes with the instructions of the machine (`exp`, `log1p`, `norm`, `@`)."""
    asks: bool = False
    """Whether the copy leaves some costs to Python that Python has."""
    reason: str = ""
    line: int | None = None

    module: str = ""
    """The module of this package that has it."""

    def __str__(self) -> str:
        name = getattr(self.function, "__name__", type(self.function).__name__)
        return f"{self.module}.{name}"


class Cases(list[Case]):
    def __init__(self, module: str) -> None:
        super().__init__()
        self.module = module.rpartition(".")[2]

    def add(self, function: Callable[..., Any] | None = None, **how: Any) -> Any:
        if function is None:
            return lambda function: self.add(function, **how)
        self.append(Case(function, module=self.module, **how))
        return function

    def refused(self, reason: str, at: str = "def ", **how: Any) -> Any:
        """For ``reason``, at the first line of the function that has ``at``."""

        def add(function: Callable[..., Any]) -> Callable[..., Any]:
            lines, first = inspect.getsourcelines(function)
            start = next(number for number, text in enumerate(lines) if text.startswith("def "))
            line = first + next(number for number, text in enumerate(lines) if number >= start and at in text)
            self.append(Case(function, module=self.module, reason=reason, line=line, **how))
            return function

        return add
