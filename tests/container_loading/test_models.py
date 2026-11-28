"""The pydantic contract: JSON in, a solved model out, and back into the engine."""

import json
from pathlib import Path

import pytest
from pydantic import ValidationError

import optimaru.container_loading as cl
from optimaru.container_loading.models import (
    ContainerLoadingProblemModel,
    ContainerLoadingRequest,
    ContainerModel,
    ItemModel,
    solve_request,
    with_initial_solution,
)

FIXTURES = Path(__file__).parent / "fixtures"


def van() -> dict:
    return json.loads((FIXTURES / "van_route.json").read_text())


def small() -> ContainerLoadingProblemModel:
    return ContainerLoadingProblemModel(
        containers=[
            {"id": "c1", "length": 10, "width": 10, "height": 10},
            {"id": "c2", "length": 10, "width": 10, "height": 10},
        ],
        items=[{"id": f"i{i}", "length": 5, "width": 5, "height": 5, "rotations": "fixed"} for i in range(9)],
    )


def test_the_field_names_are_the_contract():
    """The WMS backend sends these names: a rename here is a breaking change of the API."""
    assert list(ContainerLoadingRequest.model_fields)[-1] == "model_input"
    assert list(ContainerLoadingProblemModel.model_fields) == [
        "containers",
        "items",
        "min_support_ratio",
        "stacking_rules",
        "group_rules",
        "segregation_rules",
        "unloading_policy",
        "reach_length",
        "stop_zones",
        "rate_tables",
        "score_hard",
        "score_soft",
        "containers_used",
        "unplaced_items",
        "shipping_cost",
    ]
    assert list(ContainerModel.model_fields) == [
        "id",
        "length",
        "width",
        "height",
        "max_weight",
        "cost",
        "max_stack_height",
        "max_offset_length",
        "max_offset_width",
        "tags",
        "tare_weight",
        "axle_groups",
        "dim_divisor",
        "zone",
        "quantity",
        "initial_instances",
        "initial_items",
        "items",
        "unplaced_items",
        "loaded_weight",
        "loaded_volume",
        "fill_ratio",
        "used_length",
        "axle_loads",
        "unloading_violations",
        "billed_weight",
        "shipping_cost",
        "instances",
    ]
    assert list(ItemModel.model_fields) == [
        "id",
        "length",
        "width",
        "height",
        "weight",
        "rotations",
        "max_load_on_top",
        "unload_order",
        "group",
        "bottom_only",
        "max_stack_layers",
        "stack_group",
        "priority",
        "optional",
        "allowed_containers",
        "segregation_class",
        "manual_unload",
        "container",
        "sequence",
        "x",
        "y",
        "z",
        "placed_length",
        "placed_width",
        "placed_height",
    ]


def test_the_defaults():
    model = small()
    assert model.min_support_ratio == 0.8
    container, item = model.containers[0], ContainerLoadingProblemModel.model_validate(van()).items[1]
    assert (container.max_weight, container.cost, container.initial_items, container.items) == (None, 1.0, [], None)
    assert (item.rotations, item.max_load_on_top, item.weight) == ("all", None, 15000)
    assert ItemModel(id="a", length=1, width=1, height=1).weight == 0
    bare = ItemModel(id="a", length=1, width=1, height=1)
    assert (bare.bottom_only, bare.max_stack_layers, bare.stack_group) == (False, None, None)
    assert (bare.priority, bare.optional) == (1, False)
    assert (bare.allowed_containers, bare.segregation_class, container.tags) == ([], None, [])
    assert (container.max_stack_height, container.max_offset_length, container.max_offset_width) == (None, None, None)
    assert model.stacking_rules == [] and model.group_rules == [] and model.segregation_rules == []
    assert (item.container, item.sequence, item.x, item.placed_length) == (None, None, None, None)


