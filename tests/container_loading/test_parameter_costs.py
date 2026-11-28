"""A parameter that acts only through a cost needs that cost in the selection."""

import pytest

import optimaru.container_loading as cl
from optimaru.container_loading.constraints import (
    AxleLoadCost,
    BalanceLimitCost,
    ContainerWeightCost,
    GroupSplitCost,
    IncompleteGroupCost,
    OptionalItemCost,
    SegregationCost,
    ShippingCost,
    SingleContainerCost,
    StackingLoadCost,
    StackingRuleCost,
    StopZoneCost,
    UnloadingOrderCost,
    get_constraints,
)
from optimaru.container_loading.models import ContainerLoadingProblemModel, parameter_uses

from .._picks import replace_default, without


def problem(**fields) -> ContainerLoadingProblemModel:
    data = {
        "containers": [
            {"id": "c", "length": 10, "width": 10, "height": 10, "max_weight": 50},
            {
                "id": "d",
                "length": 10,
                "width": 10,
                "height": 10,
                "max_offset_length": 0.5,
                "max_offset_width": 0.5,
                "tare_weight": 100,
                "axle_groups": [
                    {"id": "f", "position": -2, "max_load": 500},
                    {"id": "r", "position": 8, "max_load": 500},
                ],
            },
        ],
        "items": [
            {"id": "a", "length": 5, "width": 5, "height": 5, "max_load_on_top": 3},
            {"id": "b", "length": 5, "width": 5, "height": 5, "unload_order": 1, "manual_unload": True},
            {"id": "c", "length": 5, "width": 5, "height": 5, "group": "order"},
            {"id": "d", "length": 5, "width": 5, "height": 5, "max_stack_layers": 2, "stack_group": "food"},
            {"id": "e", "length": 5, "width": 5, "height": 5, "priority": 4, "group": "set", "optional": True},
            {"id": "f", "length": 5, "width": 5, "height": 5, "segregation_class": "chem"},
        ],
        "stacking_rules": [{"top": "food", "bottom": "food"}],
        "group_rules": [{"id": "set", "all_or_none": True, "single_container": True}],
        "segregation_rules": [{"a": "chem", "b": "chem"}],
        "unloading_policy": "reach",
        "reach_length": 3,
        "stop_zones": [{"unload_order": 1, "length": 5}],
    } | fields
    return ContainerLoadingProblemModel.model_validate(data)


CHECKED = [
    ("max_weight", "container_weight_cost", ContainerWeightCost),
    ("max_load_on_top", "stacking_load_cost", StackingLoadCost),
    ("unload_order", "unloading_order_cost", UnloadingOrderCost),
    ("group", "group_split_cost", GroupSplitCost),
    ("max_offset_length", "balance_limit_cost", BalanceLimitCost),
    ("max_offset_width", "balance_limit_cost", BalanceLimitCost),
    ("max_stack_layers", "stacking_rule_cost", StackingRuleCost),
    ("stack_group", "stacking_rule_cost", StackingRuleCost),
    ("stacking_rules", "stacking_rule_cost", StackingRuleCost),
    ("all_or_none", "incomplete_group_cost", IncompleteGroupCost),
    ("single_container", "single_container_cost", SingleContainerCost),
    ("optional", "optional_item_cost", OptionalItemCost),
    ("segregation_class", "segregation_cost", SegregationCost),
    ("segregation_rules", "segregation_cost", SegregationCost),
    ("axle_groups", "axle_load_cost", AxleLoadCost),
    ("tare_weight", "axle_load_cost", AxleLoadCost),
    ("manual_unload", "unloading_order_cost", UnloadingOrderCost),
    ("unloading_policy", "unloading_order_cost", UnloadingOrderCost),
    ("stop_zones", "stop_zone_cost", StopZoneCost),
]


def test_the_default_selection_accepts_every_parameter():
    uses = parameter_uses(problem())
    assert {(use.field, use.costs) for use in uses} == {(field, (cost,)) for field, cost, _ in CHECKED} | {
        ("group", ("group_split_cost",)),
        ("priority", ("unplaced_item_cost", "optional_item_cost")),
    }
    assert {use.where for use in uses} == {
        "container c",
        "container d",
        "item a",
        "item b",
        "item c",
        "item d",
        "item e",
        "item f",
        "the problem",
        "group rule set",
    }
    cl.solve(problem(), time_limit_seconds=0)


