"""The functions of a model, and what the engine calls in place of one: a cost function that is not Python."""

from __future__ import annotations

import ctypes
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from typing import Any

__all__ = ["Function", "NativeCost", "Shape", "checked_native"]


@dataclass(frozen=True)
class Function:
    """A Python function of a model."""

    call: Callable[..., Any]
    kind: str = "unit"
    """What it is called with: "unit", "global" or "distance"."""
    scenario: bool = False


@dataclass(frozen=True)
class Shape:
    """What the functions of a model are called with."""

    units: int
    """The number of values, or of lists."""
    members: int
    """The number of entities, or of elements."""
    lists: bool = False
    unassigned: bool = False
    """Whether an entity of an assignment model can have None."""
    scenarios: Sequence[Any] = ()


@dataclass(frozen=True)
class NativeCost:
    """A compiled cost function and the data it reads.

    The addresses are used as they are, without the GIL and from several threads at once.
    ``keep`` holds what they point into (the loaded library, the arrays), so that it lives as
    long as this object does.
    """

    name: str
    address: int
    """The address of the C function."""
    data: int = 0
    """The address the function gets as its last argument; 0 is a null pointer."""
    keep: Any = None
    form: str | None = None
    """What the function is called with, when that is known: "unit", "global" or "distance"."""


def checked_native(native: Any, name: str) -> NativeCost | str | bool:
    """What ``native=`` says of the function ``name``: a copy, "auto" or False."""
    if native is False or isinstance(native, str) and native == "auto":
        return native
    if isinstance(native, ctypes._CFuncPtr):
        native = NativeCost(name, ctypes.cast(native, ctypes.c_void_p).value or 0, keep=native)
    if not isinstance(native, NativeCost):
        raise TypeError(f"{name}: native must be 'auto', False, a NativeCost or a ctypes function, not {native!r}")
    if not native.address:
        raise ValueError(f"{name}: the native function's address is null")
    return native