def test_a_solve_fills_in_the_outputs_and_leaves_the_input_alone():
    model = small()
    before = model.model_dump()
    solved = cl.solve(model, time_limit_seconds=0.3, random_seed=1)
    assert model.model_dump() == before
    assert isinstance(solved, ContainerLoadingProblemModel) and solved is not model
    assert (solved.score_hard, solved.score_soft, solved.containers_used) == (0, -2.0, 2)
    assert solved.unplaced_items == []
    assert sorted(len(container.items) for container in solved.containers) == [1, 8]
    for container in solved.containers:
        assert container.unplaced_items == []
        assert container.loaded_volume == 125 * len(container.items)
        assert container.fill_ratio == pytest.approx(len(container.items) / 8)
        assert container.used_length == (10 if len(container.items) == 8 else 5)
        assert container.loaded_weight == 0
        for sequence, item_id in enumerate(container.items):
            item = next(item for item in solved.items if item.id == item_id)
            assert (item.container, item.sequence) == (container.id, sequence)
            assert (item.placed_length, item.placed_width, item.placed_height) == (5, 5, 5)
            assert {item.x, item.y, item.z} <= {0, 5}
    assert json.loads(solved.model_dump_json()) == solved.model_dump(mode="json")
    assert ContainerLoadingProblemModel.model_validate_json(solved.model_dump_json()) == solved


def test_an_item_without_a_place_has_no_position():
    model = ContainerLoadingProblemModel(
        containers=[{"id": "c1", "length": 10, "width": 10, "height": 10, "max_weight": 5}],
        items=[
            {"id": "big", "length": 11, "width": 5, "height": 5, "weight": 4},
            {"id": "ok", "length": 5, "width": 5, "height": 5, "weight": 3},
        ],
    )
    solved = cl.solve(model, time_limit_seconds=0.2)
    big = solved.items[0]
    assert (big.container, big.sequence, big.x, big.y, big.z) == (None, None, None, None, None)
    assert (big.placed_length, big.placed_width, big.placed_height) == (None, None, None)
    assert solved.unplaced_items == ["big"]
    container = solved.containers[0]
    assert (container.items, container.unplaced_items) == (["ok"], ["big"])
    # One item without a place, and the container's list weighs 7 against a limit of 5.
    assert (solved.score_hard, solved.score_soft, solved.containers_used) == (-3, -1.0, 1)
    assert container.loaded_weight == 3


def test_a_solved_model_scores_as_solved_and_solves_on():
    """to_core() loads what a solve filled in (items, and the unplaced ones after them), so a
    solved model is the same solution in the engine: same score, same positions."""
    model = ContainerLoadingProblemModel.model_validate(van())
    model.items.append(ItemModel(id="too-long", length=3500, width=100, height=100, weight=1000))
    solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
    assert solved.score_hard == -1 and solved.unplaced_items == ["too-long"]
    core = solved.to_core()
    score = cl.calculate_score(core)
    assert (score.hard, score.soft) == (solved.score_hard, solved.score_soft)
    again = ContainerLoadingProblemModel.from_core(core)
    assert again.model_dump() == solved.model_copy(deep=True).model_dump()
    config = cl.SolverConfig(stop={"time_limit_seconds": 0})
    resumed = cl.solve(solved, config=config)
    assert [(item.container, item.x, item.y, item.z) for item in resumed.items] == [
        (item.container, item.x, item.y, item.z) for item in solved.items
    ]


def test_a_round_trip_never_scores_worse_than_the_solve():
    """Everything placed: the same score exactly. With unplaced items, which are loaded back
    after the placed ones, never more of them (the hard score may still differ: an item placed
    now may break a limit or move a centre of gravity, as `loading_order()` says)."""
    from .test_reference_parity import random_problem

    for seed in range(20):
        core = random_problem(300 + seed)
        config = cl.SolverConfig(stop={"time_limit_seconds": 30, "step_limit": 300}, run={"random_seed": seed})
        solved = cl.solve(ContainerLoadingProblemModel.from_core(core), config=config)
        again = solved.to_core()
        back = cl.calculate_score(again)
        if not solved.unplaced_items:
            assert (back.hard, back.soft) == (solved.score_hard, solved.score_soft)
        assert len(again.unplaced_items()) <= len(solved.unplaced_items)


