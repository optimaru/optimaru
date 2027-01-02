"""Every constraint of `optimaru.box_sizing`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.allowed_box_cost import AllowedBoxCost
from ._constraints.board_area_cost import BoardAreaCost
from ._constraints.box_cost import BoxCost
from ._constraints.box_type_cost import BoxTypeCost
from ._constraints.box_type_limit_cost import BoxTypeLimitCost
from ._constraints.box_weight_cost import BoxWeightCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.min_box_fill_cost import MinBoxFillCost
from ._constraints.parcel_clearance_cost import ParcelClearanceCost
from ._constraints.parcel_fit_cost import ParcelFitCost
from ._constraints.shipping_cost import ShippingCost
from ._constraints.void_volume_cost import VoidVolumeCost

__all__ = [
    "AllowedBoxCost",
    "BoardAreaCost",
    "BoxCost",
    "BoxTypeCost",
    "BoxTypeLimitCost",
    "BoxWeightCost",
    "DisruptionCost",
    "MinBoxFillCost",
    "ParcelClearanceCost",
    "ParcelFitCost",
    "ShippingCost",
    "VoidVolumeCost",
    "allowed_box_cost",
    "board_area_cost",
    "box_cost",
    "box_type_cost",
    "box_type_limit_cost",
    "box_weight_cost",
    "disruption_cost",
    "min_box_fill_cost",
    "parcel_clearance_cost",
    "parcel_fit_cost",
    "shipping_cost",
    "void_volume_cost",
]

allowed_box_cost = AllowedBoxCost()
board_area_cost = BoardAreaCost()
box_cost = BoxCost()
box_type_cost = BoxTypeCost()
box_type_limit_cost = BoxTypeLimitCost()
box_weight_cost = BoxWeightCost()
disruption_cost = DisruptionCost()
min_box_fill_cost = MinBoxFillCost()
parcel_clearance_cost = ParcelClearanceCost()
parcel_fit_cost = ParcelFitCost()
shipping_cost = ShippingCost()
void_volume_cost = VoidVolumeCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
