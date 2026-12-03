"""Pydantic JSON contract for the container-loading domain.

The problem as JSON, mirroring `_core`'s Container / Item / ContainerLoadingProblem::

    from optimaru.container_loading.models import ContainerLoadingProblemModel

    model = ContainerLoadingProblemModel.model_validate(data)    # JSON -> pydantic
    solved = cl.solve(model, time_limit_seconds=5.0)             # a new, solved model
    for item in solved.items:
        print(item.id, item.container, item.x, item.y, item.z)

Lengths and weights are whole numbers in the caller's unit (the guide's examples use mm
and g). Coordinates: ``x`` runs along the container's ``length`` (0 = the closed end, the
door is at ``x = length``), ``y`` along its ``width``, ``z`` up. An item's ``x, y, z`` is
its corner nearest the origin, ``placed_length, placed_width, placed_height`` its size
along x, y and z after rotation.

The problem carries no constraint weights (``extra="forbid"``): weights come only from
constraint selections, and the defaults are the C++ components'
(``container_loading.constraint_info()``).
"""

from __future__ import annotations

import itertools
from typing import Annotated, Literal

from pydantic import BaseModel, Field, model_validator

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "AxleGroupModel",
    "AxleLoadModel",
    "ContainerInstanceModel",
    "ContainerLoadingProblemModel",
    "ContainerLoadingRequest",
    "ContainerModel",
    "GroupRuleModel",
    "ItemModel",
    "RateBreakModel",
    "RateTableModel",
    "SegregationRuleModel",
    "StackingRuleModel",
    "StopZoneModel",
    "UnloadingViolationModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]

#: The largest length and the largest weight the engine takes (`_core` refuses more).
MAX_LENGTH = 1_000_000
MAX_WEIGHT = 1_000_000_000
#: The largest axle load, tare or empty load (`_core` refuses more).
MAX_AXLE_LOAD = 10**15
#: How far an axle group may be from the closed end, either way.
MAX_AXLE_POSITION = 10 * MAX_LENGTH
#: The most copies a container type with a `quantity` may have.
MAX_QUANTITY = 10_000
#: The largest item priority.
MAX_PRIORITY = 1_000_000
#: The largest weight limit (`max_weight`, `max_load_on_top`): what a 64-bit integer holds.
MAX_LIMIT = 2**63 - 1
#: The largest weight break of a rate table and the largest dim_divisor (`_core` refuses more).
MAX_BREAK = 2**62

_ROTATIONS = {"all": _core.Rotation.ALL, "upright": _core.Rotation.UPRIGHT, "fixed": _core.Rotation.FIXED}
_ROTATION_NAMES = {value: name for name, value in _ROTATIONS.items()}


class ItemModel(StrictModel):
    """One box. The fields from `container` on are outputs: a solve fills them in."""

    id: str = Field(min_length=1, description="Unique item identifier.")
    length: int = Field(gt=0, le=MAX_LENGTH, description="Size along x as given, before any rotation.")
    width: int = Field(gt=0, le=MAX_LENGTH, description="Size along y as given.")
    height: int = Field(gt=0, le=MAX_LENGTH, description="Size along z (up) as given.")
    weight: int = Field(default=0, ge=0, le=MAX_WEIGHT, description="Weight, in the caller's unit.")
    rotations: Literal["all", "upright", "fixed"] = Field(
        default="all",
        description=(
            "Which orientations are allowed: all = the six axis-parallel ones; upright = the height "
            "stays vertical (as given, or turned by 90 degrees); fixed = as given."
        ),
    )
    max_load_on_top: int | None = Field(
        default=None, ge=0, le=MAX_LIMIT, description="Weight this item can carry; 0 = nothing on top. None = no limit."
    )
    unload_order: int | None = Field(
        default=None,
        ge=-(10**9),
        le=10**9,
        description="Lower leaves first (a route's stop number). None = no order.",
    )
    group: str | None = Field(
        default=None, min_length=1, description="Items of one group belong in one container (the items of an order)."
    )
    bottom_only: bool = Field(
        default=False, description="Only on the floor (z = 0); other items may still stand on it."
    )
    max_stack_layers: int | None = Field(
        default=None,
        ge=1,
        le=10**9,
        description=(
            "At most this many items in a column through this item, itself included: the items under "
            "it down to the floor and the tallest chain on top of it. None = no limit."
        ),
    )
    stack_group: str | None = Field(
        default=None, min_length=1, description="The group the problem's stacking_rules name."
    )
    priority: int = Field(
        default=1,
        ge=1,
        le=MAX_PRIORITY,
        description="What leaving it out costs: an unplaced item counts its priority (1 = count items).",
    )
    optional: bool = Field(
        default=False,
        description=(
            "Loaded where there is room: left out, it costs optional_item_cost (soft) instead of "
            "unplaced_item_cost, and its weight does not count against max_weight."
        ),
    )
    allowed_containers: list[Annotated[str, Field(min_length=1)]] = Field(
        default_factory=list,
        description="The containers it may go in, by id or by one of their tags; [] = any.",
    )
    segregation_class: str | None = Field(
        default=None, min_length=1, description="The class the problem's segregation_rules name."
    )
    manual_unload: bool = Field(
        default=False,
        description=(
            "Light enough to be lifted off by hand: on top of an item that leaves earlier it is not "
            "counted in that item's way (unloading_order_cost)."
        ),
    )

    container: str | None = Field(
        default=None, description="Output: id of the container it stands in; None = not placed."
    )
    sequence: int | None = Field(
        default=None, ge=0, description="Output: 0-based place in its container's loading order."
    )
    x: int | None = Field(default=None, ge=0, description="Output: distance of its near corner from the closed end.")
    y: int | None = Field(default=None, ge=0, description="Output: position of its near corner across the width.")
    z: int | None = Field(default=None, ge=0, description="Output: height of its base above the floor.")
    placed_length: int | None = Field(default=None, gt=0, description="Output: size along x after rotation.")
    placed_width: int | None = Field(default=None, gt=0, description="Output: size along y after rotation.")
    placed_height: int | None = Field(default=None, gt=0, description="Output: size along z after rotation.")


