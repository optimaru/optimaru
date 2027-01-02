"""The constraint-spec base shared by every optimaru use-case package.

A use case has one spec class per constraint. scripts/catalog.py lists them in its ``_catalog.py``, with one ready-made
instance each. It writes the class itself from the C++ header, unless there is a module for it in the private
``_constraints/`` package::

    # optimaru/<use case>/_constraints/facility_capacity_cost.py
    from ..._constraint import Constraint

    class FacilityCapacityCost(Constraint):
        name = "facility_capacity_cost"
        label_en = "Facility capacity"
        label_ko = "시설 용량"
        description_en = "..."
        description_ko = "..."

    # optimaru/<use case>/constraints.py
    from .._constraint import select
    from .._scoring import Score, score_costs
    from . import _catalog
    from ._catalog import *

    def get_constraints(constraints=None):
        return select(constraints, _catalog.DEFAULTS)

    def score(costs, constraints=None):
        return score_costs(costs, get_constraints(constraints))

Every spec takes the same five knobs:

- ``weight``: a finite number >= 0 in units of its level; ``None`` = the component's default.
- ``level``: a :class:`Level` or its name (``"hard"``, ``"medium"``, ``"soft"``); ``None`` = the
  component's default. ``Level.MEDIUM`` needs a domain with a medium level. A reward, or a cost that
  can be negative on the problem's data (``"signed"`` in ``constraint_costs()``), refuses hard, and medium
  where medium folds below hard. A constraint whose level is not flippable refuses any change.
- ``exponent``: sign-preserving power, > 0 (1.0 = none).
- ``offset``: a shift of that shaping, any finite number (0.0 = none). Keyword-only.
- ``clip``: what happens below the offset. Keyword-only. ``True`` (the default) charges only the part
  beyond the offset: ``sign(x) * max(0, |x| - offset) ** exponent``. A negative offset is then a fixed
  charge per non-zero unit, which makes the solve slower (about half the steps per second in vehicle
  routing). ``False`` is the literal ``shape(x - offset, exponent)``: a reward below the offset, and a
  charge on every evaluated unit, a raw 0 included. With an offset != 0 it is refused on a level that
  counts toward the hard score, because hard 0 must mean no violation.

Each unit the constraint evaluates (per vehicle, per slot, ...; a global constraint has one total) contributes
``weight * shape(x, exponent, offset, clip)``.

Defaults (weight, level, flippability, reward) live in C++ only and are reported by
``<package>.constraint_info()``. Domain parameters are extra dataclass fields on a subclass (decorate it with
``@dataclass(frozen=True)`` and call ``super().__post_init__()`` from its own ``__post_init__``, if it has one).

One constraint may be picked several times, each with its own knobs and parameters, and the picks add up:
``x**2 + x**3`` is two picks, and two identical picks count twice. ``constraint_costs()`` keys the k-th pick of a
name ``"<name>#<k>"`` (the first keeps the plain name).
"""

import math
import numbers
from collections.abc import Callable, Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass, field, fields
from enum import StrEnum
from typing import Any, ClassVar, NamedTuple

__all__ = [
    "Constraint",
    "Disruption",
    "Level",
    "ListDisruption",
    "select",
]

_KNOBS = ("weight", "level", "exponent", "offset", "clip")


class Level(StrEnum):
    """The score level a constraint is charged on. Hard dominates medium, medium dominates soft."""

    HARD = "hard"
    MEDIUM = "medium"
    SOFT = "soft"


@dataclass(frozen=True)
class Constraint:
    """Spec selecting one constraint: weight / level / shaping.

    Subclasses set the ClassVars: ``name`` (the snake_case registry name of ``list_constraints()``, required,
    without ``#``), ``label_en`` / ``label_ko`` (a short title) and ``description_en`` / ``description_ko`` (one
    or two sentences on what one unit of raw cost means). A base without a name passes ``abstract=True``::

        class _RouteLimit(Constraint, abstract=True): ...

    The positional order is ``weight, level, exponent``, then a subclass's domain parameters.
    """

    weight: float | None = None  # None = the component's default weight
    level: Level | str | None = None  # None = the component's default level
    exponent: float = 1.0
    offset: float = field(default=0.0, kw_only=True)  # 0.0 = no shift
    clip: bool = field(default=True, kw_only=True)  # True = threshold, False = literal

    name: ClassVar[str] = ""
    label_en: ClassVar[str] = ""
    label_ko: ClassVar[str] = ""
    description_en: ClassVar[str] = ""
    description_ko: ClassVar[str] = ""
    #: Whether a solve without ``constraints=`` scores it. False: only when it is picked. The C++ component says
    #: the same with ``kInDefaults``.
    in_defaults: ClassVar[bool] = True

    def __init_subclass__(cls, *, abstract: bool = False, **kwargs):
        super().__init_subclass__(**kwargs)
        if not abstract and not cls.name:
            raise TypeError(f"{cls.__name__} must set a registry `name`")
        if "#" in cls.name:
            raise ValueError(
                f"constraint {cls.name!r}: a name must not contain '#', which constraint_costs() "
                "keys repeated picks with ('<name>#<k>')"
            )

    def __post_init__(self):
        check_knobs(self.name, self.weight, self.level, self.exponent, self.offset, self.clip)
        for name, value in self.params().items():
            readable = _re_readable(value)
            if readable is not value:
                object.__setattr__(self, name, readable)

    def params(self) -> dict[str, Any]:
        """Return domain parameters, excluding the knobs weight, level, exponent, offset and clip."""
        return {field.name: getattr(self, field.name) for field in fields(self) if field.name not in _KNOBS}


