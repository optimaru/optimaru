"""Every constraint of `optimaru.bed_allocation`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.bed_conflict_cost import BedConflictCost
from ._constraints.department_max_age_cost import DepartmentMaxAgeCost
from ._constraints.department_min_age_cost import DepartmentMinAgeCost
from ._constraints.department_specialty_cost import DepartmentSpecialtyCost
from ._constraints.department_specialty_priority_cost import DepartmentSpecialtyPriorityCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.female_in_male_room_cost import FemaleInMaleRoomCost
from ._constraints.male_in_female_room_cost import MaleInFemaleRoomCost
from ._constraints.mixed_gender_room_cost import MixedGenderRoomCost
from ._constraints.preferred_max_room_capacity_cost import PreferredMaxRoomCapacityCost
from ._constraints.preferred_patient_equipment_cost import PreferredPatientEquipmentCost
from ._constraints.required_patient_equipment_cost import RequiredPatientEquipmentCost
from ._constraints.unassigned_stays_cost import UnassignedStaysCost

__all__ = [
    "BedConflictCost",
    "DepartmentMaxAgeCost",
    "DepartmentMinAgeCost",
    "DepartmentSpecialtyCost",
    "DepartmentSpecialtyPriorityCost",
    "DisruptionCost",
    "FemaleInMaleRoomCost",
    "MaleInFemaleRoomCost",
    "MixedGenderRoomCost",
    "PreferredMaxRoomCapacityCost",
    "PreferredPatientEquipmentCost",
    "RequiredPatientEquipmentCost",
    "UnassignedStaysCost",
    "bed_conflict_cost",
    "department_max_age_cost",
    "department_min_age_cost",
    "department_specialty_cost",
    "department_specialty_priority_cost",
    "disruption_cost",
    "female_in_male_room_cost",
    "male_in_female_room_cost",
    "mixed_gender_room_cost",
    "preferred_max_room_capacity_cost",
    "preferred_patient_equipment_cost",
    "required_patient_equipment_cost",
    "unassigned_stays_cost",
]

bed_conflict_cost = BedConflictCost()
department_max_age_cost = DepartmentMaxAgeCost()
department_min_age_cost = DepartmentMinAgeCost()
department_specialty_cost = DepartmentSpecialtyCost()
department_specialty_priority_cost = DepartmentSpecialtyPriorityCost()
disruption_cost = DisruptionCost()
female_in_male_room_cost = FemaleInMaleRoomCost()
male_in_female_room_cost = MaleInFemaleRoomCost()
mixed_gender_room_cost = MixedGenderRoomCost()
preferred_max_room_capacity_cost = PreferredMaxRoomCapacityCost()
preferred_patient_equipment_cost = PreferredPatientEquipmentCost()
required_patient_equipment_cost = RequiredPatientEquipmentCost()
unassigned_stays_cost = UnassignedStaysCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
