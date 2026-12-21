"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`ba.solve(plan)`) enables all twelve constraints at their default
weights. This module is the alternative path next to it: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(plan, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.bed_allocation as ba
    from optimaru.bed_allocation.constraints import (
        BedConflictCost, DepartmentSpecialtyCost, UnassignedStaysCost, get_constraints,
    )

    ba.solve(plan, constraints=get_constraints())              # the defaults as-is
    ba.solve(plan, constraints=[                                # picked
        BedConflictCost(), UnassignedStaysCost(), DepartmentSpecialtyCost(weight=40),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``bed_conflict_cost`` is
``BedConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the component default (``ba.constraint_info()`` reports
               them; the plan carries none).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels. ``UnassignedStaysCost`` is the one
               MEDIUM constraint by default: ``level="hard"`` makes it one hard
               unit per night and ``level="soft"`` one soft unit per night
               (outside the 10^9 medium fold), in the solver and in :func:`score`
               alike. A ``weight`` is in units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per bed for the unit constraints and on the single total
               for the global ``MixedGenderRoomCost``. 2.0 = squared, so
               concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a unit below the offset lowers the
               penalty. The literal form charges every unit the constraint
               evaluates, a raw 0 included: every real bed (an empty one
               included, never the "no bed" sentinel) for the per-bed
               constraints, only the sentinel for ``UnassignedStaysCost``, and
               the one total for ``MixedGenderRoomCost``; a ``constraint_costs()``
               entry lists its evaluated units as ``"units"``. With an offset it
               is refused on hard (the seven hard constraints by default),
               because hard 0 must mean no violation; medium folds into soft
               here, so it takes the literal formula.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The unassigned nights on the medium level, plus the
square of those beyond 10 (on the sentinel's total, the scoped unit)::

    ba.solve(plan, constraints=[
        *[spec for spec in get_constraints() if spec.name != "unassigned_stays_cost"],
        UnassignedStaysCost(),
        UnassignedStaysCost(exponent=2, offset=10),
    ])

``ba.constraint_costs(plan.to_core(), picks)`` keys the second pick ``"unassigned_stays_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``BedConflictCost`` -> ``bed_conflict_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`ba.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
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

#: Default set — same order as `ba.list_constraints()`. The assembly lists unit
#: constraints first and global constraints after, so the global
#: `mixed_gender_room_cost` comes last (unlike the emplace order of C++
#: `defaultConstraints()`).
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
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
    """Return the cost function. Without arguments, all twelve default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([BedConflictCost(), DepartmentSpecialtyCost(weight=40)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `ba.constraint_costs(plan)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = ba.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [BedConflictCost(), UnassignedStaysCost(weight=3)])
        score(raw, [UnassignedStaysCost(), UnassignedStaysCost(exponent=2, offset=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine; rounding the total afterwards gives different values). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft): the domain's medium
    fold (``medium_fold`` on every entry, into soft at 10^9) is applied, so it
    equals ``(score.hard, score.medium * 10**9 + score.soft)`` of a plan scored by
    the same constraints.
    """
    return score_costs(costs, get_constraints(constraints))
