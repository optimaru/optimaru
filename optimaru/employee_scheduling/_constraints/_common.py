import operator
from dataclasses import dataclass
from typing import ClassVar

from ..._constraint import Constraint

_CHECKS = {
    "ge": (operator.ge, ">="),
    "gt": (operator.gt, ">"),
    "le": (operator.le, "<="),
    "lt": (operator.lt, "<"),
}


@dataclass(frozen=True)
class _EsConstraint(Constraint, abstract=True):
    """ES specs: the shared knobs plus domain parameters with declared bounds."""

    # {field: {"ge": 1}}: declared ONCE; enforced here and turned into pydantic
    # bounds (and JSON-schema minimum/maximum) by models.py.
    bounds: ClassVar[dict[str, dict[str, float]]] = {}

    def __post_init__(self):
        super().__post_init__()
        for field_name, limits in type(self).bounds.items():
            value = getattr(self, field_name)
            for op, limit in limits.items():
                check, symbol = _CHECKS[op]
                if value is not None and not check(value, limit):
                    raise ValueError(f"constraint {self.name!r}: {field_name} must be {symbol} {limit}, not {value!r}")


@dataclass(frozen=True)
class _Scoped(_EsConstraint, abstract=True):
    """A unit constraint that may be restricted to workers / shifts.

    ``worker_indices`` / ``shift_indices`` are engine indices (positions in the
    schedule's employee / shift lists); ``None`` = no restriction on that
    dimension, an empty tuple = nobody / no shift. A worker scope skips the
    other employees entirely; a shift scope counts only the listed shifts.
    An index named more than once counts once, and one that is no position in
    the list is ignored.
    """

    worker_indices: tuple[int, ...] | None = None
    shift_indices: tuple[int, ...] | None = None
