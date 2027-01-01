"""The base class of the constraints that only the optimaru Enterprise edition scores.

A use case declares them in its ``_constraints/`` next to its own and lists them in ``enterprise_constraints()``.
Their parameters are checked here. A local solve refuses one with `EnterpriseOnlyError`.
"""

import math
import numbers
from collections.abc import Callable, Iterable, Mapping
from dataclasses import dataclass
from typing import Any, ClassVar, NoReturn

from ._constraint import Constraint, Disruption, is_bool

__all__ = ["EnterpriseConstraint", "EnterpriseOnlyError", "enterprise_constraints"]


class EnterpriseOnlyError(ValueError):
    """A pick names a constraint that only the optimaru Enterprise edition scores.

    A local solve, ``constraint_costs()`` or ``score()`` with one raises this. On the optimaru API
    (`optimaru.use_api`, ``OPTIMARU_API_KEY``) an account with the Enterprise edition solves it.
    """


def enterprise_message(name: str) -> str:
    """The words of `EnterpriseOnlyError` for the constraint ``name``."""
    return (
        f"constraint {name!r} is available only in the optimaru Enterprise edition: the open-source engine "
        "declares it but does not score it. Solve on the optimaru API (optimaru.use_api(...) or "
        "OPTIMARU_API_KEY) with an account that has the Enterprise edition, or leave it out of constraints="
    )


# A reader takes a value and returns it normalized (lists to tuples, integral indices to int), or None where it does
# not fit.


def _whole(fits: Callable[[Any], bool]) -> Callable[[Any], int | None]:
    def read(value):
        whole = isinstance(value, numbers.Integral) and not isinstance(value, bool)
        return int(value) if whole and fits(value) else None

    return read


def _label(value: Any) -> str | None:
    return value if isinstance(value, str) and value.strip() else None


def _number(fits: Callable[[Any], bool]) -> Callable[[Any], Any]:
    def read(value):
        real = isinstance(value, numbers.Real) and not isinstance(value, bool) and math.isfinite(float(value))
        return value if real and fits(value) else None

    return read


def _list(read_item: Callable[[Any], Any]) -> Callable[[Any], tuple | None]:
    def read(value):
        if isinstance(value, (str, bytes)) or not isinstance(value, Iterable):
            return None
        items = tuple(read_item(item) for item in value)
        return None if any(item is None for item in items) else items

    return read


def _rows(*read_entries: Callable[[Any], Any]) -> Callable[[Any], tuple | None]:
    """A list of rows with one entry per reader."""

    def read_row(row):
        if isinstance(row, (str, bytes)) or not isinstance(row, Iterable):
            return None
        row = tuple(row)
        if len(row) != len(read_entries):
            return None
        entries = tuple(read(entry) for read, entry in zip(read_entries, row, strict=True))
        return None if any(entry is None for entry in entries) else entries

    return _list(read_row)


_index = _whole(lambda value: value >= 0)
_amount = _number(lambda value: value >= 0)

# What an Enterprise constraint's parameter may be, by its name in `EnterpriseConstraint.kinds`: the words for it and
# its reader. Every kind is plain JSON: a pair is a two-item list, a table a list of pairs. The tuples keep a spec
# hashable.
_PARAMETER_KINDS: dict[str, tuple[str, Callable[[Any], Any]]] = {
    "index": ("an index (an int >= 0) into one of the problem's lists", _index),
    "indices": ("a list of indices (ints >= 0)", _list(_index)),
    "index_pairs": ("a list of [index, index] pairs", _rows(_index, _index)),
    "index_labels": ("a list of [index, label] pairs (label: a non-empty string)", _rows(_index, _label)),
    "index_numbers": ("a list of [index, number] pairs (number: finite and >= 0)", _rows(_index, _amount)),
    "index_counts": ("a list of [index, count] pairs (count: an int >= 0)", _rows(_index, _index)),
    "index_pair_numbers": (
        "a list of [index, index, number] triples (number: finite and >= 0)",
        _rows(_index, _index, _amount),
    ),
    "labels": ("a list of non-empty strings", _list(_label)),
    "label_pairs": ("a list of [label, label] pairs (labels: non-empty strings)", _rows(_label, _label)),
    "label_counts": ("a list of [label, count] pairs (count: an int >= 0)", _rows(_label, _index)),
    "label_numbers": ("a list of [label, number] pairs (number: finite and >= 0)", _rows(_label, _amount)),
    "whole": ("an int >= 0", _index),
    "count": ("an int >= 1", _whole(lambda value: value >= 1)),
    "amount": ("a finite number >= 0", _amount),
    "positive": ("a finite number > 0", _number(lambda value: value > 0)),
    "fraction": ("a number in (0, 1]", _number(lambda value: 0 < value <= 1)),
    "ratio": ("a number in [0, 1]", _number(lambda value: 0 <= value <= 1)),
    "minute": ("a minute of the day, an int in [0, 1440)", _whole(lambda value: 0 <= value < 1440)),
    "flag": ("True or False", lambda value: bool(value) if is_bool(value) else None),
}