@pytest.mark.parametrize("field, cost, spec", CHECKED)
def test_a_selection_without_the_cost_is_refused(field, cost, spec):
    with pytest.raises(ValueError, match=f"sets {field}, but the constraints leave out {cost}"):
        cl.solve(problem(), time_limit_seconds=0, constraints=without(get_constraints(), cost))


@pytest.mark.parametrize("field, cost, spec", CHECKED)
def test_the_cost_at_weight_zero_counts(field, cost, spec):
    cl.solve(problem(), time_limit_seconds=0, constraints=replace_default(get_constraints(), cost, spec(weight=0)))


def test_without_the_parameters_no_cost_is_needed():
    bare = problem(
        containers=[{"id": "c", "length": 10, "width": 10, "height": 10, "cost": 4.0, "max_stack_height": 9}],
        items=[
            {"id": "a", "length": 5, "width": 5, "height": 5, "weight": 7, "rotations": "upright", "bottom_only": True}
        ],
        stacking_rules=[],
        group_rules=[],
        segregation_rules=[],
        unloading_policy="strict",
        reach_length=None,
        stop_zones=[],
    )
    assert parameter_uses(bare) == []
    picks = get_constraints()
    for cost in {cost for _, cost, _ in CHECKED}:
        picks = without(picks, cost)
    solved = cl.solve(bare, time_limit_seconds=0, constraints=picks)
    assert (solved.score_hard, solved.score_soft) == (0, -4.0)


def test_a_compiled_problem_is_solved_as_it_is():
    """The check is the model's: an engine object carries no record of what was set on purpose."""
    core = problem().to_core()
    cl.solve(core, time_limit_seconds=0, constraints=without(get_constraints(), "group_split_cost"))


def test_a_priority_needs_one_of_the_costs_that_count_left_out_items():
    items = [{"id": "a", "length": 5, "width": 5, "height": 5, "priority": 4}]
    model = problem(
        containers=[{"id": "c", "length": 10, "width": 10, "height": 10}],
        items=items,
        stacking_rules=[],
        group_rules=[],
        segregation_rules=[],
    )
    picks = without(get_constraints(), "unplaced_item_cost")
    cl.solve(model, time_limit_seconds=0, constraints=picks)  # optional_item_cost is still in
    with pytest.raises(ValueError, match="sets priority, but the constraints leave out unplaced_item_cost"):
        cl.solve(model, time_limit_seconds=0, constraints=without(picks, "optional_item_cost"))


def shipped(**container) -> ContainerLoadingProblemModel:
    """A carton with shipping terms: rate tables, a dim_divisor, a zone and a tare."""
    return ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {"id": "box", "length": 10, "width": 10, "height": 10, "dim_divisor": 100, "zone": "east"} | container
            ],
            "items": [{"id": "a", "length": 5, "width": 5, "height": 5, "weight": 3}],
            "rate_tables": [{"zone": "east", "breaks": [{"max_weight": 50, "price": 4.0}]}],
        }
    )


@pytest.mark.parametrize("field", ["rate_tables", "dim_divisor", "zone"])
def test_the_shipping_terms_need_shipping_cost(field):
    model = shipped(tare_weight=2)
    assert {use.field: use.costs for use in parameter_uses(model)} == {
        "rate_tables": ("shipping_cost",),
        "dim_divisor": ("shipping_cost",),
        "zone": ("shipping_cost",),
        "tare_weight": ("shipping_cost",),
    }
    with pytest.raises(ValueError, match=f"sets {field}, but the constraints leave out shipping_cost"):
        cl.solve(model, time_limit_seconds=0, constraints=without(get_constraints(), "shipping_cost"))
    solved = cl.solve(
        model,
        time_limit_seconds=0,
        constraints=replace_default(get_constraints(), "shipping_cost", ShippingCost(weight=0)),
    )
    assert (solved.shipping_cost, solved.containers[0].billed_weight) == (4.0, 10)


def test_a_tare_with_axles_and_rate_tables_needs_either_cost():
    model = shipped(
        tare_weight=2,
        axle_groups=[{"id": "f", "position": 0, "max_load": 500}, {"id": "r", "position": 10, "max_load": 500}],
    )
    tare = next(use for use in parameter_uses(model) if use.field == "tare_weight")
    assert tare.costs == ("axle_load_cost", "shipping_cost")
