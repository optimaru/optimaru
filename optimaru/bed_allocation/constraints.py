"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ba.solve(plan)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.bed_allocation as ba
    from optimaru.bed_allocation.constraints import (
        BedConflictCost, DepartmentSpecialtyCost, UnassignedStaysCost, get_constraints,
    )

    ba.solve(plan, constraints=get_constraints())              # the defaults
    ba.solve(plan, constraints=[                                # picked
        BedConflictCost(), UnassignedStaysCost(), DepartmentSpecialtyCost(weight=40),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ba.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect. A unit is a bed; UnassignedStaysCost evaluates only "no bed", MixedGenderRoomCost has one
total. With ``clip=False`` an empty bed is charged too, and an offset is refused on hard, because hard 0 must
mean no violation.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The unassigned
nights, plus the square of those beyond 10::

    ba.solve(plan, constraints=[
        *get_constraints(),
        UnassignedStaysCost(exponent=2, offset=10),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.bed_conflict_cost import BedConflictCost
from ._constraints.female_in_male_room_cost import FemaleInMaleRoomCost
from ._constraints.male_in_female_room_cost import MaleInFemaleRoomCost
from ._constraints.mixed_gender_room_cost import MixedGenderRoomCost
from ._constraints.department_min_age_cost import DepartmentMinAgeCost
from ._constraints.department_max_age_cost import DepartmentMaxAgeCost
from ._constraints.required_patient_equipment_cost import RequiredPatientEquipmentCost
from ._constraints.unassigned_stays_cost import UnassignedStaysCost
from ._constraints.preferred_max_room_capacity_cost import PreferredMaxRoomCapacityCost
from ._constraints.department_specialty_cost import DepartmentSpecialtyCost
from ._constraints.department_specialty_priority_cost import DepartmentSpecialtyPriorityCost
from ._constraints.preferred_patient_equipment_cost import PreferredPatientEquipmentCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "BedConflictCost",
    "Constraint",
    "DepartmentMaxAgeCost",
    "DepartmentMinAgeCost",
    "DepartmentSpecialtyCost",
    "DepartmentSpecialtyPriorityCost",
    "DisruptionCost",
    "FemaleInMaleRoomCost",
    "Level",
    "MaleInFemaleRoomCost",
    "MixedGenderRoomCost",
    "PreferredMaxRoomCapacityCost",
    "PreferredPatientEquipmentCost",
    "RequiredPatientEquipmentCost",
    "Score",
    "UnassignedStaysCost",
    "bed_conflict_cost",
    "department_max_age_cost",
    "department_min_age_cost",
    "department_specialty_cost",
    "department_specialty_priority_cost",
    "disruption_cost",
    "female_in_male_room_cost",
    "get_constraints",
    "male_in_female_room_cost",
    "mixed_gender_room_cost",
    "preferred_max_room_capacity_cost",
    "preferred_patient_equipment_cost",
    "required_patient_equipment_cost",
    "score",
    "unassigned_stays_cost",
]


#: Ready-made default instances (``bed_conflict_cost`` is ``BedConflictCost()``).
bed_conflict_cost = BedConflictCost()
female_in_male_room_cost = FemaleInMaleRoomCost()
male_in_female_room_cost = MaleInFemaleRoomCost()
mixed_gender_room_cost = MixedGenderRoomCost()
department_min_age_cost = DepartmentMinAgeCost()
department_max_age_cost = DepartmentMaxAgeCost()
required_patient_equipment_cost = RequiredPatientEquipmentCost()
unassigned_stays_cost = UnassignedStaysCost()
preferred_max_room_capacity_cost = PreferredMaxRoomCapacityCost()
department_specialty_cost = DepartmentSpecialtyCost()
department_specialty_priority_cost = DepartmentSpecialtyPriorityCost()
preferred_patient_equipment_cost = PreferredPatientEquipmentCost()

#: In the order of `ba.list_constraints()`. disruption_cost is not a default: pick it with a reference plan.
disruption_cost = DisruptionCost()

_DEFAULTS = (
    bed_conflict_cost,
    female_in_male_room_cost,
    male_in_female_room_cost,
    department_min_age_cost,
    department_max_age_cost,
    required_patient_equipment_cost,
    unassigned_stays_cost,
    preferred_max_room_capacity_cost,
    department_specialty_cost,
    department_specialty_priority_cost,
    preferred_patient_equipment_cost,
    mixed_gender_room_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([BedConflictCost(), DepartmentSpecialtyCost(weight=40)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ba.constraint_costs(plan)` returns. Fetch it once and rescore it with other weights::

        raw = ba.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [BedConflictCost(), UnassignedStaysCost(weight=3)])
        score(raw, [UnassignedStaysCost(), UnassignedStaysCost(exponent=2, offset=10)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
