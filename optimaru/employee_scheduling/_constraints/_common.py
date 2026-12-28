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
    """The shared knobs plus domain parameters with bounds."""

    # {field: {"ge": 1}}: checked here, and turned into pydantic bounds by models.py.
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
    """A constraint that may be limited to some workers or shifts.

    ``worker_indices`` / ``shift_indices`` are positions in the schedule's employee / shift lists. None =
    everyone, an empty tuple = nobody. Other employees are skipped, other shifts not counted. A repeated index
    counts once, one out of range is ignored.
    """

    worker_indices: tuple[int, ...] | None = None
    shift_indices: tuple[int, ...] | None = None
