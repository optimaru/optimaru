"""The constraint-spec base shared by every optimaru use-case package.

A use case has one spec class per module of its private ``_constraints/`` package, and its ``constraints.py``
lists them::

    # optimaru/<use case>/_constraints/facility_capacity_cost.py
    from ..._constraint import Constraint

    class FacilityCapacityCost(Constraint):
        name = "facility_capacity_cost"
        label_en = "Facility capacity"
        label_ko = "시설 용량"
        description_en = "..."
        description_ko = "..."

    # optimaru/<use case>/constraints.py
    from .._constraint import Score, score_costs, select
    from ._constraints.facility_capacity_cost import FacilityCapacityCost

    facility_capacity_cost = FacilityCapacityCost()  # the ready-made FacilityCapacityCost()
    _DEFAULTS = (facility_capacity_cost, ...)

    def get_constraints(constraints=None):
        return select(constraints, _DEFAULTS)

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
from typing import Any, ClassVar, NamedTuple, NoReturn

__all__ = [
    "Constraint",
    "Disruption",
    "EnterpriseConstraint",
    "EnterpriseOnlyError",
    "Level",
    "ListDisruption",
    "Score",
    "enterprise_constraints",
    "instance_keys",
    "score_costs",
    "select",
    "shape",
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
        _check_knobs(self.name, self.weight, self.level, self.exponent, self.offset, self.clip)
        for name, value in self.params().items():
            readable = _re_readable(value)
            if readable is not value:
                object.__setattr__(self, name, readable)

    def params(self) -> dict[str, Any]:
        """Return domain parameters, excluding the knobs weight, level, exponent, offset and clip."""
        return {field.name: getattr(self, field.name) for field in fields(self) if field.name not in _KNOBS}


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


# What an Enterprise constraint's parameter may be, by its name in `EnterpriseConstraint.kinds`. Every kind is
# plain JSON: a pair is a two-item list, a table a list of pairs. Lists become tuples, so a spec stays hashable.
_PARAMETER_KINDS = {
    "index": "an index (an int >= 0) into one of the problem's lists",
    "indices": "a list of indices (ints >= 0)",
    "index_pairs": "a list of [index, index] pairs",
    "index_labels": "a list of [index, label] pairs (label: a non-empty string)",
    "index_numbers": "a list of [index, number] pairs (number: finite and >= 0)",
    "index_counts": "a list of [index, count] pairs (count: an int >= 0)",
    "index_pair_numbers": "a list of [index, index, number] triples (number: finite and >= 0)",
    "labels": "a list of non-empty strings",
    "label_pairs": "a list of [label, label] pairs (labels: non-empty strings)",
    "label_counts": "a list of [label, count] pairs (count: an int >= 0)",
    "label_numbers": "a list of [label, number] pairs (number: finite and >= 0)",
    "whole": "an int >= 0",
    "count": "an int >= 1",
    "amount": "a finite number >= 0",
    "positive": "a finite number > 0",
    "fraction": "a number in (0, 1]",
    "ratio": "a number in [0, 1]",
    "minute": "a minute of the day, an int in [0, 1440)",
    "flag": "True or False",
}


def _an_index(value: Any) -> bool:
    return isinstance(value, numbers.Integral) and not isinstance(value, bool) and value >= 0


def _a_number(value: Any) -> bool:
    return isinstance(value, numbers.Real) and not isinstance(value, bool) and math.isfinite(float(value))


def _a_label(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _pairs(value: Any, second: Callable[[Any], bool]) -> tuple | None:
    if isinstance(value, (str, bytes)) or not isinstance(value, Iterable):
        return None
    out = []
    for item in value:
        if isinstance(item, (str, bytes)) or not isinstance(item, Iterable):
            return None
        pair = tuple(item)
        if len(pair) != 2 or not _an_index(pair[0]) or not second(pair[1]):
            return None
        out.append((int(pair[0]), pair[1]))
    return tuple(out)


def _tuples(value: Any, checks: tuple, casts: tuple) -> tuple | None:
    """A list of fixed-length rows, each entry passing its check; ``casts`` normalizes an entry (None keeps it)."""
    if isinstance(value, (str, bytes)) or not isinstance(value, Iterable):
        return None
    out = []
    for item in value:
        if isinstance(item, (str, bytes)) or not isinstance(item, Iterable):
            return None
        row = tuple(item)
        if len(row) != len(checks) or not all(check(entry) for check, entry in zip(checks, row, strict=True)):
            return None
        out.append(tuple(entry if cast is None else cast(entry) for cast, entry in zip(casts, row, strict=True)))
    return tuple(out)


def _items(value: Any, check: Callable[[Any], bool]) -> tuple | None:
    if isinstance(value, (str, bytes)) or not isinstance(value, Iterable):
        return None
    out = tuple(value)
    return out if all(check(item) for item in out) else None


def _parameter(name: str, field_name: str, kind: Any, value: Any) -> Any:
    """``value`` checked against ``kind`` (a `_PARAMETER_KINDS` name, or a tuple of the allowed strings) and
    normalized: lists to tuples, integral indices to ``int``. ``None`` means "not set".
    """
    if value is None:
        return None
    if isinstance(kind, tuple):
        if value in kind and isinstance(value, str):
            return value
        expected = "one of " + ", ".join(map(repr, kind))
    else:
        checked: Any = None
        if kind == "index":
            checked = int(value) if _an_index(value) else None
        elif kind == "indices":
            checked = _items(value, _an_index)
            checked = None if checked is None else tuple(int(index) for index in checked)
        elif kind == "index_pairs":
            checked = _pairs(value, _an_index)
            checked = None if checked is None else tuple((first, int(second)) for first, second in checked)
        elif kind == "index_labels":
            checked = _pairs(value, _a_label)
        elif kind == "index_numbers":
            checked = _pairs(value, lambda number: _a_number(number) and number >= 0)
        elif kind == "index_counts":
            checked = _tuples(value, (_an_index, _an_index), (int, int))
        elif kind == "label_counts":
            checked = _tuples(value, (_a_label, _an_index), (None, int))
        elif kind == "index_pair_numbers":
            checked = _tuples(
                value, (_an_index, _an_index, lambda number: _a_number(number) and number >= 0), (int, int, None)
            )
        elif kind == "labels":
            checked = _items(value, _a_label)
        elif kind == "label_pairs":
            checked = _tuples(value, (_a_label, _a_label), (None, None))
        elif kind == "label_numbers":
            checked = _tuples(value, (_a_label, lambda number: _a_number(number) and number >= 0), (None, None))
        elif kind == "whole":
            checked = int(value) if _an_index(value) else None
        elif kind == "count":
            checked = int(value) if _an_index(value) and value >= 1 else None
        elif kind == "amount":
            checked = value if _a_number(value) and value >= 0 else None
        elif kind == "positive":
            checked = value if _a_number(value) and value > 0 else None
        elif kind == "minute":
            checked = int(value) if _an_index(value) and value < 1440 else None
        elif kind == "flag":
            checked = bool(value) if _is_bool(value) else None
        elif kind == "ratio":
            checked = value if _a_number(value) and 0 <= value <= 1 else None
        elif kind == "fraction":
            checked = value if _a_number(value) and 0 < value <= 1 else None
        else:
            raise TypeError(f"constraint {name!r}: {field_name} has an unknown parameter kind {kind!r}")
        if checked is not None:
            return checked
        expected = _PARAMETER_KINDS[kind]
    raise ValueError(f"constraint {name!r}: {field_name} must be {expected}, not {value!r}")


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
            else {"kind": kind, "expects": _PARAMETER_KINDS[kind]}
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

    The engine side is ``core/optimaru/score/disruption_cost.hpp``. The reference travels to the optimaru API as
    a dict.
    """

    name = "disruption_cost"
    label_en = "Changes from the reference plan"
    label_ko = "기준 계획 대비 변경"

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


