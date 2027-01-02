"""The soft weights of a solve, and the checks of a constraint selection."""

from collections.abc import Mapping
from typing import Any

from .._constraint import check_knobs
from ._core import canon
from .constraints import default_weights

__all__ = ["check_selection_weights", "default_solve_weights", "picks_only", "soft_weights"]

_SOFT_DEFAULTS = default_weights()
# The soft constraints a solve without constraints= can reweight. A new soft component gets its field only when
# it joins the default set (docs/extending.md, step 5), so there may be fewer fields than soft names. A field
# the catalog does not know is a misspelt binding.
_WEIGHT_FIELDS = frozenset(name for name, value in vars(canon.ObjectiveWeights).items() if isinstance(value, property))
if not _WEIGHT_FIELDS <= _SOFT_DEFAULTS.keys():
    raise RuntimeError(
        f"canon.ObjectiveWeights fields {sorted(_WEIGHT_FIELDS - _SOFT_DEFAULTS.keys())} "
        f"are not soft constraints of the catalog {list(_SOFT_DEFAULTS)}"
    )


def soft_weights(weights: "canon.ObjectiveWeights | Mapping[str, float] | None" = None) -> dict[str, float]:
    """The weight of every soft constraint, by name in list_constraints() order.

    From an `ObjectiveWeights` (None = the defaults); a soft constraint without a field there takes its default
    weight. From a mapping, the weights of a selection: a name left out weighs 0, and one that is not a soft
    constraint raises ValueError.
    """
    if weights is None:
        weights = canon.ObjectiveWeights()
    if isinstance(weights, canon.ObjectiveWeights):
        return {
            name: getattr(weights, name) if name in _WEIGHT_FIELDS else default
            for name, default in _SOFT_DEFAULTS.items()
        }
    unknown = sorted(set(weights) - _SOFT_DEFAULTS.keys())
    if unknown:
        raise ValueError(f"unknown soft weight(s) {unknown}; the weights are keyed by {list(_SOFT_DEFAULTS)}")
    return {name: float(weights.get(name, 0.0)) for name in _SOFT_DEFAULTS}


def default_solve_weights(weights: Mapping[str, Any]) -> "canon.ObjectiveWeights":
    """The `ObjectiveWeights` of a solve without constraints= from soft weights by constraint name.

    ValueError for a name that is not a soft constraint, for a weight that is not a finite number >= 0, and for
    any weight but the default on a soft constraint without a field, because it would be ignored.
    """
    unknown = sorted(set(weights) - _SOFT_DEFAULTS.keys())
    if unknown:
        raise ValueError(f"unknown soft weight(s) {unknown}; the weights are keyed by {list(_SOFT_DEFAULTS)}")
    fixed = []
    for name, value in weights.items():
        if name in _WEIGHT_FIELDS:
            continue
        checked, _, _ = check_knobs(name, value, None, 1.0)
        if checked != _SOFT_DEFAULTS[name]:
            fixed.append(name)
    if fixed:
        raise ValueError(f"{fixed} cannot be reweighted here (no ObjectiveWeights field); pick them with constraints=")
    return canon.ObjectiveWeights(**{name: value for name, value in weights.items() if name in _WEIGHT_FIELDS})


def picks_only(constraints) -> list:
    """The selection as a list; a constraint given by name is refused."""
    picks = list(constraints)
    for pick in picks:
        if isinstance(pick, str):
            raise TypeError(
                f"constraints takes Constraint specs, not names: {pick!r}; build one with "
                "constraints.spec_named(name) or a spec class such as constraints.TeacherGapCost()"
            )
    return picks


def check_selection_weights(constraints, weights) -> None:
    """Refuse changed `config.cost.weights` (an `ObjectiveWeights` or None) next to a selection, which has its own
    weights.
    """
    if constraints is None or weights is None:
        return
    if soft_weights(weights) != soft_weights():
        raise ValueError(
            "weights / config.cost.weights apply to a solve without constraints= only; with it, give each pick its weight"
        )
