"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`mnt.solve(schedule)`) enables all six constraints at their default
weights. This module is the alternative path next to it: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.maintenance_scheduling as mnt
    from optimaru.maintenance_scheduling.constraints import (
        CrewConflictCost, TagConflictCost, get_constraints,
    )

    mnt.solve(schedule, constraints=get_constraints())          # the defaults as-is
    mnt.solve(schedule, constraints=[                           # picked
        CrewConflictCost(), TagConflictCost(weight=10_000),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``crew_conflict_cost``
is ``CrewConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (MinStartDateCost, MaxEndDateCost, CrewConflictCost and
               BeforeIdealEndDateCost 1, TagConflictCost 1000,
               AfterIdealEndDateCost 1'000'000); ``mnt.constraint_info()`` reports them.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``. 2.0 = squared, so concentrated violations grow much
               costlier. The four date constraints shape per (start date, crew) cell; the
               two global conflict constraints shape their single total.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a cell below the offset — an empty one
               (cost 0) included, every crew on every start date — lowers the
               penalty, and a global total below it does too. With an offset it
               is refused on hard (``MinStartDateCost``, ``MaxEndDateCost`` and
               ``CrewConflictCost`` by default), because hard 0 must mean no
               violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. A tag-conflict day costs 1000, and the total
beyond ten days costs its square on top::

    mnt.solve(schedule, constraints=[
        *get_constraints(),
        TagConflictCost(weight=100, exponent=2, offset=10),
    ])

``mnt.constraint_costs(schedule, picks)`` keys the second pick ``"tag_conflict_cost#2"``.

The weight ratio of the three soft terms (1 : 1'000 : 1'000'000) is the character of this
domain — lateness is a thousand times a tag conflict and a million times early completion.

Names (`name`) are the C++ component names in snake_case
(``CrewConflictCost`` -> ``crew_conflict_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `mnt.list_constraints()`.
Module-level instance names use the same snake_case, so they match the strings
`list_constraints()` prints. (The ``_cost`` suffix also keeps the constraint names
apart from the job fields ``min_start_date`` / ``max_end_date`` they read.)
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.min_start_date_cost import MinStartDateCost
from ._constraints.max_end_date_cost import MaxEndDateCost
from ._constraints.before_ideal_end_date_cost import BeforeIdealEndDateCost
from ._constraints.after_ideal_end_date_cost import AfterIdealEndDateCost
from ._constraints.crew_conflict_cost import CrewConflictCost
from ._constraints.tag_conflict_cost import TagConflictCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.crew_workload_balance_cost import CrewWorkloadBalanceCost
from ._constraints.max_parallel_jobs_cost import MaxParallelJobsCost
from ._constraints.preferred_crew_cost import PreferredCrewCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AfterIdealEndDateCost",
    "BeforeIdealEndDateCost",
    "Constraint",
    "CrewConflictCost",
    "CrewWorkloadBalanceCost",
    "DisruptionCost",
    "Level",
    "MaxEndDateCost",
    "MaxParallelJobsCost",
    "MinStartDateCost",
    "PreferredCrewCost",
    "Score",
    "TagConflictCost",
    "after_ideal_end_date_cost",
    "before_ideal_end_date_cost",
    "crew_conflict_cost",
    "crew_workload_balance_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "max_end_date_cost",
    "max_parallel_jobs_cost",
    "min_start_date_cost",
    "preferred_crew_cost",
    "score",
    "tag_conflict_cost",
]


#: Ready-made default instances (``crew_conflict_cost`` is ``CrewConflictCost()``).
min_start_date_cost = MinStartDateCost()
max_end_date_cost = MaxEndDateCost()
before_ideal_end_date_cost = BeforeIdealEndDateCost()
after_ideal_end_date_cost = AfterIdealEndDateCost()
crew_conflict_cost = CrewConflictCost()
tag_conflict_cost = TagConflictCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints first, globals after).
_DEFAULTS = (
    min_start_date_cost,
    max_end_date_cost,
    before_ideal_end_date_cost,
    after_ideal_end_date_cost,
    crew_conflict_cost,
    tag_conflict_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


crew_workload_balance_cost = CrewWorkloadBalanceCost()
max_parallel_jobs_cost = MaxParallelJobsCost()
preferred_crew_cost = PreferredCrewCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all six default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([CrewConflictCost(), TagConflictCost(weight=10_000)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `mnt.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = mnt.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [CrewConflictCost(), TagConflictCost(weight=10_000)])
        score(raw, [TagConflictCost(), TagConflictCost(exponent=2, offset=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are **rounded per unit** before summing (the same order as the
    engine's applyRaw; rounding the total afterwards gives different values). A
    second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