def test_initial_items_are_the_starting_point_and_stay_on_the_result():
    model = small()
    model.containers[1].initial_items = ["i8", "i7"]
    config = cl.SolverConfig(stop={"time_limit_seconds": 0})
    solved = cl.solve(model, config=config)
    assert solved.containers[1].items[:2] == ["i8", "i7"]
    assert solved.containers[1].initial_items == ["i8", "i7"]
    assert solved.containers[0].initial_items == []


def test_from_core_describes_an_unsolved_problem_too():
    core = cl.generate_demo_data(item_count=6, container_count=2)
    model = ContainerLoadingProblemModel.from_core(core)
    assert model.containers_used == 0 and len(model.unplaced_items) == 6
    assert all(container.items == [] for container in model.containers)
    assert (model.score_hard, model.score_soft) == (0, 0.0)
    assert model.items[0].rotations in ("all", "upright") and model.containers[0].max_weight == 600000
    assert model.to_core().loading() == [[], []]


def test_solve_request_is_solve_with_the_request_settings():
    request = ContainerLoadingRequest(
        model_input=small(), time_limit_seconds=30, random_seed=4, solver_parameters={"stop": {"step_limit": 200}}
    )
    solved = solve_request(request)
    assert (solved.score_hard, solved.score_soft) == (0, -2.0)
    data = {"model_input": small().model_dump(), "timelimit": 0.2, "num_workers": 2}
    assert solve_request(ContainerLoadingRequest.model_validate(data)).score_hard == 0