class AxleGroupModel(StrictModel):
    """One axle group of the vehicle a container is the cargo space of."""

    id: str = Field(min_length=1, description='Unique among the container\'s axle groups ("front", "rear").')
    position: int = Field(
        ge=-MAX_AXLE_POSITION,
        le=MAX_AXLE_POSITION,
        description="Where it is along x, from the closed end (negative = ahead of it: a cab's or a kingpin's).",
    )
    max_load: int = Field(ge=0, le=MAX_AXLE_LOAD, description="What it may carry, in the weight unit.")
    empty_load: int | None = Field(
        default=None,
        ge=0,
        le=MAX_AXLE_LOAD,
        description="What it carries with the vehicle empty: on both groups or neither, and then no tare_weight.",
    )


class AxleLoadModel(StrictModel):
    """Output: the axle loads of a container at one stage of its route."""

    after_stop: int | None = Field(description="None = at departure; else after this stop's items are off.")
    loads: dict[str, float] = Field(description="The load on each axle group, by its id.")


class UnloadingViolationModel(StrictModel):
    """One unloading pair left: `item` (it leaves later) stands in the way of `blocks`."""

    item: str = Field(min_length=1, description="The item in the way.")
    blocks: str = Field(min_length=1, description="The item it blocks, which leaves earlier.")
    kind: Literal["door", "top"] = Field(description="door = between `blocks` and the door; top = on top of `blocks`.")


class ContainerInstanceModel(StrictModel):
    """Output: one used container of a type listed with a `quantity` other than 1."""

    id: str = Field(description='The type\'s id and its number: "truck-5t#2".')
    items: list[str] = Field(description="The placed items, in loading order.")
    unplaced_items: list[str] = Field(description="Items given to it that found no place in it.")
    loaded_weight: int = Field(ge=0, description="Weight of the placed items.")
    loaded_volume: int = Field(ge=0, description="Volume of the placed items.")
    fill_ratio: float = Field(ge=0, description="loaded_volume / the container's volume.")
    used_length: int = Field(ge=0, description="Largest x + placed_length of a placed item.")
    axle_loads: list[AxleLoadModel] | None = Field(default=None, description="With axle groups: the loads by stage.")
    unloading_violations: list[UnloadingViolationModel] | None = Field(
        default=None, description="The unloading pairs left in it (see ContainerModel)."
    )
    billed_weight: int | None = Field(default=None, ge=0, description="What it bills (see ContainerModel).")
    shipping_cost: float | None = Field(default=None, ge=0, description="What it costs to ship (see ContainerModel).")


class RateBreakModel(StrictModel):
    """One weight break of a rate table: a container billed at most `max_weight` costs `price` to ship."""

    max_weight: int = Field(ge=0, le=MAX_BREAK, description="The heaviest billed weight at this price.")
    price: float = Field(ge=0, allow_inf_nan=False, description="What one container costs to ship.")


class RateTableModel(StrictModel):
    """What one used container costs to ship, by its billed weight: the price of the first break
    whose `max_weight` is at least the billed weight."""

    zone: str | None = Field(
        default=None,
        min_length=1,
        description="The containers it prices (`ContainerModel.zone`); None = those without one.",
    )
    breaks: list[RateBreakModel] = Field(
        min_length=1, description="The weight breaks, `max_weight` strictly ascending."
    )


