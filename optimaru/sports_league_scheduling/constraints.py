"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`sl.solve(schedule)`) enables all ten constraints at their default
weights. This module is the alternative path next to it: pick constraints, change
weights, change levels, shape the cost, and pass the list to
`solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.sports_league_scheduling as sl
    from optimaru.sports_league_scheduling.constraints import (
        TeamConflictCost, WorkdayClassicMatchesCost, get_constraints,
    )

    sl.solve(schedule, constraints=get_constraints())          # the defaults as-is
    sl.solve(schedule, constraints=[                           # picked
        TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``team_conflict_cost``
is ``TeamConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every constraint but WorkdayClassicMatchesCost,
               whose default is 1000). ``sl.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``. 2.0 = squared, so concentrated violations grow much
               costlier. The three unit constraints (StartToAwayHopCost,
               AwayToEndHopCost, WorkdayClassicMatchesCost) shape the cost of each
               round; the seven global constraints shape their one total.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a round below the offset — an empty one
               (cost 0) included — lowers the penalty, and a global total below it
               does too. With an offset it is refused on hard (``TeamConflictCost``
               and the other three hard globals by default), because hard 0 must
               mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. Every away-to-away kilometre costs 1, and the
total beyond 1000 km costs 0.01 x its square on top::

    sl.solve(schedule, constraints=[
        *get_constraints(),
        AwayToAwayHopCost(weight=0.01, exponent=2, offset=1000),
    ])

``sl.constraint_costs(schedule, picks)`` keys the second pick ``"away_to_away_hop_cost#2"``.

The five travel terms (`*_hop_cost`) are all in km, so adding them up makes sense.
The 1'000 of `workday_classic_matches_cost` is set against those km — expensive enough
that the search takes long detours to put a derby on a Saturday.

Names (`name`) are the C++ component names in snake_case
(``TeamConflictCost`` -> ``team_conflict_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `sl.list_constraints()`.
Module-level instance names use the same snake_case, so they match the strings
`list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.consecutive_home_matches_cost import ConsecutiveHomeMatchesCost
from ._constraints.consecutive_away_matches_cost import ConsecutiveAwayMatchesCost
from ._constraints.repeat_match_on_next_day_cost import RepeatMatchOnNextDayCost
from ._constraints.start_to_away_hop_cost import StartToAwayHopCost
from ._constraints.home_to_away_hop_cost import HomeToAwayHopCost
from ._constraints.away_to_away_hop_cost import AwayToAwayHopCost
from ._constraints.away_to_home_hop_cost import AwayToHomeHopCost
from ._constraints.away_to_end_hop_cost import AwayToEndHopCost
from ._constraints.workday_classic_matches_cost import WorkdayClassicMatchesCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AwayToAwayHopCost",
    "AwayToEndHopCost",
    "AwayToHomeHopCost",
    "ConsecutiveAwayMatchesCost",
    "ConsecutiveHomeMatchesCost",
    "Constraint",
    "DisruptionCost",
    "HomeToAwayHopCost",
    "Level",
    "RepeatMatchOnNextDayCost",
    "Score",
    "StartToAwayHopCost",
    "TeamConflictCost",
    "WorkdayClassicMatchesCost",
    "away_to_away_hop_cost",
    "away_to_end_hop_cost",
    "away_to_home_hop_cost",
    "consecutive_away_matches_cost",
    "consecutive_home_matches_cost",
    "disruption_cost",
    "get_constraints",
    "home_to_away_hop_cost",
    "repeat_match_on_next_day_cost",
    "score",
    "start_to_away_hop_cost",
    "team_conflict_cost",
    "workday_classic_matches_cost",
]


#: Ready-made default instances (``team_conflict_cost`` is ``TeamConflictCost()``).
start_to_away_hop_cost = StartToAwayHopCost()
away_to_end_hop_cost = AwayToEndHopCost()
workday_classic_matches_cost = WorkdayClassicMatchesCost()
team_conflict_cost = TeamConflictCost()
consecutive_home_matches_cost = ConsecutiveHomeMatchesCost()
consecutive_away_matches_cost = ConsecutiveAwayMatchesCost()
repeat_match_on_next_day_cost = RepeatMatchOnNextDayCost()
home_to_away_hop_cost = HomeToAwayHopCost()
away_to_away_hop_cost = AwayToAwayHopCost()
away_to_home_hop_cost = AwayToHomeHopCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints first, globals after).
_DEFAULTS = (
    start_to_away_hop_cost,
    away_to_end_hop_cost,
    workday_classic_matches_cost,
    team_conflict_cost,
    consecutive_home_matches_cost,
    consecutive_away_matches_cost,
    repeat_match_on_next_day_cost,
    home_to_away_hop_cost,
    away_to_away_hop_cost,
    away_to_home_hop_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all ten default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `sl.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = sl.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000)])
        score(raw, [AwayToAwayHopCost(), AwayToAwayHopCost(exponent=2, offset=1000)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are **rounded per unit** before summing (the same order as the
    engine's applyRaw; rounding the total afterwards gives different values).
    ``weight=None`` / ``level=None`` read the entry's default weight and level. A
    second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
