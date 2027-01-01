"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fcs.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.flight_crew_scheduling as fcs
    from optimaru.flight_crew_scheduling.constraints import (
        FlightConflictCost, RequiredSkillCost, get_constraints,
    )

    picks = [
        RequiredSkillCost(weight=500) if spec.name == "required_skill_cost" else spec
        for spec in get_constraints()
    ]
    solved = fcs.solve(schedule, constraints=picks)                     # one default changed
    solved = fcs.solve(schedule, constraints=[FlightConflictCost(), RequiredSkillCost()])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fcs.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is an employee,
one without flights included.

The same constraint may be picked several times, each with its own knobs, and the picks add up. A conflict costs
10, and the conflicts an employee has beyond the first cost 10 times their square on top::

    fcs.solve(schedule, constraints=[
        *get_constraints(),
        FlightConflictCost(weight=10, exponent=2, offset=1),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([FlightConflictCost(), RequiredSkillCost(weight=500)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fcs.constraint_costs(schedule)` returns. Fetch it once and rescore it with other
    weights::

        raw = fcs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [FlightConflictCost(), RequiredSkillCost(weight=500)])
        score(raw, [FlightConflictCost(), FlightConflictCost(exponent=2, offset=1)])

    The result equals the engine's: each employee contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per employee. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
