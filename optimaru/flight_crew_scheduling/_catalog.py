"""Every constraint of `optimaru.flight_crew_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.employee_unavailability_cost import EmployeeUnavailabilityCost
from ._constraints.first_assignment_not_departing_from_home_cost import FirstAssignmentNotDepartingFromHomeCost
from ._constraints.flight_conflict_cost import FlightConflictCost
from ._constraints.last_assignment_not_arriving_at_home_cost import LastAssignmentNotArrivingAtHomeCost
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.transfer_between_two_flights_cost import TransferBetweenTwoFlightsCost

__all__ = [
    "DisruptionCost",
    "EmployeeUnavailabilityCost",
    "FirstAssignmentNotDepartingFromHomeCost",
    "FlightConflictCost",
    "LastAssignmentNotArrivingAtHomeCost",
    "RequiredSkillCost",
    "TransferBetweenTwoFlightsCost",
    "disruption_cost",
    "employee_unavailability_cost",
    "first_assignment_not_departing_from_home_cost",
    "flight_conflict_cost",
    "last_assignment_not_arriving_at_home_cost",
    "required_skill_cost",
    "transfer_between_two_flights_cost",
]

disruption_cost = DisruptionCost()
employee_unavailability_cost = EmployeeUnavailabilityCost()
first_assignment_not_departing_from_home_cost = FirstAssignmentNotDepartingFromHomeCost()
flight_conflict_cost = FlightConflictCost()
last_assignment_not_arriving_at_home_cost = LastAssignmentNotArrivingAtHomeCost()
required_skill_cost = RequiredSkillCost()
transfer_between_two_flights_cost = TransferBetweenTwoFlightsCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