class ContainerModel(StrictModel):
    """One physical space: a pallet, a rack bay, a cargo space, one carton.

    The fields from `items` on are outputs: a solve fills them in."""

    id: str = Field(min_length=1, description="Unique container identifier.")
    length: int = Field(gt=0, le=MAX_LENGTH, description="Inner size along x: from the closed end to the door.")
    width: int = Field(gt=0, le=MAX_LENGTH, description="Inner size along y.")
    height: int = Field(gt=0, le=MAX_LENGTH, description="Inner size along z (up).")
    max_weight: int | None = Field(default=None, ge=0, le=MAX_LIMIT, description="Weight it may hold. None = no limit.")
    cost: float = Field(
        default=1.0, ge=0, allow_inf_nan=False, description="What using this container costs (1 = count containers)."
    )
    max_stack_height: int | None = Field(
        default=None,
        gt=0,
        le=MAX_LENGTH,
        description="How high the load may reach, below `height` (a hand's height). None = up to `height`.",
    )
    max_offset_length: float | None = Field(
        default=None,
        ge=0,
        le=1,
        description=(
            "How far the placed load's centre of gravity may lie from the centre along x, as a share "
            "of half the length. None = no limit."
        ),
    )
    max_offset_width: float | None = Field(
        default=None,
        ge=0,
        le=1,
        description=(
            "How far the placed load's centre of gravity may lie from the centre along y, as a share "
            "of half the width. None = no limit."
        ),
    )
    tags: list[Annotated[str, Field(min_length=1)]] = Field(
        default_factory=list,
        description="Names an item's allowed_containers may use besides the id; not a container's id.",
    )
    tare_weight: int | None = Field(
        default=None,
        ge=0,
        le=MAX_AXLE_LOAD,
        description="The vehicle's empty weight, taken at the middle of the cargo space (not with empty_load).",
    )
    axle_groups: list[AxleGroupModel] = Field(
        default_factory=list,
        description="Two axle groups (front first, then rear) or none; their loads are axle_load_cost's.",
    )
    dim_divisor: int | None = Field(
        default=None,
        ge=1,
        le=MAX_BREAK,
        description=(
            "Dimensional-weight divisor: in use, it bills at least ceil(length x width x height / "
            "dim_divisor) (5000 in mm and g is 1 kg per 5 litres); None = its weight alone (shipping_cost)."
        ),
    )
    zone: str | None = Field(
        default=None,
        min_length=1,
        description="Which rate table prices it (`RateTableModel.zone`); None = the table without a zone.",
    )
    quantity: int | None = Field(
        default=1,
        ge=1,
        le=MAX_QUANTITY,
        description=(
            "How many containers of this type there are: 1 = this one; n = up to n alike; None = as "
            "many as needed, by a rule of thumb (needed_copies). Other than 1, the solve reports the used "
            "ones in `instances`."
        ),
    )
    initial_instances: list[list[str]] = Field(
        default_factory=list,
        description="Warm start for a type with a quantity other than 1: one loading order per container.",
    )
    initial_items: list[str] = Field(
        default_factory=list,
        description=(
            "Warm start: item ids in the loading order to start from. The solve keeps them as its "
            "starting point and constructs only the items no container lists."
        ),
    )

    items: list[str] | None = Field(default=None, description="Output: the placed items, in loading order.")
    unplaced_items: list[str] | None = Field(
        default=None,
        description=(
            "Output: items the solve gave to this container that found no place in it. They count "
            "in the hard score (their weight too, against max_weight), and a solved model loads "
            "them back after `items`."
        ),
    )
    loaded_weight: int | None = Field(
        default=None,
        ge=0,
        description="Output: weight of the placed items (container_weight_cost also counts the unplaced ones).",
    )
    loaded_volume: int | None = Field(default=None, ge=0, description="Output: volume of the placed items.")
    fill_ratio: float | None = Field(default=None, ge=0, description="Output: loaded_volume / the container's volume.")
    used_length: int | None = Field(
        default=None, ge=0, description="Output: largest x + placed_length of a placed item (0 when empty)."
    )
    axle_loads: list[AxleLoadModel] | None = Field(
        default=None,
        description="Output, with axle groups: the load on each at departure and after each stop.",
    )
    unloading_violations: list[UnloadingViolationModel] | None = Field(
        default=None,
        description=(
            "Output: the unloading pairs left in this container, as unloading_order_cost counts "
            "them, for a worker's warning."
        ),
    )
    billed_weight: int | None = Field(
        default=None,
        ge=0,
        description=(
            "Output: what it bills, holding a placed item: the weight of its placed items plus its "
            "tare_weight, or its dimensional weight when that is more; 0 when it holds none. Reported "
            "when it has a dim_divisor or there are rate tables."
        ),
    )
    shipping_cost: float | None = Field(
        default=None,
        ge=0,
        description=(
            "Output: the price of billed_weight in the rate table of its zone (0 when it holds no "
            "placed item). Reported with rate tables."
        ),
    )
    instances: list[ContainerInstanceModel] | None = Field(
        default=None,
        description=(
            "Output, for a quantity other than 1: the containers of this type that were given items, "
            "in their order (the fields above are then left empty)."
        ),
    )

    @property
    def single(self) -> bool:
        """Whether this is one container (quantity 1), as before quantities."""
        return self.quantity == 1

    def instance_orders(self) -> list[list[str]]:
        """For a quantity other than 1: the loading order of each container a solve goes in with,
        from `instances` when a solve has filled them in, else from `initial_instances`."""
        if self.instances is not None:
            return [[*instance.items, *instance.unplaced_items] for instance in self.instances]
        return [list(order) for order in self.initial_instances]

    @model_validator(mode="after")
    def validate_quantity(self) -> ContainerModel:
        if self.single and self.initial_instances:
            raise ValueError(f"container {self.id!r}: initial_instances is for a quantity other than 1")
        if not self.single and (self.initial_items or self.items is not None):
            raise ValueError(f"container {self.id!r}: a quantity other than 1 takes initial_instances, not items")
        if self.quantity is not None and len(self.instance_orders()) > self.quantity:
            raise ValueError(f"container {self.id!r}: more loading orders than its quantity")
        return self

    @model_validator(mode="after")
    def validate_axles(self) -> ContainerModel:
        if self.axle_groups:
            if len(self.axle_groups) != 2:
                raise ValueError(f"container {self.id!r}: axle_groups must be two (front and rear) or none")
            front, rear = self.axle_groups
            if front.id == rear.id:
                raise ValueError(f"container {self.id!r}: axle group ids must be unique")
            if front.position == rear.position:
                raise ValueError(f"container {self.id!r}: the two axle groups must be apart")
            if (front.empty_load is None) != (rear.empty_load is None):
                raise ValueError(f"container {self.id!r}: give both axle groups an empty_load or neither")
            if front.empty_load is not None and self.tare_weight is not None:
                raise ValueError(f"container {self.id!r}: tare_weight or the empty loads, not both")
        return self

    def loading_order(self) -> list[str]:
        """The loading order this container goes into a solve with: `items` (and the
        `unplaced_items` after them) when a solve has filled them in, else `initial_items`.

        Where an unplaced item stood in the order is not kept: it is tried again after the
        placed ones, which stand where they stood. So a solved model in which everything is
        placed is exactly the solution it was; one with unplaced items can only come back
        with fewer of them, though not necessarily with a lower hard score: an item placed
        now may stand on a fragile item or in front of an earlier stop."""
        if not self.single:
            return [item_id for order in self.instance_orders() for item_id in order]
        if self.items is None:
            return list(self.initial_items)
        return [*self.items, *(self.unplaced_items or [])]


class StopZoneModel(StrictModel):
    """One stop's zone along every container's length (see the problem's `stop_zones`)."""

    unload_order: int = Field(ge=-(10**9), le=10**9, description="The stop: the items with this unload_order.")
    length: int = Field(gt=0, le=MAX_LENGTH, description="How long the zone is.")


class StackingRuleModel(StrictModel):
    """Items whose `stack_group` is `top` may not stand on items whose `stack_group` is `bottom`."""

    top: str = Field(min_length=1, description="The stack group of the item on top.")
    bottom: str = Field(min_length=1, description="The stack group of the item it may not stand on.")


class SegregationRuleModel(StrictModel):
    """Items of classes `a` and `b` (the same class when equal) kept apart: in different containers,
    or, with a `distance`, at least that far apart in the floor plane."""

    a: str = Field(min_length=1, description="A segregation class.")
    b: str = Field(min_length=1, description="The class it is kept from (may be `a` itself).")
    distance: int | None = Field(
        default=None,
        gt=0,
        le=MAX_LENGTH,
        description="None = not in one container; else the least gap between their footprints.",
    )