@pytest.mark.parametrize(
    ("change", "message"),
    [
        (lambda data: data["containers"].clear(), "at least 1 item"),
        (lambda data: data["containers"].append(dict(data["containers"][0])), "container ids must be unique"),
        (lambda data: data["items"].append(dict(data["items"][0])), "item ids must be unique"),
        (lambda data: data["items"][0].update(length=0), "greater than 0"),
        (lambda data: data["items"][0].update(height=1_000_001), "less than or equal to 1000000"),
        (lambda data: data["items"][0].update(weight=-1), "greater than or equal to 0"),
        (lambda data: data["items"][0].update(rotations="any"), "'all', 'upright' or 'fixed'"),
        (lambda data: data["items"][0].update(max_load_on_top=-5), "greater than or equal to 0"),
        (lambda data: data["items"][0].update(colour="red"), "Extra inputs are not permitted"),
        (lambda data: data["containers"][0].update(cost=-1), "greater than or equal to 0"),
        (lambda data: data["containers"][0].update(cost=float("inf")), "finite number"),
        (lambda data: data["containers"][0].update(max_weight=-1), "greater than or equal to 0"),
        (lambda data: data["containers"][0].update(max_weight=2**63), "less than or equal to 9223372036854775807"),
        (lambda data: data["items"][0].update(max_load_on_top=2**63), "less than or equal to 9223372036854775807"),
        (lambda data: data["containers"][0].update(initial_items=["nobody"]), "unknown item 'nobody'"),
        (
            lambda data: data["containers"][0].update(initial_items=["stop1-crate", "stop1-crate"]),
            "appears twice in the loading orders",
        ),
        (lambda data: data["containers"][0].update(items=["nobody"]), "unknown item 'nobody'"),
        (lambda data: data.update(min_support_ratio=0), "greater than 0"),
        (lambda data: data.update(min_support_ratio=1.2), "less than or equal to 1"),
        (lambda data: data.update(weights={"used_container_cost": 2}), "Extra inputs are not permitted"),
        (lambda data: data["items"][0].update(max_stack_layers=0), "greater than or equal to 1"),
        (lambda data: data["items"][0].update(stack_group=""), "at least 1 character"),
        (lambda data: data["containers"][0].update(max_stack_height=0), "greater than 0"),
        (lambda data: data["containers"][0].update(max_offset_length=1.5), "less than or equal to 1"),
        (lambda data: data["containers"][0].update(max_offset_width=-0.1), "greater than or equal to 0"),
        (lambda data: data.update(stacking_rules=[{"top": "", "bottom": "food"}]), "at least 1 character"),
        (lambda data: data.update(stacking_rules=[{"top": "a", "bottom": "b", "allowed": True}]), "Extra inputs"),
        (lambda data: data["items"][0].update(priority=0), "greater than or equal to 1"),
        (lambda data: data["items"][0].update(allowed_containers=["reefer"]), "no container's id or tag"),
        (
            lambda data: data["containers"][0].update(axle_groups=[{"id": "f", "position": 0, "max_load": 1}]),
            "two \\(front and rear\\) or none",
        ),
        (
            lambda data: data["containers"][0].update(
                axle_groups=[{"id": "f", "position": 0, "max_load": 1}, {"id": "r", "position": 0, "max_load": 1}]
            ),
            "must be apart",
        ),
        (lambda data: data["containers"][0].update(tare_weight=-1), "greater than or equal to 0"),
        (
            lambda data: data["containers"][0].update(
                axle_groups=[
                    {"id": "f", "position": 0, "max_load": 1, "empty_load": 1},
                    {"id": "r", "position": 5, "max_load": 1},
                ]
            ),
            "both axle groups an empty_load or neither",
        ),
        (
            lambda data: data["containers"][0].update(
                tare_weight=5,
                axle_groups=[
                    {"id": "f", "position": 0, "max_load": 1, "empty_load": 1},
                    {"id": "r", "position": 5, "max_load": 1, "empty_load": 1},
                ],
            ),
            "tare_weight or the empty loads",
        ),
        (lambda data: data["containers"][0].update(quantity=0), "greater than or equal to 1"),
        (lambda data: data["containers"][0].update(initial_instances=[["stop1-crate"]]), "for a quantity other than 1"),
        (
            lambda data: data["containers"][0].update(quantity=2, initial_items=["stop1-crate"]),
            "takes initial_instances",
        ),
        (
            lambda data: (
                data["containers"].append(dict(data["containers"][0], id="van-1#1"))
                or data["containers"][0].update(quantity=2)
            ),
            "must not look like the copies",
        ),
        (
            lambda data: data["containers"][0].update(quantity=2, initial_instances=[["stop1-crate"], [], []]),
            "more loading orders than its quantity",
        ),
        (lambda data: data.update(segregation_rules=[{"a": "x", "b": "y", "distance": 0}]), "greater than 0"),
        (lambda data: data.update(segregation_rules=[{"a": "", "b": "y"}]), "at least 1 character"),
        (lambda data: data["items"][0].update(segregation_class=""), "at least 1 character"),
        (lambda data: data["items"][0].update(priority=1_000_001), "less than or equal to 1000000"),
        (lambda data: data.update(group_rules=[{"id": "nobody", "all_or_none": True}]), "no item has this group"),
        (
            lambda data: data.update(group_rules=[{"id": "stop-1"}, {"id": "stop-1", "single_container": True}]),
            "group rule ids must be unique",
        ),
        (lambda data: data["containers"][0].update(zone="east"), "zone 'east' without rate tables"),
        (lambda data: data["containers"][0].update(dim_divisor=0), "greater than or equal to 1"),
        (
            lambda data: data.update(rate_tables=[{"zone": "east", "breaks": [{"max_weight": 1, "price": 1}]}]),
            "no zone, and no rate table without a zone",
        ),
        (
            lambda data: data.update(
                rate_tables=[{"breaks": [{"max_weight": 1, "price": 1}]}, {"breaks": [{"max_weight": 2, "price": 1}]}]
            ),
            "given twice",
        ),
        (
            lambda data: data.update(
                rate_tables=[{"breaks": [{"max_weight": 5, "price": 1}, {"max_weight": 5, "price": 2}]}]
            ),
            "strictly ascending",
        ),
        (lambda data: data.update(rate_tables=[{"breaks": []}]), "at least 1 item"),
        (lambda data: data.update(rate_tables=[{"breaks": [{"max_weight": 1, "price": -1}]}]), "greater than or equal"),
    ],
)
def test_a_bad_model_is_refused(change, message):
    data = van()
    change(data)
    with pytest.raises(ValidationError, match=message):
        ContainerLoadingProblemModel.model_validate(data)


