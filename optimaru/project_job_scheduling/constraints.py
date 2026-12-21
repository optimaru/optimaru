"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`pjs.solve(schedule)`) enables all four constraints at the default weights.
This module is the alternative path next to it: pick constraints, change weights, change
levels, shape the cost, and pass the list to `solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.project_job_scheduling as pjs
    from optimaru.project_job_scheduling.constraints import (
        MakespanCost, ProjectDelayCost, RenewableResourceCapacityCost, get_constraints,
    )

    pjs.solve(schedule, constraints=get_constraints())          # the defaults as-is
    pjs.solve(schedule, constraints=[                            # picked
        RenewableResourceCapacityCost(), ProjectDelayCost(), MakespanCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``makespan_cost`` is
``MakespanCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the component default (``pjs.constraint_info()`` reports
               them).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels. ``ProjectDelayCost`` is a MEDIUM
               constraint by default: ``level="hard"`` makes it one hard unit per
               day and ``level="soft"`` one soft unit per day (outside the 10^9
               medium fold), in the solver and in :func:`score` alike. A
               ``weight`` is in units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``. All four constraints are global, so it shapes each one's
               single total. 2.0 = squared, so concentrated violations grow much
               costlier.
- ``offset``   (keyword) shifts that shaping of the total; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a total below the offset lowers the
               penalty (a makespan under a target day is rewarded). With an
               offset it is refused on hard (both resource constraints by
               default), because hard 0 must mean no violation; medium folds
               into soft here, so it takes the literal formula.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The makespan, plus the square of the days beyond
day 40::

    pjs.solve(schedule, constraints=[
        *get_constraints(),
        MakespanCost(exponent=2, offset=40),
    ])

``pjs.constraint_costs(schedule, picks)`` keys the second pick ``"makespan_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``ProjectDelayCost`` -> ``project_delay_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `pjs.list_constraints()`.
Module-level instance names use the same snake_case, so they match the strings
`list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.non_renewable_resource_capacity_cost import NonRenewableResourceCapacityCost
from ._constraints.renewable_resource_capacity_cost import RenewableResourceCapacityCost
from ._constraints.project_delay_cost import ProjectDelayCost
from ._constraints.makespan_cost import MakespanCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.resource_leveling_cost import ResourceLevelingCost
from ._constraints.project_deadline_cost import ProjectDeadlineCost
from ._constraints.weighted_project_delay_cost import WeightedProjectDelayCost
from ._constraints.job_time_window_cost import JobTimeWindowCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DisruptionCost",
    "JobTimeWindowCost",
    "Level",
    "MakespanCost",
    "NonRenewableResourceCapacityCost",
    "ProjectDeadlineCost",
    "ProjectDelayCost",
    "RenewableResourceCapacityCost",
    "ResourceLevelingCost",
    "Score",
    "WeightedProjectDelayCost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "job_time_window_cost",
    "makespan_cost",
    "non_renewable_resource_capacity_cost",
    "project_deadline_cost",
    "project_delay_cost",
    "renewable_resource_capacity_cost",
    "resource_leveling_cost",
    "score",
    "weighted_project_delay_cost",
]


#: Ready-made default instances (``makespan_cost`` is ``MakespanCost()``).
non_renewable_resource_capacity_cost = NonRenewableResourceCapacityCost()
renewable_resource_capacity_cost = RenewableResourceCapacityCost()
project_delay_cost = ProjectDelayCost()
makespan_cost = MakespanCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

#: Default set — same order as `pjs.list_constraints()`.
_DEFAULTS = (
    non_renewable_resource_capacity_cost,
    renewable_resource_capacity_cost,
    project_delay_cost,
    makespan_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


resource_leveling_cost = ResourceLevelingCost()
project_deadline_cost = ProjectDeadlineCost()
weighted_project_delay_cost = WeightedProjectDelayCost()
job_time_window_cost = JobTimeWindowCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all four default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([RenewableResourceCapacityCost(), MakespanCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `pjs.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = pjs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RenewableResourceCapacityCost(), MakespanCost(weight=10)])
        score(raw, [MakespanCost(), MakespanCost(exponent=2, offset=40)])

    No solver and no search are involved. The arithmetic matches the engine —
    each total contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine; rounding the total afterwards gives different values). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft): the domain's medium
    fold (``medium_fold`` on every entry, into soft at 10^9) is applied, so it
    equals ``(score.hard, score.medium * 10**9 + score.soft)`` of a schedule scored
    by the same constraints.
    """
    return score_costs(costs, get_constraints(constraints))
