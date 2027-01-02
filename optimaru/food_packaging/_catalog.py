"""Every constraint of `optimaru.food_packaging`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.after_ideal_end_time_cost import AfterIdealEndTimeCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.operator_cleaning_conflict_cost import OperatorCleaningConflictCost
from ._constraints.squared_makespan_cost import SquaredMakespanCost
from ._constraints.unassigned_jobs_cost import UnassignedJobsCost

__all__ = [
    "AfterIdealEndTimeCost",
    "DisruptionCost",
    "MaxEndTimeCost",
    "OperatorCleaningConflictCost",
    "SquaredMakespanCost",
    "UnassignedJobsCost",
    "after_ideal_end_time_cost",
    "disruption_cost",
    "max_end_time_cost",
    "operator_cleaning_conflict_cost",
    "squared_makespan_cost",
    "unassigned_jobs_cost",
]

after_ideal_end_time_cost = AfterIdealEndTimeCost()
disruption_cost = DisruptionCost()
max_end_time_cost = MaxEndTimeCost()
operator_cleaning_conflict_cost = OperatorCleaningConflictCost()
squared_makespan_cost = SquaredMakespanCost()
unassigned_jobs_cost = UnassignedJobsCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