def test_an_empty_group_is_refused() -> None:
    with pytest.raises(ValidationError):
        ItemModel(id="a", length=1, width=1, height=1, group="")


def test_the_stacking_inputs_go_through_to_the_engine_and_back():
    """Every new input reaches the engine (it decodes by them) and comes back on the result."""
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {"id": "c", "length": 8, "width": 4, "height": 10, "max_stack_height": 8, "max_offset_width": 0.5}
            ],
            "items": [
                {"id": "food", "length": 4, "width": 4, "height": 4, "rotations": "fixed", "stack_group": "food"},
                {"id": "chem", "length": 4, "width": 4, "height": 4, "rotations": "fixed", "stack_group": "chem"},
                {"id": "pallet", "length": 4, "width": 4, "height": 4, "rotations": "fixed", "bottom_only": True},
                {"id": "box", "length": 4, "width": 4, "height": 4, "rotations": "fixed", "max_stack_layers": 2},
            ],
            "stacking_rules": [{"top": "chem", "bottom": "food"}],
        }
    )
    core = model.to_core()
    assert core.stacking_rules == [("chem", "food")]
    assert (core.containers[0].max_stack_height, core.containers[0].max_offset_width) == (8, 0.5)
    assert (core.items[2].bottom_only, core.items[3].max_stack_layers, core.items[0].stack_group) == (True, 2, "food")
    solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
    assert solved.score_hard == 0 and solved.unplaced_items == []
    by_id = {item.id: item for item in solved.items}
    assert by_id["pallet"].z == 0
    assert all(item.z + item.placed_height <= 8 for item in solved.items)
    assert not (by_id["chem"].z == 4 and (by_id["chem"].x, by_id["chem"].y) == (by_id["food"].x, by_id["food"].y))
    assert solved.stacking_rules == model.stacking_rules
    assert ContainerLoadingProblemModel.from_core(solved.to_core()).containers[0].max_stack_height == 8


def test_priorities_optional_items_and_group_rules_go_through_to_the_engine_and_back():
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [{"id": "c", "length": 8, "width": 4, "height": 4}],
            "items": [
                {"id": "a", "length": 4, "width": 4, "height": 4, "priority": 3, "group": "g"},
                {"id": "b", "length": 4, "width": 4, "height": 4, "optional": True, "group": "g"},
            ],
            "group_rules": [{"id": "g", "all_or_none": True, "single_container": True}],
        }
    )
    core = model.to_core()
    assert core.group_rules == [("g", True, True)]
    assert (core.items[0].priority, core.items[1].optional) == (3, True)
    back = ContainerLoadingProblemModel.from_core(core)
    assert back.group_rules == model.group_rules
    assert (back.items[0].priority, back.items[1].optional) == (3, True)


def test_allowed_containers_and_segregation_go_through_to_the_engine_and_back():
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {"id": "dry", "length": 8, "width": 4, "height": 4},
                {"id": "cold", "length": 8, "width": 4, "height": 4, "tags": ["reefer"]},
            ],
            "items": [
                {"id": "milk", "length": 4, "width": 4, "height": 4, "allowed_containers": ["reefer"]},
                {"id": "bleach", "length": 4, "width": 4, "height": 4, "segregation_class": "chem"},
                {"id": "bread", "length": 4, "width": 4, "height": 4, "segregation_class": "food"},
            ],
            "segregation_rules": [{"a": "chem", "b": "food"}],
        }
    )
    core = model.to_core()
    assert core.segregation_rules == [("chem", "food", None)]
    assert (core.containers[1].tags, core.items[0].allowed_containers) == (["reefer"], ["reefer"])
    solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
    by_id = {item.id: item for item in solved.items}
    assert solved.score_hard == 0 and by_id["milk"].container == "cold"
    assert by_id["bleach"].container != by_id["bread"].container
    back = ContainerLoadingProblemModel.from_core(solved.to_core())
    assert back.segregation_rules == model.segregation_rules and back.containers[1].tags == ["reefer"]