def _parameter(name: str, field_name: str, kind: Any, value: Any) -> Any:
    """Check ``value`` against ``kind`` (a `_PARAMETER_KINDS` name, or a tuple of the allowed strings) and return it
    normalized. ``None`` means "not set".
    """
    if value is None:
        return None
    if isinstance(kind, tuple):
        checked = value if isinstance(value, str) and value in kind else None
        expected = "one of " + ", ".join(map(repr, kind))
    elif kind in _PARAMETER_KINDS:
        expected, read = _PARAMETER_KINDS[kind]
        checked = read(value)
    else:
        raise TypeError(f"constraint {name!r}: {field_name} has an unknown parameter kind {kind!r}")
    if checked is None:
        raise ValueError(f"constraint {name!r}: {field_name} must be {expected}, not {value!r}")
    return checked


@dataclass(frozen=True)
class EnterpriseConstraint(Constraint, abstract=True):
    """A constraint of the optimaru Enterprise edition, declared here so that code can name it.

    It takes the five knobs and its own parameters, checks them and travels to the optimaru API like every other
    pick. This engine does not score it: a local solve, ``constraint_costs()`` and ``score()`` raise
    `EnterpriseOnlyError`.

    A subclass declares its parameters as dataclass fields with defaults and their kinds in ``kinds``
    (`_PARAMETER_KINDS`, or a tuple of the allowed strings). ``default_level`` and ``default_weight`` are what
    the Enterprise edition uses for knobs left at None; ``units`` says what one unit of raw cost is.
    """

    edition: ClassVar[str] = "enterprise"
    #: Whether this build scores the constraint. The Enterprise edition sets it on the classes it has a C++
    #: component for.
    scored_here: ClassVar[bool] = False
    kinds: ClassVar[dict[str, Any]] = {}
    #: Pairs of parameters (low, high) that must satisfy low <= high when both are set.
    ordered: ClassVar[tuple[tuple[str, str], ...]] = ()
    default_level: ClassVar[str] = "soft"
    default_weight: ClassVar[float] = 1.0

    def __post_init__(self):
        super().__post_init__()
        if self.default_level not in ("hard", "medium", "soft"):
            raise TypeError(f"{type(self).__name__}.default_level must be 'hard', 'medium' or 'soft'")
        for field_name, kind in type(self).kinds.items():
            object.__setattr__(self, field_name, _parameter(self.name, field_name, kind, getattr(self, field_name)))
        for low, high in type(self).ordered:
            first, second = getattr(self, low), getattr(self, high)
            if first is not None and second is not None and first > second:
                raise ValueError(f"constraint {self.name!r}: {low} must be <= {high}, not {first!r} > {second!r}")

    @classmethod
    def parameter_kinds(cls) -> dict[str, dict[str, Any]]:
        """What each domain parameter takes, as JSON for a form or a reference: ``{"kind": "index_numbers",
        "expects": "a list of [index, number] pairs ..."}``, or ``{"choices": ["minutes", "days", "shifts"]}``.
        """
        return {
            name: {"choices": list(kind)}
            if isinstance(kind, tuple)
            else {"kind": kind, "expects": _PARAMETER_KINDS[kind][0]}
            for name, kind in cls.kinds.items()
        }

    def refuse_unscored(self) -> NoReturn:
        """Raise `EnterpriseOnlyError`. The engine's pick reader calls it for a name its catalog does not hold."""
        raise EnterpriseOnlyError(enterprise_message(self.name))


def enterprise_constraints(namespace: Mapping[str, Any]) -> list[EnterpriseConstraint]:
    """The ready-made Enterprise constraints of a ``constraints`` module, in definition order. A package exposes
    them as ``enterprise_constraints()``; ``get_constraints()`` leaves them out.
    """
    return [value for value in namespace.values() if isinstance(value, EnterpriseConstraint)]


def default_set(namespace: Mapping[str, Any]) -> tuple[Constraint, ...]:
    """The ready-made instances in a ``_catalog`` module that a solve scores unless told otherwise: all but the
    Enterprise constraints and the disruption cost, which needs a reference plan.
    """
    specs = [value for value in namespace.values() if isinstance(value, Constraint)]
    return tuple(spec for spec in specs if not isinstance(spec, (EnterpriseConstraint, Disruption)))


def refuse_enterprise_picks(constraints: Iterable[Any] | None) -> None:
    """Raise `EnterpriseOnlyError` for the first Enterprise pick of ``constraints``, if any. For Python paths that
    never reach the engine's pick reader.
    """
    for pick in constraints or ():
        refuse = getattr(pick, "refuse_unscored", None)
        if (
            getattr(pick, "edition", None) == "enterprise"
            and not getattr(pick, "scored_here", False)
            and callable(refuse)
        ):
            refuse()
