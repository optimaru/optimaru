"""A score in plain Python: constraint picks applied to raw costs, with the engine's arithmetic."""

import math
from collections.abc import Iterable, Mapping
from typing import Any, NamedTuple

from ._constraint import Level, check_knobs
from ._enterprise_constraint import refuse_enterprise_picks

__all__ = ["Score", "instance_keys", "score_costs", "shape"]


def _params_of(spec: Any) -> dict[str, Any]:
    params = getattr(spec, "params", None)
    return params() if callable(params) else {}


def instance_keys(constraints: Iterable[Any]) -> list[str]:
    """The ``constraint_costs()`` key of each pick, in order: the name, and ``"<name>#<k>"`` for its k-th pick (k
    >= 2). The same rule as the C++ ``python::instance_keys``.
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
    """Sign-preserving power, shifted by ``offset``: the engine's ``shape_cost``.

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


# The range of a score, as in levels.hpp: a contribution must be finite, and one that counts
# toward hard below 2**62 in magnitude, or scoring raises OverflowError; the hard total saturates at +-(2**63 -
# 1). The messages are word for word the engine's (ContributionOverflowError).
_MAX_HARD_CONTRIBUTION = 2.0**62
_HARD_SCORE_LIMIT = 2**63 - 1


def _contribution(
    name: str, weight: float, cost: float, exponent: float, offset: float = 0.0, clip: bool = True
) -> float:
    if weight == 0:
        # Weight 0 contributes exactly 0 at any exponent or offset (0 * inf would be nan), as in weighted_cost().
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


def check_literal_offset(name: str, level: str, offset: float, clip: Any, fold: tuple[str, float] | None) -> None:
    """Refuse ``clip=False`` with an offset != 0 on a level that counts toward the hard score: hard, and medium
    where the domain folds it below hard.

    The literal formula charges every evaluated unit, so one unit's slack would cancel another's violation, or a
    unit without a violation would cost something; hard 0 must mean no violation. ``level`` is the effective one
    and ``offset`` the double the engine reads (`check_knobs`). Same words as ``python::check_literal_offset``.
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

    ``constraint_costs()`` marks such an entry ``"signed"`` (the engine's ``raw_cost_can_be_negative``, for example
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
        weight, exponent, offset = check_knobs(spec.name, spec.weight, spec.level, exponent, offset, clip)
        clip = bool(clip)
        level = _level(spec, entry)
        check_literal_offset(spec.name, level, offset, clip, fold)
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