def test_axle_groups_go_through_and_the_loads_come_back_by_stage():
    """A truck 10 long, axle groups at -2 and 8: 100 with its middle at 1 stays (70 front, 30 rear),
    50 with its middle at 9 leaves at stop 1 (-5 front, 55 rear)."""
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {
                    "id": "truck",
                    "length": 10,
                    "width": 2,
                    "height": 2,
                    "axle_groups": [
                        {"id": "front", "position": -2, "max_load": 1000},
                        {"id": "rear", "position": 8, "max_load": 1000},
                    ],
                    "initial_items": ["a", "spacer", "b"],
                }
            ],
            "items": [
                {"id": "a", "length": 2, "width": 2, "height": 2, "weight": 100, "rotations": "fixed"},
                {"id": "spacer", "length": 6, "width": 2, "height": 2, "rotations": "fixed"},
                {
                    "id": "b",
                    "length": 2,
                    "width": 2,
                    "height": 2,
                    "weight": 50,
                    "rotations": "fixed",
                    "unload_order": 1,
                },
            ],
        }
    )
    solved = cl.solve(model, config=cl.SolverConfig(stop={"time_limit_seconds": 0}))
    loads = solved.containers[0].axle_loads
    assert [stage.after_stop for stage in loads] == [None, 1]
    assert loads[0].loads == pytest.approx({"front": 65.0, "rear": 85.0})
    assert loads[1].loads == pytest.approx({"front": 70.0, "rear": 30.0})
    assert solved.containers[0].axle_groups == model.containers[0].axle_groups


def _cartons(quantity, **container):
    return ContainerLoadingProblemModel.model_validate(
        {
            "containers": [{"id": "box", "length": 8, "width": 4, "height": 4, "quantity": quantity, **container}],
            "items": [{"id": f"c{i}", "length": 4, "width": 4, "height": 4, "rotations": "fixed"} for i in range(5)],
        }
    )


def test_a_type_with_a_quantity_is_its_copies_and_reports_the_used_ones():
    """Five cubes, two to a box: three boxes of the type are used, reported as instances."""
    model = _cartons(4)
    assert [copy_id for _, copy_id, _ in model.copies()] == ["box#1", "box#2", "box#3", "box#4"]
    assert len(_cartons(10_000).copies()) == 5  # no more copies than items
    solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
    box = solved.containers[0]
    assert (solved.score_hard, solved.containers_used) == (0, 3)
    assert box.items is None and box.quantity == 4
    assert sorted(len(instance.items) for instance in box.instances) == [1, 2, 2]
    assert {item.container for item in solved.items} == {instance.id for instance in box.instances}
    # A solved model goes on from its instances, and with_initial_solution carries them over.
    assert [instance.id for instance in box.instances] == ["box#1", "box#2", "box#3"]
    again = cl.solve(solved, config=cl.SolverConfig(stop={"time_limit_seconds": 0}))
    assert [(i.id, i.items) for i in again.containers[0].instances] == [(i.id, i.items) for i in box.instances]
    assert [item.container for item in again.items] == [item.container for item in solved.items]
    seeded = with_initial_solution(model, solved)
    assert seeded.containers[0].initial_instances == [instance.items for instance in box.instances]
    assert cl.solve(seeded, config=cl.SolverConfig(stop={"time_limit_seconds": 0})).score_hard == 0


