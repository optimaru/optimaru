"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `es.solve(schedule)` scores the eight default constraints at weight 1. With a list,
only the listed constraints are scored::

    import optimaru.employee_scheduling as es
    from optimaru.employee_scheduling.constraints import (
        DayPatternCost, MaxConsecutiveDaysCost, UndesiredDayCost, get_constraints,
    )

    es.solve(schedule, constraints=[
        *get_constraints(),
        MaxConsecutiveDaysCost(value=5, worker_indices=(0, 1)),    # for two employees
        DayPatternCost(pattern="Location A,OFF,Location B"),
        DayPatternCost(pattern="WORK,WORK,WORK,WORK,WORK,WORK,WORK"),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`es.constraint_info()` reports the defaults. The levels are hard and soft: ``level="medium"`` raises ValueError.
A unit is an employee; a global constraint has one total. The other fields are the constraint's own parameters,
checked here. ``worker_indices`` / ``shift_indices`` limit a constraint to some employees or shifts (None =
all), and ``clip=False`` then charges only those.

The same constraint may be picked several times, each with its own parameters and knobs, and the picks add up.
The undesired minutes, plus the square of those beyond 2 hours::

    es.solve(schedule, constraints=[
        *get_constraints(),
        UndesiredDayCost(weight=0.01, exponent=2, offset=120),
    ])

`optimaru.employee_scheduling.models` generates its JSON constraint models from these classes. This module does
not need pydantic.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, instance_keys, score_costs
from ._core import CONSTRAINT_NAMES
from ._core import MAX_DAY as MAX_DAY

# Every spec class and its ready-made instance (``required_skill_cost`` is ``RequiredSkillCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["ENTERPRISE_SPEC_CLASSES", "SPEC_CLASSES", "Constraint", "Level", "Score", "enterprise_constraints", "get_constraints", "instance_keys", "list_constraints", "score"]
__all__ += _catalog.__all__


#: Every spec, in the order of ``CONSTRAINT_NAMES``.
SPEC_CLASSES: tuple[type[Constraint], ...] = (
    RequiredSkillCost,
    EmployeeUnavailabilityCost,
    ShiftOverlapCost,
    MaxOneShiftPerDayCost,
    MinRestCost,
    UndesiredDayCost,
    DesiredDayCost,
    DesiredShiftCost,
    ShiftCountImbalanceCost,
    MaxConsecutiveDaysCost,
    MinConsecutiveDaysCost,
    MaxConsecutiveDaysOffCost,
    RestAfterConsecutiveWorkCost,
    MaxWeeklyMinutesCost,
    MinWeeklyMinutesCost,
    MinWeeklyRestDaysCost,
    AssignmentCost,
    UnassignedShiftsCost,
    ShiftCountGapCost,
    WeeklyMinutesGapCost,
    ShiftCoverageCost,
    LocationRunLengthCost,
    RestAfterLocationRunCost,
    LocationRunGapCost,
    WorkerLocationCountCost,
    DayPatternCost,
    TargetDaysOffCost,
    WorkerDayCountInRangeCost,
    LocationImbalanceCost,
    WorkerPairingCost,
)


#: Every Enterprise spec (see `enterprise_constraints()`): checked here and sent to the API, not scored here.
ENTERPRISE_SPEC_CLASSES: tuple[type[EnterpriseConstraint], ...] = (
    WeekendShareImbalanceCost,
    SplitWeekendCost,
    BackwardRotationCost,
    MaxConsecutiveNightsCost,
    NightShareImbalanceCost,
    MinSeniorPerDayCost,
    ShiftStartVariationCost,
    MaxTotalMinutesCost,
    MaxWorkingWeekendsCost,
    MaxConsecutiveWeekendsCost,
    IdenticalWeekendShiftCost,
    RollingWindowCost,
    MinConsecutiveDaysOffCost,
    WeeklyContinuousRestCost,
    MinTotalMinutesCost,
    UndesiredShiftCost,
    ShiftNearDayOffCost,
    MaxDistinctLocationsCost,
    SiteChangeRestCost,
)


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def list_constraints() -> list[str]:
    """Every constraint name `DecomposedCalculator.add` accepts. `constraint_info()` has their defaults, and one
    more row for ``disruption_cost``, which needs a reference plan.
    """
    return list(CONSTRAINT_NAMES)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the eight default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([RequiredSkillCost(), UndesiredDayCost(weight=2.0)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what ``constraint_costs(schedule, constraints)`` returns for the same list (None = the defaults
    in both). Fetch it once and rescore it with other weights, levels, exponents or offsets. The result equals
    the engine's. A second pick of a constraint without parameters may be scored from costs that hold it once;
    one with parameters needs its own ``"<name>#<k>"`` entry.
    """
    return score_costs(costs, get_constraints(constraints))
