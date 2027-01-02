"""Every constraint of `optimaru.knapsack`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.forbidden_items_cost import ForbiddenItemsCost
from ._constraints.item_dependency_cost import ItemDependencyCost
from ._constraints.knapsack_capacity_cost import KnapsackCapacityCost
from ._constraints.mandatory_items_cost import MandatoryItemsCost
from ._constraints.resource_capacity_cost import ResourceCapacityCost
from ._constraints.selected_value_cost import SelectedValueCost
from ._constraints.selection_group_bounds_cost import SelectionGroupBoundsCost

__all__ = [
    "DisruptionCost",
    "ForbiddenItemsCost",
    "ItemDependencyCost",
    "KnapsackCapacityCost",
    "MandatoryItemsCost",
    "ResourceCapacityCost",
    "SelectedValueCost",
    "SelectionGroupBoundsCost",
    "disruption_cost",
    "forbidden_items_cost",
    "item_dependency_cost",
    "knapsack_capacity_cost",
    "mandatory_items_cost",
    "resource_capacity_cost",
    "selected_value_cost",
    "selection_group_bounds_cost",
]

disruption_cost = DisruptionCost()
forbidden_items_cost = ForbiddenItemsCost()
item_dependency_cost = ItemDependencyCost()
knapsack_capacity_cost = KnapsackCapacityCost()
mandatory_items_cost = MandatoryItemsCost()
resource_capacity_cost = ResourceCapacityCost()
selected_value_cost = SelectedValueCost()
selection_group_bounds_cost = SelectionGroupBoundsCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
