"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`ts.solve(schedule)`) enables all four constraints at their default weights.
This module is the alternative path next to it: pick constraints, change weights, change
levels, shape the cost, and pass the list to `solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.tournament_scheduling as ts
    from optimaru.tournament_scheduling.constraints import (
        ConfrontationCountImbalanceCost, TeamConflictCost, TeamUnavailabilityCost,
        get_constraints,
    )

    ts.solve(schedule, constraints=get_constraints())           # the defaults as-is
    ts.solve(schedule, constraints=[                             # picked
        TeamConflictCost(), TeamUnavailabilityCost(), ConfrontationCountImbalanceCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``team_conflict_cost`` is
``TeamConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the C++ component default (``ts.constraint_info()``
               lists them; every default is 1).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels. ``AssignmentCountImbalanceCost`` is
               **medium** by default: folded into the engine's soft level as
               ``medium * 1e6`` (``MEDIUM_SCALE``), like any constraint moved onto
               medium. On another level, ``level="hard"`` charges one
               hard unit per raw unit (the global total, rounded),
               ``level="soft"`` one soft unit per raw unit, and a ``weight`` is in
               units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per team for the two hard constraints and on the
               total for the two imbalance constraints. 2.0 = squared, so
               concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a unit below the offset lowers the
               penalty. The literal form charges every unit the constraint
               evaluates, a raw 0 included: every team for ``TeamConflictCost``,
               only the teams with an unavailability fact for
               ``TeamUnavailabilityCost`` (its ``constraint_costs()`` entry lists
               them as ``"units"``), and the one total for an imbalance. With
               an offset it is refused on hard (``TeamConflictCost`` and
               ``TeamUnavailabilityCost`` by default), because hard 0 must mean
               no violation; medium folds into soft here, so it takes the
               literal formula.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The head-to-head imbalance, plus its square
beyond 2::

    ts.solve(schedule, constraints=[
        *get_constraints(),
        ConfrontationCountImbalanceCost(exponent=2, offset=2),
    ])

``ts.constraint_costs(schedule, picks)`` keys the second pick
``"confrontation_count_imbalance_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``TeamConflictCost`` -> ``team_conflict_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`ts.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.team_unavailability_cost import TeamUnavailabilityCost
from ._constraints.assignment_count_imbalance_cost import AssignmentCountImbalanceCost
from ._constraints.confrontation_count_imbalance_cost import ConfrontationCountImbalanceCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AssignmentCountImbalanceCost",
    "ConfrontationCountImbalanceCost",
    "Constraint",
    "DisruptionCost",
    "Level",
    "Score",
    "TeamConflictCost",
    "TeamUnavailabilityCost",
    "assignment_count_imbalance_cost",
    "confrontation_count_imbalance_cost",
    "disruption_cost",
    "get_constraints",
    "score",
    "team_conflict_cost",
    "team_unavailability_cost",
]


#: Ready-made default instances (``team_conflict_cost`` is ``TeamConflictCost()``).
team_conflict_cost = TeamConflictCost()
team_unavailability_cost = TeamUnavailabilityCost()
assignment_count_imbalance_cost = AssignmentCountImbalanceCost()
confrontation_count_imbalance_cost = ConfrontationCountImbalanceCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints first, globals after).
_DEFAULTS = (
    team_conflict_cost,
    team_unavailability_cost,
    assignment_count_imbalance_cost,
    confrontation_count_imbalance_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all four default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (pass
    None for the defaults); a constraint named several times is scored once per
    pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `ts.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = ts.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])
        score(raw, [TeamConflictCost(), TeamConflictCost(exponent=2, offset=1)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` (a
    second pick of a constraint reads the same raw costs with its own knobs) and hard
    contributions are **rounded per unit** before summing (the same order as the
    engine's applyRaw; rounding the total afterwards gives different values).

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft) — the same as
    `schedule.score`: the medium level (`assignment_count_imbalance_cost`) is
    folded into soft as ``medium * 1e6``, the ``medium_fold`` every entry of
    ``costs`` carries.
    """
    return score_costs(costs, get_constraints(constraints))
