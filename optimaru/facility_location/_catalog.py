"""Every constraint of `optimaru.facility_location`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.distance_from_facility_cost import DistanceFromFacilityCost
from ._constraints.facility_capacity_cost import FacilityCapacityCost
from ._constraints.facility_setup_cost import FacilitySetupCost
from ._constraints.facility_utilization_balance_cost import FacilityUtilizationBalanceCost
from ._constraints.max_open_facilities_cost import MaxOpenFacilitiesCost
from ._constraints.max_service_distance_cost import MaxServiceDistanceCost
from ._constraints.min_open_facilities_cost import MinOpenFacilitiesCost
from ._constraints.required_facility_cost import RequiredFacilityCost

__all__ = [
    "DisruptionCost",
    "DistanceFromFacilityCost",
    "FacilityCapacityCost",
    "FacilitySetupCost",
    "FacilityUtilizationBalanceCost",
    "MaxOpenFacilitiesCost",
    "MaxServiceDistanceCost",
    "MinOpenFacilitiesCost",
    "RequiredFacilityCost",
    "disruption_cost",
    "distance_from_facility_cost",
    "facility_capacity_cost",
    "facility_setup_cost",
    "facility_utilization_balance_cost",
    "max_open_facilities_cost",
    "max_service_distance_cost",
    "min_open_facilities_cost",
    "required_facility_cost",
]

disruption_cost = DisruptionCost()
distance_from_facility_cost = DistanceFromFacilityCost()
facility_capacity_cost = FacilityCapacityCost()
facility_setup_cost = FacilitySetupCost()
facility_utilization_balance_cost = FacilityUtilizationBalanceCost()
max_open_facilities_cost = MaxOpenFacilitiesCost()
max_service_distance_cost = MaxServiceDistanceCost()
min_open_facilities_cost = MinOpenFacilitiesCost()
required_facility_cost = RequiredFacilityCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