class GroupRuleModel(StrictModel):
    """How the items whose `group` is `id` are loaded. A rule with both flags false does nothing."""

    id: str = Field(min_length=1, description="The group: an item's `group`.")
    all_or_none: bool = Field(
        default=False, description="Load every item of the group or none (incomplete_group_cost)."
    )
    single_container: bool = Field(
        default=False, description="Load the group's items in one container (single_container_cost)."
    )


class ContainerLoadingProblemModel(StrictModel):
    """The containers and the items to load into them. The score fields, `containers_used`
    and `unplaced_items` are outputs."""

    containers: list[ContainerModel] = Field(min_length=1, description="The spaces that may be used.")
    items: list[ItemModel] = Field(description="The boxes; each goes into one container.")
    min_support_ratio: float = Field(
        default=0.8,
        gt=0,
        le=1,
        description="Share of an item's base that must rest on the floor or on other items.",
    )
    stacking_rules: list[StackingRuleModel] = Field(
        default_factory=list,
        description="Pairs of stack groups where the top one may not stand on the bottom one; anything else may.",
    )
    group_rules: list[GroupRuleModel] = Field(
        default_factory=list, description="How the items of a group are loaded: all or none, in one container."
    )
    segregation_rules: list[SegregationRuleModel] = Field(
        default_factory=list,
        description=(
            "Pairs of segregation classes kept apart (segregation_cost). A class no item has is accepted "
            "(a standing catalog of rules) and keeps nothing apart."
        ),
    )
    unloading_policy: Literal["strict", "reach"] = Field(
        default="strict",
        description=(
            "How unloading_order_cost reads 'in the way' towards the door: strict = any item that "
            "leaves later between an item and the door; reach = not one that lies wholly within "
            "reach_length of the item's door-side face."
        ),
    )
    reach_length: int | None = Field(
        default=None,
        gt=0,
        le=MAX_LENGTH,
        description="With unloading_policy='reach': how far past an item's door-side face a worker reaches.",
    )
    stop_zones: list[StopZoneModel] = Field(
        default_factory=list,
        description=(
            "One zone per stop along every container's length, door side first: the first ends at "
            "the door, each next one where the one before it starts, the last reaches back to the "
            "closed end (stop_zone_cost). Empty = none."
        ),
    )
    rate_tables: list[RateTableModel] = Field(
        default_factory=list,
        description=(
            "What a used container costs to ship by its billed weight, one table per zone; scored by "
            "shipping_cost (opt-in). Every container's zone needs its table, and a container's billed "
            "weight may not pass its table's top break (its dimensional weight, or the weight of the "
            "items allowed in it, at most its max_weight, plus its tare): the engine refuses that."
        ),
    )
    score_hard: int | None = Field(
        default=None,
        description=(
            "Negative weighted hard score (unplaced items, weight and stacking limits, stacking rules, "
            "unloading order, stop zones, centre of gravity limits, segregation, axle loads, group rules)."
        ),
    )
    score_soft: float | None = Field(
        default=None,
        description=(
            "Negative weighted soft score (cost of the containers used, optional items left out, split "
            "groups, and the opt-in costs given a weight)."
        ),
    )
    containers_used: int | None = Field(default=None, ge=0, description="Containers that hold a placed item.")
    unplaced_items: list[str] | None = Field(default=None, description="Ids of the items that are not placed.")
    shipping_cost: float | None = Field(
        default=None,
        ge=0,
        description="Output: the containers' shipping_cost added up. Reported with rate tables.",
    )

    @model_validator(mode="after")
    def validate_unloading(self) -> ContainerLoadingProblemModel:
        if self.unloading_policy == "reach" and self.reach_length is None:
            raise ValueError("unloading_policy 'reach' needs a reach_length")
        if self.unloading_policy == "strict" and self.reach_length is not None:
            raise ValueError("reach_length is read only with unloading_policy 'reach'")
        stops = [zone.unload_order for zone in self.stop_zones]
        if len(stops) != len(set(stops)):
            raise ValueError("stop_zones: one zone per unload_order")
        return self

    @model_validator(mode="after")
    def validate_rates(self) -> ContainerLoadingProblemModel:
        """One rate table per zone, breaks ascending, and a table for every container's zone (the
        engine's checks; it also refuses a billed weight that can pass a table's top break)."""
        zones = set()
        for table in self.rate_tables:
            name = "the rate table without a zone" if table.zone is None else f"the rate table of zone {table.zone!r}"
            if table.zone in zones:
                raise ValueError(f"{name} is given twice: one rate table per zone")
            zones.add(table.zone)
            limits = [rate_break.max_weight for rate_break in table.breaks]
            if any(later <= earlier for earlier, later in zip(limits, limits[1:])):
                raise ValueError(f"{name}: the breaks' max_weight must be strictly ascending")
        for container in self.containers:
            if not self.rate_tables:
                if container.zone is not None:
                    raise ValueError(f"container {container.id!r}: zone {container.zone!r} without rate tables")
                continue
            if container.zone not in zones:
                missing = (
                    f"no rate table has zone {container.zone!r}"
                    if container.zone is not None
                    else "no zone, and no rate table without a zone"
                )
                raise ValueError(f"container {container.id!r}: {missing}: add a rate table for it")
        return self

    @model_validator(mode="after")
    def validate_ids(self) -> ContainerLoadingProblemModel:
        container_ids = [container.id for container in self.containers]
        if len(container_ids) != len(set(container_ids)):
            raise ValueError("container ids must be unique")
        names = container_ids + [tag for container in self.containers for tag in container.tags]
        for container in self.containers:
            if not container.single and any(name.startswith(container.id + "#") for name in names):
                raise ValueError(
                    f"container ids and tags must not look like the copies of {container.id!r} ({container.id}#1, ...)"
                )
        item_ids = [item.id for item in self.items]
        known = set(item_ids)
        if len(item_ids) != len(known):
            raise ValueError("item ids must be unique")
        groups = {item.group for item in self.items if item.group is not None}
        ruled = [rule.id for rule in self.group_rules]
        if len(ruled) != len(set(ruled)):
            raise ValueError("group rule ids must be unique")
        for group in ruled:
            if group not in groups:
                raise ValueError(f"group rule {group!r}: no item has this group")
        ids = {container.id for container in self.containers}
        for container in self.containers:
            for tag in container.tags:
                if tag in ids:
                    whose = "its own id" if tag == container.id else "another container's id"
                    raise ValueError(f"container {container.id!r}: its tag {tag!r} is {whose}")
        names = ids | {tag for container in self.containers for tag in container.tags}
        for item in self.items:
            for name in item.allowed_containers:
                if name not in names:
                    raise ValueError(f"item {item.id!r}: allowed_containers names {name!r}, no container's id or tag")
        listed: set[str] = set()
        for container in self.containers:
            for item_id in container.loading_order():
                if item_id not in known:
                    raise ValueError(f"container {container.id!r}: unknown item {item_id!r}")
                if item_id in listed:
                    raise ValueError(
                        f"container {container.id!r}: item {item_id!r} appears twice in the loading orders"
                    )
                listed.add(item_id)
        return self

    def copies(self) -> list[tuple[ContainerModel, str, list[str]]]:
        """The containers the engine gets: (type, id, loading order) for each. A type of quantity 1 is
        itself; one of quantity n is n containers "id#1" .. "id#n" (no more than there are items);
        one of quantity None as many as `needed_copies` says."""
        out = []
        for container in self.containers:
            if container.single:
                out.append((container, container.id, container.loading_order()))
                continue
            orders = container.instance_orders()
            # A copy that is used holds an item, so no more copies than items are made.
            count = (
                min(container.quantity, max(1, len(self.items)))
                if container.quantity is not None
                else self.needed_copies(container)
            )
            count = max(count, len(orders))
            for k in range(count):
                out.append((container, f"{container.id}#{k + 1}", orders[k] if k < len(orders) else []))
        return out

    def needed_copies(self, container: ContainerModel) -> int:
        """How many containers a type of quantity None gets: twice the containers the volume of the
        items that fit it needs, or twice those their weight needs against its max_weight, whichever is
        more, plus one; at least the items that cannot share a container with any other (in every
        orientation their rotations allow, more than half the container along every axis); at most one
        per item that fits, and at most MAX_QUANTITY. A rule of thumb, not a guarantee: give a quantity
        where unplaced items show it is short."""
        dims = (container.length, container.width, container.height)
        fitting = []
        alone = 0
        for item in self.items:
            sides = (item.length, item.width, item.height)
            if item.rotations == "fixed":
                turns = [sides]
            elif item.rotations == "upright":
                turns = [sides, (item.width, item.length, item.height)]
            else:
                turns = list(itertools.permutations(sides))
            fits = [turn for turn in turns if all(s <= d for s, d in zip(turn, dims))]
            if not fits:
                continue
            fitting.append(item)
            if all(all(2 * s > d for s, d in zip(turn, dims)) for turn in fits):
                alone += 1
        volume = container.length * container.width * container.height
        need = -(-sum(item.length * item.width * item.height for item in fitting) // volume)
        if container.max_weight:
            need = max(need, -(-sum(item.weight for item in fitting) // container.max_weight))
        return max(1, min(len(fitting), MAX_QUANTITY, max(2 * need + 1, alone)))

    def to_core(self) -> _core.ContainerLoadingProblem:
        """pydantic -> engine object. Each container's list is its `loading_order()`: what a
        solve filled in when there is one, else `initial_items`. A type with a quantity other
        than 1 becomes its `copies()`, each tagged with the type's id too. The other outputs
        are ignored; the engine derives them again.

        The engine object starts with the default weights for what its decoder weighs when an
        item can only break an order or a limit (the weights of a solve's constraints are not
        part of the model). A model solved under other constraints is placed again as that
        solve placed it by a solve of no steps with the same constraints
        (`cl.solve(model, time_limit_seconds=0, constraints=...)`), not by `calculate_score`."""

        index = {item.id: i for i, item in enumerate(self.items)}
        return _core.ContainerLoadingProblem(
            containers=[
                _core.Container(
                    copy_id,
                    container.length,
                    container.width,
                    container.height,
                    max_weight=container.max_weight,
                    cost=container.cost,
                    items=[index[item_id] for item_id in order],
                    max_stack_height=container.max_stack_height,
                    max_offset_length=container.max_offset_length,
                    max_offset_width=container.max_offset_width,
                    tags=list(container.tags) if container.single else [*container.tags, container.id],
                    tare_weight=container.tare_weight,
                    axle_groups=[
                        (axle.id, axle.position, axle.max_load, axle.empty_load) for axle in container.axle_groups
                    ],
                    dim_divisor=container.dim_divisor,
                    zone=container.zone,
                )
                for container, copy_id, order in self.copies()
            ],
            items=[
                _core.Item(
                    item.id,
                    item.length,
                    item.width,
                    item.height,
                    weight=item.weight,
                    rotations=_ROTATIONS[item.rotations],
                    max_load_on_top=item.max_load_on_top,
                    unload_order=item.unload_order,
                    group=item.group,
                    bottom_only=item.bottom_only,
                    max_stack_layers=item.max_stack_layers,
                    stack_group=item.stack_group,
                    priority=item.priority,
                    optional=item.optional,
                    allowed_containers=list(item.allowed_containers),
                    segregation_class=item.segregation_class,
                    manual_unload=item.manual_unload,
                )
                for item in self.items
            ],
            min_support_ratio=self.min_support_ratio,
            stacking_rules=[(rule.top, rule.bottom) for rule in self.stacking_rules],
            group_rules=[(rule.id, rule.all_or_none, rule.single_container) for rule in self.group_rules],
            segregation_rules=[(rule.a, rule.b, rule.distance) for rule in self.segregation_rules],
            reach_length=self.reach_length or 0,
            stop_zones=[(zone.unload_order, zone.length) for zone in self.stop_zones],
            rate_tables=[
                _core.RateTable(
                    [_core.RateBreak(rate_break.max_weight, rate_break.price) for rate_break in table.breaks],
                    table.zone,
                )
                for table in self.rate_tables
            ],
        )

    @classmethod
    def from_core(cls, problem: _core.ContainerLoadingProblem) -> ContainerLoadingProblemModel:
        """engine object -> pydantic, with the outputs.

        It decodes `problem` first (`update_placements`), so the positions and the
        per-container outputs describe the loading orders the problem holds now, solved or
        not, and `to_core()` gives those orders back. The score fields are `problem.score`
        as a solve or `calculate_score` last set it (under a constraint selection: the
        selection's score). `initial_items` is left empty: the lists are in `items`."""
        _core.update_placements(problem)
        items = problem.items
        containers = problem.containers
        rate_tables = problem.rate_tables
        return cls(
            containers=[
                ContainerModel(
                    id=container.id,
                    length=container.length,
                    width=container.width,
                    height=container.height,
                    max_weight=container.max_weight,
                    cost=container.cost,
                    max_stack_height=container.max_stack_height,
                    max_offset_length=container.max_offset_length,
                    max_offset_width=container.max_offset_width,
                    tags=list(container.tags),
                    items=[items[i].id for i in container.placed_items],
                    unplaced_items=[items[i].id for i in container.unplaced_items],
                    loaded_weight=container.loaded_weight,
                    loaded_volume=container.loaded_volume,
                    fill_ratio=container.fill_ratio,
                    used_length=container.used_length,
                    tare_weight=container.tare_weight,
                    axle_groups=[
                        AxleGroupModel(id=axle_id, position=position, max_load=max_load, empty_load=empty_load)
                        for axle_id, position, max_load, empty_load in container.axle_groups
                    ],
                    axle_loads=[
                        AxleLoadModel(
                            after_stop=after_stop,
                            loads={axle[0]: load for axle, load in zip(container.axle_groups, loads)},
                        )
                        for after_stop, loads in container.axle_loads
                    ]
                    if container.axle_groups
                    else None,
                    unloading_violations=[
                        UnloadingViolationModel(item=items[item].id, blocks=items[blocks].id, kind=kind)
                        for item, blocks, kind in container.unloading_violations
                    ],
                    dim_divisor=container.dim_divisor,
                    zone=container.zone,
                    billed_weight=container.billed_weight if rate_tables or container.dim_divisor is not None else None,
                    shipping_cost=container.shipping_cost if rate_tables else None,
                )
                for container in containers
            ],
            items=[
                ItemModel(
                    id=item.id,
                    length=item.length,
                    width=item.width,
                    height=item.height,
                    weight=item.weight,
                    rotations=_ROTATION_NAMES[item.rotations],
                    max_load_on_top=item.max_load_on_top,
                    unload_order=item.unload_order,
                    group=item.group,
                    bottom_only=item.bottom_only,
                    max_stack_layers=item.max_stack_layers,
                    stack_group=item.stack_group,
                    priority=item.priority,
                    optional=item.optional,
                    allowed_containers=list(item.allowed_containers),
                    segregation_class=item.segregation_class,
                    manual_unload=item.manual_unload,
                    **(
                        {
                            "container": containers[item.container].id,
                            "sequence": item.sequence,
                            "x": item.x,
                            "y": item.y,
                            "z": item.z,
                            "placed_length": item.placed_length,
                            "placed_width": item.placed_width,
                            "placed_height": item.placed_height,
                        }
                        if item.is_placed()
                        else {}
                    ),
                )
                for item in items
            ],
            min_support_ratio=problem.min_support_ratio,
            stacking_rules=[StackingRuleModel(top=top, bottom=bottom) for top, bottom in problem.stacking_rules],
            group_rules=[
                GroupRuleModel(id=group, all_or_none=all_or_none, single_container=single)
                for group, all_or_none, single in problem.group_rules
            ],
            segregation_rules=[
                SegregationRuleModel(a=a, b=b, distance=distance) for a, b, distance in problem.segregation_rules
            ],
            unloading_policy="reach" if problem.reach_length > 0 else "strict",
            reach_length=problem.reach_length or None,
            stop_zones=[StopZoneModel(unload_order=order, length=length) for order, length in problem.stop_zones],
            rate_tables=[
                RateTableModel(
                    zone=table.zone,
                    breaks=[
                        RateBreakModel(max_weight=rate_break.max_weight, price=rate_break.price)
                        for rate_break in table.breaks
                    ],
                )
                for table in rate_tables
            ],
            score_hard=problem.score.hard,
            score_soft=problem.score.soft,
            containers_used=problem.containers_used(),
            unplaced_items=[items[i].id for i in problem.unplaced_items()],
            shipping_cost=sum(container.shipping_cost for container in containers) if rate_tables else None,
        )


def solved_model(
    problem: ContainerLoadingProblemModel, core: _core.ContainerLoadingProblem
) -> ContainerLoadingProblemModel:
    """The solved model of `problem`, from `core`, the engine object `problem.to_core()` gave and a
    solve has filled in: a type of quantity 1 as `from_core` reports it, one with another quantity
    with its used containers in `instances`, numbered "<id>#1", "<id>#2", ... in their order (so
    that solving the result again keeps the ids); the inputs (`initial_items`, `initial_instances`,
    `quantity`) as `problem` has them."""
    flat = ContainerLoadingProblemModel.from_core(core)
    by_id = {container.id: container for container in flat.containers}
    renamed: dict[str, str] = {}
    containers = []
    for container in problem.containers:
        if container.single:
            solved = by_id[container.id]
            solved.initial_items = list(container.initial_items)
            containers.append(solved)
            continue
        instances = []
        k = 1
        while f"{container.id}#{k}" in by_id:
            copy = by_id[f"{container.id}#{k}"]
            if copy.items or copy.unplaced_items:
                # Numbered densely in order, so that solving the result again keeps the ids.
                renamed[copy.id] = f"{container.id}#{len(instances) + 1}"
                instances.append(
                    ContainerInstanceModel(
                        id=renamed[copy.id],
                        items=copy.items,
                        unplaced_items=copy.unplaced_items,
                        loaded_weight=copy.loaded_weight,
                        loaded_volume=copy.loaded_volume,
                        fill_ratio=copy.fill_ratio,
                        used_length=copy.used_length,
                        axle_loads=copy.axle_loads,
                        unloading_violations=copy.unloading_violations,
                        billed_weight=copy.billed_weight,
                        shipping_cost=copy.shipping_cost,
                    )
                )
            k += 1
        containers.append(
            container.model_copy(
                update={
                    "instances": instances,
                    "items": None,
                    "unplaced_items": None,
                    "loaded_weight": None,
                    "loaded_volume": None,
                    "fill_ratio": None,
                    "used_length": None,
                    "axle_loads": None,
                    "unloading_violations": None,
                    "billed_weight": None,
                    "shipping_cost": None,
                },
                deep=True,
            )
        )
    items = [item.model_copy(update={"container": renamed.get(item.container, item.container)}) for item in flat.items]
    return flat.model_copy(update={"containers": containers, "items": items})


def parameter_uses(problem: ContainerLoadingProblemModel) -> list[ParameterUse]:
    """The parameters `problem` sets away from their defaults that act only through a cost.

    `solve` refuses a model whose selection holds none of a parameter's costs
    (`optimaru._constraint.require_costs`); the table is "Parameters and their costs" in
    docs/use-cases/README.md. The sizes and `min_support_ratio` are read by the decoder,
    whatever the selection, and so are `bottom_only` and `max_stack_height`; `cost` is
    `used_container_cost`'s own scale. `optional` needs optional_item_cost although it also
    changes what unplaced_item_cost and container_weight_cost count and what the decoder leaves
    out: without the cost an optional item left out would count nowhere (pick it at weight 0
    to mean that). `allowed_containers` and `tags` are the decoder's."""
    uses = []
    for container in problem.containers:
        where = f"container {container.id}"
        if container.max_weight is not None:
            uses.append(ParameterUse(where, "max_weight", None, ("container_weight_cost",)))
        for field in ("max_offset_length", "max_offset_width"):
            if getattr(container, field) is not None:
                uses.append(ParameterUse(where, field, None, ("balance_limit_cost",)))
        if container.axle_groups:
            uses.append(ParameterUse(where, "axle_groups", [], ("axle_load_cost",)))
        # The tare counts in the axle loads, and in the billed weight with rate tables.
        tare_costs = []
        if container.axle_groups:
            tare_costs.append("axle_load_cost")
        if problem.rate_tables:
            tare_costs.append("shipping_cost")
        if container.tare_weight is not None and tare_costs:
            uses.append(ParameterUse(where, "tare_weight", None, tuple(tare_costs)))
        for field in ("dim_divisor", "zone"):
            if getattr(container, field) is not None:
                uses.append(ParameterUse(where, field, None, ("shipping_cost",)))
    if problem.stacking_rules:
        uses.append(ParameterUse("the problem", "stacking_rules", [], ("stacking_rule_cost",)))
    if problem.unloading_policy != "strict":
        uses.append(ParameterUse("the problem", "unloading_policy", "strict", ("unloading_order_cost",)))
    if problem.stop_zones:
        uses.append(ParameterUse("the problem", "stop_zones", [], ("stop_zone_cost",)))
    if problem.rate_tables:
        uses.append(ParameterUse("the problem", "rate_tables", [], ("shipping_cost",)))
    for item in problem.items:
        where = f"item {item.id}"
        if item.max_load_on_top is not None:
            uses.append(ParameterUse(where, "max_load_on_top", None, ("stacking_load_cost",)))
        if item.unload_order is not None:
            uses.append(ParameterUse(where, "unload_order", None, ("unloading_order_cost",)))
        if item.manual_unload:
            uses.append(ParameterUse(where, "manual_unload", False, ("unloading_order_cost",)))
        if item.group is not None:
            uses.append(ParameterUse(where, "group", None, ("group_split_cost",)))
        for field in ("max_stack_layers", "stack_group"):
            if getattr(item, field) is not None:
                uses.append(ParameterUse(where, field, None, ("stacking_rule_cost",)))
        if item.optional:
            uses.append(ParameterUse(where, "optional", False, ("optional_item_cost",)))
        if item.segregation_class is not None:
            uses.append(ParameterUse(where, "segregation_class", None, ("segregation_cost",)))
        if item.priority != 1:
            uses.append(ParameterUse(where, "priority", 1, ("unplaced_item_cost", "optional_item_cost")))
    if problem.segregation_rules:
        uses.append(ParameterUse("the problem", "segregation_rules", [], ("segregation_cost",)))
    for rule in problem.group_rules:
        where = f"group rule {rule.id}"
        if rule.all_or_none:
            uses.append(ParameterUse(where, "all_or_none", False, ("incomplete_group_cost",)))
        if rule.single_container:
            uses.append(ParameterUse(where, "single_container", False, ("single_container_cost",)))
    return uses


def with_initial_solution(problem, solution):
    """Return a copy of `problem` whose search starts from `solution`.

    `solution` is a solved problem model or a dict of the same shape. Containers and items
    are matched by id: each container's `initial_items` becomes the `items` it has in the
    solution (its placed items, in loading order), replacing what `problem` had; a type with a
    quantity other than 1 takes its `instances`' items as `initial_instances` (those beyond its
    quantity are left out, and their items constructed again). A container whose quantity
    changed between the two is carried over in the problem's shape: a single container takes
    the instances' orders one after the other, a type a single container's order as its first
    instance. A container the solution leaves out starts empty. Only the placed items are taken
    (a type's instances' too); the unplaced ones are constructed again, where `solve(solved)`
    loads them back after the placed ones. Items the solution placed nowhere are constructed
    around the seeded loading orders before the search starts. The copy carries no outputs.

    Raises ValueError on an unknown container or item, or an item listed twice.
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or not isinstance(solution.get("containers"), list):
        raise ValueError("solution must be a problem model or a dict with a 'containers' list")
    by_id = {container.id: container for container in problem.containers}
    known_containers = set(by_id)
    known_items = {item.id for item in problem.items}
    orders: dict[str, list[str]] = {}
    instance_orders: dict[str, list[list[str]]] = {}
    seen: set[str] = set()

    def checked(container_id, order):
        if not isinstance(order, list):
            raise ValueError(f"container {container_id!r}: 'items' must be a list of item ids")
        for item_id in order:
            if not isinstance(item_id, str) or item_id not in known_items:
                raise ValueError(f"container {container_id!r}: unknown item {item_id!r}")
            if item_id in seen:
                raise ValueError(f"solution lists item {item_id!r} more than once")
            seen.add(item_id)
        return list(order)

    for entry in solution["containers"]:
        container_id = entry.get("id") if isinstance(entry, dict) else None
        if not isinstance(container_id, str) or container_id not in known_containers:
            raise ValueError(f"solution references unknown container: {container_id!r}")
        if container_id in orders or container_id in instance_orders:
            raise ValueError(f"solution lists container {container_id!r} more than once")
        instances = entry.get("instances")
        if instances is not None:
            if not isinstance(instances, list) or not all(isinstance(instance, dict) for instance in instances):
                raise ValueError(f"container {container_id!r}: 'instances' must be a list of objects")
            given = [checked(container_id, instance.get("items") or []) for instance in instances]
        else:
            given = [checked(container_id, entry.get("items") or [])]
        # The shape the problem has now: one container takes the instances' orders one after the
        # other, a type with a quantity takes a single container's order as its first instance.
        if by_id[container_id].single:
            orders[container_id] = [item_id for order in given for item_id in order]
        else:
            instance_orders[container_id] = [order for order in given if order]
    return _without_outputs(problem, orders, instance_orders)


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` (a solved model) moved from `reference` (another, or its dict), matched by container
    and item id.

    ``changed`` is the items in another container than in `reference`, or now in none (what
    `DisruptionCost` counts), ``by_unit`` the same by the container id they left (an instance of a
    type with a quantity as "<id>#<k>"), and ``reordered`` the items whose predecessor in their
    loading order changed. Both read the placed items' loading orders, as `with_initial_solution`
    does. `reference` may be a plan of an earlier problem: items it does not load never count."""
    from .constraints import DisruptionCost

    seeded = with_initial_solution(solved, solved)
    plan = seeded.to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [copy_id for _, copy_id, _ in seeded.copies()]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


def _without_outputs(problem: ContainerLoadingProblemModel, orders: dict[str, list[str]], instance_orders=None):
    """`problem` with `orders` as its initial loading orders (by container id; `instance_orders`
    for the types with a quantity other than 1) and no outputs."""
    instance_orders = instance_orders or {}
    return ContainerLoadingProblemModel(
        containers=[
            ContainerModel(
                id=container.id,
                length=container.length,
                width=container.width,
                height=container.height,
                max_weight=container.max_weight,
                cost=container.cost,
                max_stack_height=container.max_stack_height,
                max_offset_length=container.max_offset_length,
                max_offset_width=container.max_offset_width,
                tags=list(container.tags),
                tare_weight=container.tare_weight,
                axle_groups=[axle.model_copy() for axle in container.axle_groups],
                dim_divisor=container.dim_divisor,
                zone=container.zone,
                quantity=container.quantity,
                initial_items=orders.get(container.id, []) if container.single else [],
                initial_instances=[]
                if container.single
                else instance_orders.get(container.id, [])[: container.quantity],
            )
            for container in problem.containers
        ],
        items=[
            ItemModel(
                id=item.id,
                length=item.length,
                width=item.width,
                height=item.height,
                weight=item.weight,
                rotations=item.rotations,
                max_load_on_top=item.max_load_on_top,
                unload_order=item.unload_order,
                group=item.group,
                bottom_only=item.bottom_only,
                max_stack_layers=item.max_stack_layers,
                stack_group=item.stack_group,
                priority=item.priority,
                optional=item.optional,
                allowed_containers=list(item.allowed_containers),
                segregation_class=item.segregation_class,
                manual_unload=item.manual_unload,
            )
            for item in problem.items
        ],
        min_support_ratio=problem.min_support_ratio,
        stacking_rules=[rule.model_copy() for rule in problem.stacking_rules],
        group_rules=[rule.model_copy() for rule in problem.group_rules],
        segregation_rules=[rule.model_copy() for rule in problem.segregation_rules],
        unloading_policy=problem.unloading_policy,
        reach_length=problem.reach_length,
        stop_zones=[zone.model_copy() for zone in problem.stop_zones],
        rate_tables=[table.model_copy(deep=True) for table in problem.rate_tables],
    )


class ContainerLoadingRequest(SolveRequest):
    """The container-loading problem with the settings of one solve (see `SolveRequest` for those)."""

    model_input: ContainerLoadingProblemModel


def solve_request(request: ContainerLoadingRequest, *, constraints=None) -> ContainerLoadingProblemModel:
    """Solve a pydantic request and return the solved problem model.

    This is ``solve(request.model_input, ...)`` with the request's settings as the keywords
    of the same names (see `SolveRequest`), and ``constraints`` the selection ``solve``
    takes. The request is not changed.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)


def disruption_reference(problem, plan):
    """The reference of a ``DisruptionCost`` pick on `problem`: `plan` (a solved model or its dict) as the engine reads it.

    Matched by id like `with_initial_solution`. ``solve()`` of a model calls it for a reference
    given as a model or dict; call it to give the reference with a compiled problem (the
    optimaru API does)."""
    return with_initial_solution(problem, plan).to_core()