def test_too_few_copies_leave_items_out_and_as_many_as_needed_does_not():
    short = cl.solve(_cartons(2), time_limit_seconds=0.5, random_seed=0)
    assert short.score_hard == -1 and len(short.unplaced_items) == 1
    needed = _cartons(None)
    assert needed.needed_copies(needed.containers[0]) == 5  # 2 x 3 + 1 for five cubes, at most one per cube
    solved = cl.solve(needed, time_limit_seconds=0.5, random_seed=0)
    assert (solved.score_hard, solved.containers_used) == (0, 3)


def test_listing_copies_still_works_and_allowed_containers_name_a_type():
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {"id": "dry", "length": 8, "width": 4, "height": 4, "quantity": None},
                {"id": "cold-1", "length": 8, "width": 4, "height": 4, "tags": ["reefer"]},
            ],
            "items": [
                {"id": "milk", "length": 4, "width": 4, "height": 4, "allowed_containers": ["reefer"]},
                {"id": "flour", "length": 4, "width": 4, "height": 4, "allowed_containers": ["dry"]},
            ],
        }
    )
    solved = cl.solve(model, time_limit_seconds=0.5, random_seed=0)
    by_id = {item.id: item for item in solved.items}
    assert solved.score_hard == 0
    assert by_id["milk"].container == "cold-1" and by_id["flour"].container.startswith("dry#")


def test_a_warm_start_follows_a_change_of_quantity():
    """A solve with a quantity seeds a problem that lists the type once, and the other way round."""
    solved = cl.solve(_cartons(4), time_limit_seconds=0.5, random_seed=0)
    single = _cartons(1)
    seeded = with_initial_solution(single, solved)
    assert sorted(seeded.containers[0].initial_items) == sorted(item.id for item in solved.items if item.container)
    flat = cl.solve(single, time_limit_seconds=0.2, random_seed=0)
    as_type = with_initial_solution(_cartons(3), flat)
    assert as_type.containers[0].initial_instances == [flat.containers[0].items]
    with pytest.raises(ValueError, match="'instances' must be a list of objects"):
        with_initial_solution(_cartons(3), {"containers": [{"id": "box", "instances": ["c1"]}]})


def test_the_instances_carry_their_axle_loads():
    model = _cartons(
        3,
        axle_groups=[
            {"id": "front", "position": -2, "max_load": 1000},
            {"id": "rear", "position": 10, "max_load": 1000},
        ],
    )
    solved = cl.solve(model, time_limit_seconds=0.5, random_seed=0)
    box = solved.containers[0]
    assert box.axle_loads is None and box.instances
    assert all(instance.axle_loads and instance.axle_loads[0].after_stop is None for instance in box.instances)


def test_items_that_cannot_share_a_box_each_get_a_copy():
    """Ten fixed items of 5 x 3 x 3 in boxes of 8 x 4 x 4: one per box, though the volume needs four."""
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [{"id": "box", "length": 8, "width": 4, "height": 4, "quantity": None}],
            "items": [{"id": f"i{i}", "length": 5, "width": 3, "height": 3, "rotations": "fixed"} for i in range(10)],
        }
    )
    assert model.needed_copies(model.containers[0]) == 10
    solved = cl.solve(model, time_limit_seconds=0.5, random_seed=0)
    assert (solved.score_hard, solved.containers_used) == (0, 10)


def test_two_types_number_their_instances_apart():
    model = ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {"id": "small", "length": 4, "width": 4, "height": 4, "quantity": None, "cost": 1},
                {"id": "large", "length": 8, "width": 4, "height": 4, "quantity": 2, "cost": 1.5},
            ],
            "items": [{"id": f"c{i}", "length": 4, "width": 4, "height": 4, "rotations": "fixed"} for i in range(5)],
        }
    )
    solved = cl.solve(model, time_limit_seconds=1.0, random_seed=0)
    assert solved.score_hard == 0
    for container in solved.containers:
        assert [instance.id for instance in container.instances] == [
            f"{container.id}#{k + 1}" for k in range(len(container.instances))
        ]
    used = {instance.id for container in solved.containers for instance in container.instances}
    assert {item.container for item in solved.items} == used