@dataclass(frozen=True)
class Disruption(Constraint, abstract=True):
    """The base of every use case's ``DisruptionCost``: how far a plan moves from a reference plan.

    For replanning with few changes. The raw cost is 1 per entity whose value differs from the reference (an
    item in another bin, a shift with another employee), counted at the value it left; an entity the reference
    leaves unassigned, or does not hold, never counts. Soft, weight 1, in no default set. It needs a
    ``reference``:

    - a solved model of the use case, or its JSON dict. It is matched by id, as ``with_initial_solution``
      matches a starting plan; it may leave entities out, but not name ones the problem lacks;
    - on the compiled path, the compiled problem holding the earlier plan, or its plain
      values (one value per entity, -1 = none).

    The engine side is ``core/optimaru/score/constraint/disruption_cost.hpp``. The reference travels to the optimaru
    API as a dict.
    """

    name = "disruption_cost"
    label_en = "Changes from the reference plan"
    label_ko = "기준 계획 대비 변경"
    in_defaults = False

    reference: Any = field(default=None, kw_only=True, repr=False, hash=False)


@dataclass(frozen=True)
class ListDisruption(Disruption, abstract=True):
    """`Disruption` on lists (the sequence shape): routes, lines, trolleys, task queues.

    1 per element on another list than in the reference, plus ``predecessor_weight`` (0.0 by default) per
    element whose predecessor in the list differs. Set it, lighter than 1 (say 0.1), when the order matters too.
    On the compiled path the plain reference is the element ids of every list.
    """

    predecessor_weight: float = field(default=0.0, kw_only=True)

    def __post_init__(self):
        super().__post_init__()
        weight = self.predecessor_weight
        if isinstance(weight, bool) or not isinstance(weight, numbers.Real):
            raise TypeError(f"constraint {self.name!r}: predecessor_weight must be a number, not {weight!r}")
        if not math.isfinite(float(weight)) or weight < 0:
            raise ValueError(f"constraint {self.name!r}: predecessor_weight must be finite and >= 0, not {weight!r}")


def _re_readable(value: Any) -> Any:
    """A parameter with its iterators read into tuples, because every start of a solve reads it again."""
    if isinstance(value, Iterator):
        value = tuple(value)
    if isinstance(value, (list, tuple)) and any(isinstance(part, Iterator) for part in value):
        value = tuple(tuple(part) if isinstance(part, Iterator) else part for part in value)
    return value


def check_knobs(
    name: str, weight: Any, level: Any, exponent: Any, offset: Any = 0.0, clip: Any = True
) -> tuple[float | None, float, float]:
    """Validate the constraint knobs and return the weight, exponent and offset as doubles.

    ``float()`` makes the same doubles the engine reads (`read_knobs` in `constraint_binding.hpp`), also from
    NumPy values and fractions, so an offset that rounds to 0.0 counts as zero in both.
    """
    checked_weight = None
    if weight is not None:
        if isinstance(weight, bool) or not isinstance(weight, numbers.Real):
            raise TypeError(f"constraint {name!r}: weight must be a number or None, not {weight!r}")
        checked_weight = float(weight)
        if not math.isfinite(checked_weight) or checked_weight < 0:
            raise ValueError(f"constraint {name!r}: weight must be finite and >= 0, not {weight!r}")
    if level is not None:
        if not isinstance(level, str):
            raise TypeError(f"constraint {name!r}: level must be a Level, its name or None, not {level!r}")
        if level not in tuple(Level):
            raise ValueError(f"constraint {name!r}: level must be 'hard', 'medium' or 'soft', not {level!r}")
    if isinstance(exponent, bool) or not isinstance(exponent, numbers.Real):
        raise TypeError(f"constraint {name!r}: exponent must be a number, not {exponent!r}")
    checked_exponent = float(exponent)
    if not math.isfinite(checked_exponent) or checked_exponent <= 0:
        raise ValueError(f"constraint {name!r}: exponent must be finite and > 0, not {exponent!r}")
    if isinstance(offset, bool) or not isinstance(offset, numbers.Real):
        raise TypeError(f"constraint {name!r}: offset must be a number, not {offset!r}")
    checked_offset = float(offset)
    if not math.isfinite(checked_offset):
        raise ValueError(f"constraint {name!r}: offset must be finite, not {offset!r}")
    if not is_bool(clip):
        raise TypeError(f"constraint {name!r}: clip must be True or False, not {clip!r}")
    return checked_weight, checked_exponent, checked_offset