def _check_knobs(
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
    if not _is_bool(clip):
        raise TypeError(f"constraint {name!r}: clip must be True or False, not {clip!r}")
    return checked_weight, checked_exponent, checked_offset


def _is_bool(value: Any) -> bool:
    """bool, or numpy's bool scalar (``numpy.bool_``), without importing numpy."""
    if isinstance(value, bool):
        return True
    kind = type(value)
    return kind.__module__ == "numpy" and kind.__name__ in ("bool_", "bool")


def _params_of(spec: Any) -> dict[str, Any]:
    params = getattr(spec, "params", None)
    return params() if callable(params) else {}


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


def instance_keys(constraints: Iterable[Any]) -> list[str]:
    """The ``constraint_costs()`` key of each pick, in order: the name, and ``"<name>#<k>"`` for its k-th pick (k
    >= 2). The same rule as the C++ ``python::instanceKeys``.
    """
    seen: dict[str, int] = {}
    keys = []
    for spec in constraints:
        count = seen[spec.name] = seen.get(spec.name, 0) + 1
        keys.append(spec.name if count == 1 else f"{spec.name}#{count}")
    return keys


class Score(NamedTuple):
    """Engine-level (hard, soft) from ``score()``. Penalties, so <= 0 without rewards. A medium level is folded
    into soft or below hard, as the domain's C++ Score adapter does.
    """

    hard: int
    soft: float


def _power(cost: float, exponent: float) -> float:
    if exponent == 1.0 or cost == 0.0:
        return cost
    return -((-cost) ** exponent) if cost < 0.0 else cost**exponent


def shape(cost: float, exponent: float, offset: float = 0.0, clip: bool = True) -> float:
    """Sign-preserving power, shifted by ``offset``: the engine's shapeCost.

    ``shape(x, e)`` raises ``|x|`` to ``e`` and keeps the sign, so a reward never becomes a penalty. With an
    offset:

    - ``clip=True`` (the threshold): ``sign(x) * max(0, |x| - offset) ** e``; ``x == 0`` stays 0.
    - ``clip=False`` (the literal formula): ``shape(x - offset, e)``.

    The steps are the C++ ones, so both give the same float.
    """
    if offset == 0.0:
        return _power(cost, exponent)
    if not clip:
        return _power(cost - offset, exponent)
    if cost == 0.0:
        return 0.0
    excess = abs(cost) - offset
    if not excess > 0.0:
        return 0.0
    shaped = _power(excess, exponent)
    return -shaped if cost < 0.0 else shaped


def _round_half_away(value: float) -> int:
    """llround: half away from zero (Python's round() is banker's rounding).

    ``value - trunc(value)`` is exact for every finite double; ``value + 0.5`` is not (0.49999999999999994 and
    odd integers in [2**52, 2**53) would round the wrong way).
    """
    whole = math.trunc(value)
    fraction = value - whole
    return whole + (1 if fraction >= 0.5 else -1 if fraction <= -0.5 else 0)


# The range of a score (level.hpp, "The range of a score"): a contribution must be finite, and one that counts
# toward hard below 2**62 in magnitude, or scoring raises OverflowError; the hard total saturates at +-(2**63 -
# 1). The messages are word for word the engine's (ContributionOverflowError).
_MAX_HARD_CONTRIBUTION = 2.0**62
_HARD_SCORE_LIMIT = 2**63 - 1


def _contribution(
    name: str, weight: float, cost: float, exponent: float, offset: float = 0.0, clip: bool = True
) -> float:
    if weight == 0:
        # Weight 0 contributes exactly 0 at any exponent or offset (0 * inf would be nan), as in weightedCost().
        return 0.0
    try:
        value = weight * shape(cost, exponent, offset, clip)
    except OverflowError:
        # A power beyond a double: the engine's pow() gives +-inf with the sign of what was raised.
        base = cost - offset if offset != 0.0 and not clip else cost
        value = weight * math.copysign(math.inf, base)
    if not math.isfinite(value):
        raise OverflowError(
            f"constraint {name!r}: its contribution weight * cost^exponent is not finite ({value!r}); "
            "lower its weight or exponent"
        )
    return value


def _round_hard(name: str, value: float) -> int:
    if not abs(value) < _MAX_HARD_CONTRIBUTION:
        raise OverflowError(
            f"constraint {name!r}: a hard contribution of {value!r} exceeds the engine's limit of "
            "2**62 (about 4.6e18) per unit; lower its weight or exponent"
        )
    return _round_half_away(value)


def _saturate_hard(total: int) -> int:
    return max(-_HARD_SCORE_LIMIT, min(_HARD_SCORE_LIMIT, total))


def _default_level(entry: Mapping[str, Any]) -> str:
    """The component's default level, which ``level=None`` means. An entry built by hand without ``default_level``
    falls back on ``level``.
    """
    level = entry.get("default_level") or entry.get("level")
    if not level:
        raise ValueError(f"constraint entry {entry.get('name') or '?'!r} needs 'default_level' or 'level'")
    return level


def _default_weight(entry: Mapping[str, Any]) -> float:
    """The weight ``weight=None`` means: ``default_weight``, else ``weight`` (as for the level)."""
    weight = entry.get("default_weight")
    if weight is None:
        weight = entry.get("weight")
    if weight is None:
        raise ValueError(f"constraint entry {entry.get('name') or '?'!r} needs 'default_weight' or 'weight'")
    return weight


def _level(spec: Any, entry: Mapping[str, Any]) -> str:
    default = _default_level(entry)
    if spec.level is None:
        return default
    wanted = Level(spec.level).value
    fold = entry.get("medium_fold")
    if wanted == "medium" and fold is None:
        raise ValueError(f"constraint {spec.name!r}: this use case has no medium level")
    if entry.get("reward", False):
        if wanted == "hard":
            raise ValueError(f"constraint {spec.name!r} is a reward (raw cost <= 0) and cannot be hard")
        if wanted == "medium" and fold["kind"] == "below_hard":
            raise ValueError(
                f"constraint {spec.name!r} is a reward (raw cost <= 0) and cannot be medium here, "
                "where medium counts toward the hard score"
            )
    if wanted != default and not entry.get("level_flippable", True):
        raise ValueError(f"constraint {spec.name!r} is always {default}; level={wanted!r} is not allowed")
    return wanted


def _check_literal_offset(name: str, level: str, offset: float, clip: Any, fold: tuple[str, float] | None) -> None:
    """Refuse ``clip=False`` with an offset != 0 on a level that counts toward the hard score: hard, and medium
    where the domain folds it below hard.

    The literal formula charges every evaluated unit, so one unit's slack would cancel another's violation, or a
    unit without a violation would cost something; hard 0 must mean no violation. ``level`` is the effective one
    and ``offset`` the double the engine reads (`_check_knobs`). Same words as python::checkLiteralOffset.
    """
    if clip or float(offset) == 0.0:
        return
    if level == "hard":
        raise ValueError(
            f"constraint {name!r}: clip=False with a non-zero offset cannot be hard, because hard 0 "
            "must mean no violation; use clip=True (a threshold) or another level"
        )
    if level == "medium" and fold is not None and fold[0] == "below_hard":
        raise ValueError(
            f"constraint {name!r}: clip=False with a non-zero offset cannot be medium here, where "
            "medium counts toward the hard score; use clip=True (a threshold) or level='soft'"
        )


def _check_signed(name: str, level: str, entry: Mapping[str, Any], fold: tuple[str, float] | None) -> None:
    """Refuse a cost that can be negative on this problem on a level that counts toward the hard score.

    ``constraint_costs()`` marks such an entry ``"signed"`` (the engine's ``rawCostCanBeNegative``, for example
    quadratic assignment's cost matrices). A negative hard contribution would cancel another violation.
    ``level`` is the effective one. Same words as SignedCostLevelError.
    """
    if not entry.get("signed") or entry.get("reward", False):
        return
    head = f"constraint {name!r} can have a negative raw cost on this problem (a bonus) "
    if level == "hard":
        raise ValueError(head + "and cannot be hard")
    if level == "medium" and fold is not None and fold[0] == "below_hard":
        raise ValueError(head + "and cannot be medium here, where medium counts toward the hard score")


def _engine_order(read: list[tuple], costs: Mapping[str, Mapping[str, Any]]) -> list[tuple]:
    """The picks in the order the engine's calculator holds them.

    Unit constraints before global ones; within each, the first instance of every name in the order of
    ``constraint_costs()``, then the repeats in pick order. ``read`` holds ``(name, key, entry, ...)`` per pick,
    in pick order.
    """
    position: dict[str, int] = {}
    for key, entry in costs.items():
        position.setdefault(str(entry.get("name") or key.partition("#")[0]), len(position))

    def rank(item: tuple[int, tuple]) -> tuple:
        index, (name, key, entry, *_rest) = item
        repeat = "#" in key
        # A KeyError here is a bug in this module: a first pick was read from costs[name].
        first = index if repeat else position[str(entry.get("name") or name)]
        return (bool(entry.get("global", False)), repeat, first)

    return [pick for _index, pick in sorted(enumerate(read), key=rank)]


def _evaluated(entry: Mapping[str, Any]) -> list[float]:
    """The raw costs of the units a constraint evaluates: every unit's, or those the entry names in ``units`` (a
    scoped constraint). A raw 0 is included, which the literal offset formula charges too.
    """
    costs = entry["costs"]
    units = entry.get("units")
    return list(costs) if units is None else [costs[unit] for unit in units]


def _domain_fold(costs: Mapping[str, Mapping[str, Any]]) -> tuple[str, float] | None:
    """The domain's medium fold, which every entry of a medium domain carries."""
    fold: tuple[str, float] | None = None
    for name, entry in costs.items():
        reported = entry.get("medium_fold")
        if reported is None:
            continue
        entry_fold = (str(reported["kind"]), float(reported["unit"]))
        if entry_fold[0] not in ("into_soft", "below_hard"):
            raise ValueError(f"constraint {name!r} reports an unknown medium fold {entry_fold[0]!r}")
        if fold is not None and fold != entry_fold:
            raise ValueError(f"constraint {name!r} reports a different medium fold")
        fold = entry_fold
    return fold


def score_costs(costs: Mapping[str, Mapping[str, Any]], constraints: Iterable[Any]) -> Score:
    """Apply specs to raw constraint costs and produce the engine score, in pure Python.

    ``costs`` is what ``<package>.constraint_costs(solution)`` returns: per constraint the raw cost of each unit
    (before weight, exponent and level), its ``default_weight`` and ``default_level``, the ``units`` a scoped
    constraint evaluates, and the domain's medium fold. One scoring pass so answers every "what would this cost
    at weight 10 / as a soft term / squared beyond 10" question.

    The arithmetic is the engine's:

    - each evaluated unit contributes ``weight * shape(cost, exponent, offset, clip)``; hard contributions
      are rounded per unit (half away from zero) before summing;
    - a medium level is folded: ``into_soft`` adds ``medium * unit`` to soft, ``below_hard`` reports
      ``hard * unit + medium`` (rounded per unit), also when no medium constraint is selected;
    - a contribution that is not finite, or a hard one of 2**62 or more, raises OverflowError; the hard
      total saturates at ``-(2**63 - 1)``.

    Every spec in ``constraints`` is scored (pass ``select(...)``'s result), each from the entry under its
    `instance_keys` key; an unknown name raises ValueError. A repeated pick without domain parameters may use
    the first instance's entry, since their raw costs are the same.

    Raises ValueError, in the engine's words, for ``clip=False`` with an offset != 0, and for an entry marked
    ``"signed"``, on a level that counts toward the hard score. The literal formula also needs entries with
    ``"clip"``, as ``constraint_costs()`` reports them.

    A pick must carry ``name``, ``weight``, ``level`` and ``exponent``; ``offset`` and ``clip`` default to 0.0
    and True. Numbers count as the double ``float()`` makes of them.
    """
    constraints = list(constraints)
    refuse_enterprise_picks(constraints)  # never priced here, whatever the costs hold
    hard = 0
    soft = 0.0
    medium = 0.0
    fold = _domain_fold(costs)
    picked = list(constraints)
    # The engine's order of checks: every pick's knobs, level and literal offset in pick order, then the sign
    # rule in _engine_order, then the scoring.
    read = []
    for spec, key in zip(picked, instance_keys(picked)):
        entry = costs.get(key)
        if entry is None and key != spec.name and spec.name in costs and not _params_of(spec):
            # A repeat of a parameterless constraint has the first instance's raw costs.
            entry = costs[spec.name]
        if entry is None:
            if key != spec.name and spec.name in costs:
                raise ValueError(
                    f"constraint {spec.name!r} is picked more often than the costs hold it ({key!r} is "
                    "missing); compute constraint_costs() with the same constraint list"
                )
            available = sorted({str(value.get("name", name)) for name, value in costs.items()})
            raise ValueError(f"unknown constraint {spec.name!r}; available: " + ", ".join(map(repr, available)))
        exponent = 1.0 if spec.exponent is None else spec.exponent
        offset = getattr(spec, "offset", None)
        offset = 0.0 if offset is None else offset
        clip = getattr(spec, "clip", None)
        clip = True if clip is None else clip
        weight, exponent, offset = _check_knobs(spec.name, spec.weight, spec.level, exponent, offset, clip)
        clip = bool(clip)
        level = _level(spec, entry)
        _check_literal_offset(spec.name, level, offset, clip, fold)
        if not clip and offset != 0.0 and "clip" not in entry:
            # Without "clip" the entry was not built by constraint_costs(), so the units to charge are unknown.
            raise ValueError(
                f"constraint {spec.name!r}: these costs carry no 'clip' and do not say which "
                "units the constraint evaluates; compute them with constraint_costs() before scoring "
                "clip=False with an offset"
            )
        weight = _default_weight(entry) if weight is None else weight
        read.append((spec.name, key, entry, level, weight, exponent, offset, clip))
    for name, _key, entry, level, *_knobs in _engine_order(read, costs):
        _check_signed(name, level, entry, fold)
    for name, _key, entry, level, weight, exponent, offset, clip in read:
        values = [_contribution(name, weight, cost, exponent, offset, clip) for cost in _evaluated(entry)]
        if level == "hard":
            hard += sum(_round_hard(name, value) for value in values)
        elif level == "medium":
            if fold is None:
                raise ValueError(f"constraint {name!r} is medium-level, but the costs carry no medium_fold")
            if fold[0] == "below_hard":
                medium += sum(_round_hard(name, value) for value in values)
            else:
                medium += sum(values)
        else:
            soft += sum(values)
    if fold is not None:
        kind, unit = fold
        if kind == "below_hard":
            hard = hard * int(unit) + _round_half_away(medium)
        else:
            soft += medium * unit
    if not math.isfinite(soft):
        raise OverflowError(f"the soft score is not finite ({soft!r}); lower the soft weights or exponents")
    hard = _saturate_hard(hard)
    return Score(-hard, -soft if soft != 0.0 else 0.0)