def shipping_cartons() -> ContainerLoadingProblemModel:
    """Two carton types of up to two each, priced by billed weight in zone "east"."""
    return ContainerLoadingProblemModel.model_validate(
        {
            "containers": [
                {
                    "id": "small",
                    "length": 300,
                    "width": 200,
                    "height": 200,
                    "cost": 400,
                    "max_weight": 20_000,
                    "dim_divisor": 6000,
                    "zone": "east",
                    "tare_weight": 200,
                    "quantity": 2,
                },
                {
                    "id": "large",
                    "length": 600,
                    "width": 400,
                    "height": 400,
                    "cost": 100,
                    "max_weight": 20_000,
                    "dim_divisor": 6000,
                    "zone": "east",
                    "tare_weight": 500,
                    "quantity": 2,
                },
            ],
            "items": [{"id": "book", "length": 250, "width": 180, "height": 100, "weight": 1_800}],
            "rate_tables": [
                {
                    "zone": "east",
                    "breaks": [
                        {"max_weight": 2_000, "price": 3_000},
                        {"max_weight": 5_000, "price": 4_000},
                        {"max_weight": 20_000, "price": 9_000},
                    ],
                }
            ],
        }
    )


def test_the_shipping_terms_go_through_and_each_carton_reports_what_it_bills():
    """The book bills 2,000 in a small carton (1,800 + a tare of 200; its dimensional weight is
    2,000) and 16,000 in a large one (its dimensional weight): with shipping_cost picked the small
    carton wins (400 + 3,000 against 100 + 9,000), without it the large one (100 against 400)."""
    from optimaru.container_loading.constraints import ShippingCost, get_constraints

    picks = [ShippingCost(weight=1) if spec.name == "shipping_cost" else spec for spec in get_constraints()]
    model = shipping_cartons()
    solved = cl.solve(
        model, config=cl.SolverConfig(stop={"step_limit": 2000}, run={"random_seed": 1}), constraints=picks
    )
    (small,) = solved.containers[0].instances
    assert solved.containers[1].instances == []
    assert (small.id, small.items, small.billed_weight, small.shipping_cost) == ("small#1", ["book"], 2_000, 3_000.0)
    assert (solved.shipping_cost, solved.score_soft) == (3_000.0, -3_400.0)
    instances = [instance for container in solved.containers for instance in container.instances]
    assert solved.shipping_cost == sum(instance.shipping_cost for instance in instances)
    assert solved.containers[0].billed_weight is None and solved.containers[0].shipping_cost is None
    assert solved.rate_tables == model.rate_tables and solved.containers[1].dim_divisor == 6000
    assert solved.containers[1].zone == "east"

    plain = cl.solve(model, config=cl.SolverConfig(stop={"step_limit": 2000}, run={"random_seed": 1}))
    (large,) = plain.containers[1].instances
    assert (large.billed_weight, large.shipping_cost, plain.shipping_cost, plain.score_soft) == (
        16_000,
        9_000.0,
        9_000.0,
        -100.0,
    )

    again = with_initial_solution(model, solved)
    assert again.rate_tables == model.rate_tables and again.containers[0].initial_instances == [["book"]]
    assert again.containers[0].dim_divisor == 6000 and again.containers[0].zone == "east"


def test_a_billed_weight_above_the_top_break_is_refused():
    """The engine refuses a carton that could bill more than its table covers: its dimensional
    weight, or the weight of the items it may hold (at most its max_weight) plus its tare."""
    model = shipping_cartons()
    model.items[0].weight = 19_700
    model.containers[1].max_weight = 19_600
    with pytest.raises(ValueError, match="'large#1': it can bill 20100.*max_weight of at most 19500"):
        cl.solve(model, time_limit_seconds=0)
    model = shipping_cartons()
    model.containers[1].dim_divisor = 4000  # 96,000,000 / 4,000 = 24,000
    with pytest.raises(ValueError, match="'large#1': its dimensional weight 24000 is above the top break"):
        cl.solve(model, time_limit_seconds=0)
