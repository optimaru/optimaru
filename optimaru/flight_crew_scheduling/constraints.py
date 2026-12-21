"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`fcs.solve(schedule)`) enables all six constraints at their default
weights. This module is the alternative path next to it:
pick constraints, change weights, change levels, shape the cost, and pass the list to
`solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.flight_crew_scheduling as fcs
    from optimaru.flight_crew_scheduling.constraints import (
        FlightConflictCost, RequiredSkillCost, get_constraints,
    )

    fcs.solve(schedule, constraints=get_constraints())          # the defaults as-is
    fcs.solve(schedule, constraints=[                           # picked
        FlightConflictCost(), RequiredSkillCost(weight=500),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``required_skill_cost``
is ``RequiredSkillCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (RequiredSkillCost 100, FlightConflictCost 10,
               TransferBetweenTwoFlightsCost 1, EmployeeUnavailabilityCost 10,
               the two home-airport constraints 1000); ``fcs.constraint_info()`` reports them.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping per employee: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow much
               costlier.
- ``offset``   (keyword) shifts that shaping per employee; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so an employee below the offset — an idle
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (the four hard constraints by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. A conflict costs its weight, and every conflict an
employee has beyond the first costs its square on top::

    fcs.solve(schedule, constraints=[
        *get_constraints(),
        FlightConflictCost(weight=10, exponent=2, offset=1),
    ])

``fcs.constraint_costs(schedule, picks)`` keys the second pick ``"flight_conflict_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``RequiredSkillCost`` -> ``required_skill_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `fcs.list_constraints()`.
Module-level instance names use the same snake_case, so they match the strings
`list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.flight_conflict_cost import FlightConflictCost
from ._constraints.transfer_between_two_flights_cost import TransferBetweenTwoFlightsCost
from ._constraints.employee_unavailability_cost import EmployeeUnavailabilityCost
from ._constraints.first_assignment_not_departing_from_home_cost import FirstAssignmentNotDepartingFromHomeCost
from ._constraints.last_assignment_not_arriving_at_home_cost import LastAssignmentNotArrivingAtHomeCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DisruptionCost",
    "EmployeeUnavailabilityCost",
    "FirstAssignmentNotDepartingFromHomeCost",
    "FlightConflictCost",
    "LastAssignmentNotArrivingAtHomeCost",
    "Level",
    "RequiredSkillCost",
    "Score",
    "TransferBetweenTwoFlightsCost",
    "disruption_cost",
    "employee_unavailability_cost",
    "first_assignment_not_departing_from_home_cost",
    "flight_conflict_cost",
    "get_constraints",
    "last_assignment_not_arriving_at_home_cost",
    "required_skill_cost",
    "score",
    "transfer_between_two_flights_cost",
]


#: Ready-made default instances (``required_skill_cost`` is ``RequiredSkillCost()``).
required_skill_cost = RequiredSkillCost()
flight_conflict_cost = FlightConflictCost()
transfer_between_two_flights_cost = TransferBetweenTwoFlightsCost()
employee_unavailability_cost = EmployeeUnavailabilityCost()
first_assignment_not_departing_from_home_cost = FirstAssignmentNotDepartingFromHomeCost()
last_assignment_not_arriving_at_home_cost = LastAssignmentNotArrivingAtHomeCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    required_skill_cost,
    flight_conflict_cost,
    transfer_between_two_flights_cost,
    employee_unavailability_cost,
    first_assignment_not_departing_from_home_cost,
    last_assignment_not_arriving_at_home_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all six default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([FlightConflictCost(), RequiredSkillCost(weight=500)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `fcs.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each employee (before weight, exponent, offset and level
    rounding). Fetch it once and rescore with different weights without re-solving::

        raw = fcs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [FlightConflictCost(), RequiredSkillCost(weight=500)])
        score(raw, [FlightConflictCost(), FlightConflictCost(exponent=2, offset=1)])

    No solver and no search are involved. The arithmetic matches the engine —
    each employee contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per employee** before summing (the same order
    as the engine; rounding the total afterwards gives different values). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