def is_bool(value: Any) -> bool:
    """bool, or numpy's bool scalar (``numpy.bool_``), without importing numpy."""
    if isinstance(value, bool):
        return True
    kind = type(value)
    return kind.__module__ == "numpy" and kind.__name__ in ("bool_", "bool")


def adopt_spec_classes(namespace: dict[str, Any]) -> None:
    """Set ``__module__`` of the spec classes a ``constraints`` module imports from ``_constraints/`` to that
    module, so a pickle, a ``repr`` and a traceback name the public path. Called once by each
    ``constraints.py``, after its imports.
    """
    module = namespace["__name__"]
    private = module.rpartition(".")[0] + "._constraints."
    for value in list(namespace.values()):
        if isinstance(value, type) and issubclass(value, Constraint) and value.__module__.startswith(private):
            value.__module__ = module


def default_set(namespace: Mapping[str, Any]) -> tuple[Constraint, ...]:
    """The ready-made instances in a ``_catalog`` module that a solve scores unless told otherwise."""
    return tuple(value for value in namespace.values() if isinstance(value, Constraint) and value.in_defaults)


def select(constraints: Iterable[Any] | None, defaults: Sequence[Any]) -> list[Any]:
    """The ``get_constraints`` contract: ``None`` = ``defaults``; a list replaces them.

    An empty list is an error. A name may appear several times; each pick is scored on its own and they add up.
    The same rules as the C++ ``applyConstraints``.
    """
    if constraints is None:
        return list(defaults)
    picked = list(constraints)
    if not picked:
        raise ValueError("constraints must not be empty (pass None for the defaults)")
    return picked


def with_always_on(picks: list[Any], costs: Mapping[str, Any], spec_type: type) -> list[Any]:
    """``picks`` with the always-on constraint ``spec_type`` appended where the engine added it.

    Routing's ``addAlwaysOnConstraints`` adds a constraint to selections that do not score it and reports it in
    ``constraint_costs()`` under the name's next instance key, so it was added exactly when ``costs`` holds that
    key.
    """
    held = sum(1 for pick in picks if pick.name == spec_type.name)
    key = spec_type.name if held == 0 else f"{spec_type.name}#{held + 1}"
    return [*picks, spec_type()] if key in costs else list(picks)


class ParameterUse(NamedTuple):
    """An input parameter set away from its default, and the costs that give it an effect.

    ``where`` names what carries it ("vehicle V1"), ``field`` the parameter, ``default`` the value that leaves
    it unset, and ``costs`` the constraint names that read it.
    """

    where: str
    field: str
    default: Any
    costs: tuple[str, ...]


def is_set(value: Any, default: Any) -> bool:
    """Whether a parameter is away from its default. For a default of None or empty, any empty value (None, "", [])
    leaves it unset too; 0 is a value.
    """
    if default is None or (isinstance(default, (list, tuple, dict, str)) and not default):
        return bool(value) or value == 0
    return value != default


def require_costs(
    uses: Iterable[ParameterUse], constraints: Iterable[Any], *, check_picks: Callable[[], Any] | None = None
) -> None:
    """Refuse parameters that the selection gives no effect: ValueError naming each one.

    ``uses`` are the parameters an input sets, with the costs that read them (``models.parameter_uses`` of a use
    case); ``constraints`` is the effective selection (``get_constraints(constraints)``). A parameter needs at
    least one of its costs in the selection; a weight of 0 counts. Each missing pair is named once, with the
    first place that sets it and how many more do.

    ``check_picks`` scores the picks once before a refusal, so a misspelt name or a bad knob is reported first.
    ``constraints`` is read once: pass a list and hand the same list on to the solve.
    """
    uses = list(uses)
    if not uses:
        return
    # A spec or a dict carries its snake_case name.
    names = {
        str(pick.get("name") if isinstance(pick, Mapping) else getattr(pick, "name", pick)) for pick in constraints
    }
    missing: dict[tuple[str, tuple[str, ...]], list[ParameterUse]] = {}
    for use in uses:
        if not names.intersection(use.costs):
            missing.setdefault((use.field, use.costs), []).append(use)
    if not missing:
        return
    if check_picks is not None:
        check_picks()
    lines = []
    for (name, costs), found in missing.items():
        more = f" (and {len(found) - 1} more)" if len(found) > 1 else ""
        what = (
            f"{costs[0]}, the cost that scores it"
            if len(costs) == 1
            else f"{' or '.join(costs)}, the costs that score it"
        )
        lines.append(
            f"{found[0].where}{more} sets {name}, but the constraints leave out {what}: add one, or "
            f"leave {name} at its default ({found[0].default!r})"
        )
    raise ValueError("; ".join(lines))
