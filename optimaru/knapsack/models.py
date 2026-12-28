"""The knapsack problem as a pydantic model, the JSON contract, with items by id.

`to_core()` builds the engine's `KnapsackProblem` (items by index), `from_core()` the model back, with selection
and results::

    from optimaru.knapsack.models import KnapsackProblemModel

    core = KnapsackProblemModel.model_validate(data).to_core()
    knapsack.solve(core, time_limit_seconds=5)               # in place
    result = KnapsackProblemModel.from_core(core)
"""

from __future__ import annotations

from pydantic import BaseModel, Field, model_validator

from .._constraint import ParameterUse, is_set
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "ItemModel",
    "KnapsackProblemModel",
    "KnapsackRequest",
    "SelectionGroupModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class ItemModel(StrictModel):
    id: str = Field(min_length=1, description="Id of the item, unique in the problem.")
    weight: int = Field(gt=0, description="What the item takes of `capacity`.")
    value: int = Field(ge=0, description="What selecting the item is worth.")
    resource_usage: dict[str, int] = Field(
        default_factory=dict,
        description="Additional resource consumption for multidimensional knapsack constraints.",
    )
    requires: list[str] = Field(default_factory=list, description="Items that must also be selected with this item.")
    selected: bool = Field(
        default=False,
        description="Whether the item is taken: the result, and with `warm_start` where the search starts.",
    )


class SelectionGroupModel(StrictModel):
    id: str = Field(min_length=1, description="Id of the group.")
    item_ids: list[str] = Field(min_length=1, description="Ids of the items in the group.")
    min_selected: int = Field(default=0, ge=0, description="Fewest items of the group to select.")
    max_selected: int | None = Field(
        default=None, ge=0, description="Most items of the group to select; None is all of them."
    )

    @model_validator(mode="after")
    def valid_bounds(self) -> SelectionGroupModel:
        if len(set(self.item_ids)) != len(self.item_ids):
            raise ValueError("selection group item ids must be unique")
        maximum = len(self.item_ids) if self.max_selected is None else self.max_selected
        if self.min_selected > maximum or maximum > len(self.item_ids):
            raise ValueError("selection group bounds must fit the number of items")
        return self


class KnapsackProblemModel(StrictModel):
    capacity: int = Field(gt=0, description="Maximum total selected weight.")
    items: list[ItemModel] = Field(description="Candidate items with weight and value.")
    resource_capacities: dict[str, int] = Field(
        default_factory=dict,
        description="Capacity by additional resource for multidimensional knapsack variants.",
    )
    mandatory_items: list[str] = Field(default_factory=list, description="Ids of items that must be selected.")
    forbidden_items: list[str] = Field(default_factory=list, description="Ids of items that must not be selected.")
    selection_groups: list[SelectionGroupModel] = Field(
        default_factory=list, description="Sets of items with a least and a most number of them to select."
    )
    total_weight: int | None = Field(default=None, description="Selected weight in the solution.")
    total_value: int | None = Field(default=None, description="Selected value in the solution.")
    score_hard: int | None = Field(
        default=None, description="Result: the hard score, 0 when no hard constraint is broken and negative otherwise."
    )
    score_soft: float | None = Field(default=None, description="Result: the soft score, the higher the better.")
    warm_start: bool = Field(
        default=False,
        description="Start the search from `selected` as it stands; False means not selected and nothing is filled in.",
    )

    @model_validator(mode="after")
    def unique_ids(self) -> KnapsackProblemModel:
        ids = {item.id for item in self.items}
        if len(ids) != len(self.items):
            raise ValueError("item ids must be unique")
        referenced = set(self.mandatory_items) | set(self.forbidden_items)
        referenced.update(required for item in self.items for required in item.requires)
        referenced.update(item_id for group in self.selection_groups for item_id in group.item_ids)
        if unknown := referenced - ids:
            raise ValueError(f"unknown item references: {sorted(unknown)}")
        if overlap := set(self.mandatory_items) & set(self.forbidden_items):
            raise ValueError(f"items cannot be both mandatory and forbidden: {sorted(overlap)}")
        if any(value < 0 for value in self.resource_capacities.values()):
            raise ValueError("resource capacities must be non-negative")
        if any(value < 0 for item in self.items for value in item.resource_usage.values()):
            raise ValueError("resource usage must be non-negative")
        return self

    def to_core(self) -> _core.KnapsackProblem:
        """The engine object of this model, with its selection and `warm_start`. The results are not passed on: the
        engine recomputes them.
        """
        self.unique_ids()  # the fields stay mutable after validation
        index = {item.id: position for position, item in enumerate(self.items)}
        return _core.KnapsackProblem(
            self.capacity,
            [
                _core.Item(
                    item.id,
                    item.weight,
                    item.value,
                    dict(item.resource_usage),
                    [index[required] for required in item.requires],
                    1 if item.selected else 0,
                )
                for item in self.items
            ],
            [_core.Resource(resource, capacity) for resource, capacity in self.resource_capacities.items()],
            [index[item_id] for item_id in self.mandatory_items],
            [index[item_id] for item_id in self.forbidden_items],
            [
                _core.SelectionGroup(
                    group.id, [index[item_id] for item_id in group.item_ids], group.min_selected, group.max_selected
                )
                for group in self.selection_groups
            ],
            self.warm_start,
        )

    @classmethod
    def from_core(cls, problem: _core.KnapsackProblem) -> KnapsackProblemModel:
        """The model of an engine object, with its selection (undecided = not selected), `warm_start`, totals and
        last score (0 / 0 if it was never scored).

        The keys of `resource_usage` come back sorted.
        """
        ids = [item.id for item in problem.items]
        return cls(
            capacity=problem.capacity,
            items=[
                ItemModel(
                    id=item.id,
                    weight=item.weight,
                    value=item.value,
                    resource_usage=dict(item.resource_usage),
                    requires=[ids[required] for required in item.required_items],
                    selected=item.selected == 1,
                )
                for item in problem.items
            ],
            resource_capacities={resource.id: resource.capacity for resource in problem.resources},
            mandatory_items=[ids[index] for index in problem.mandatory_items],
            forbidden_items=[ids[index] for index in problem.forbidden_items],
            selection_groups=[
                SelectionGroupModel(
                    id=group.id,
                    item_ids=[ids[index] for index in group.items],
                    min_selected=group.min_selected,
                    max_selected=group.max_selected,
                )
                for group in problem.selection_groups
            ],
            total_weight=problem.total_weight(),
            total_value=problem.total_value(),
            score_hard=problem.score.hard,
            score_soft=problem.score.soft,
            warm_start=problem.warm_start,
        )

    def _update_from_core(self, problem: _core.KnapsackProblem) -> None:
        """Write a solved core's selection, results and `warm_start` into this model."""
        for item, selected in zip(self.items, problem.assignment(), strict=True):
            item.selected = selected == 1
        self.total_weight = problem.total_weight()
        self.total_value = problem.total_value()
        self.score_hard = problem.score.hard
        self.score_soft = problem.score.soft
        self.warm_start = problem.warm_start


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Items are matched by id, and False means not selected. One left out is decided here by the greedy
    construction (`_core.greedy_selection`), around the given selection, because `selected` cannot say
    "undecided".
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or not isinstance(solution.get("items"), list):
        raise ValueError("solution must be a problem model or a dict with an 'items' list")
    known = {item.id for item in problem.items}
    decided: dict[str, bool] = {}
    seen: set[str] = set()
    for entry in solution["items"]:
        if not isinstance(entry, dict) or not isinstance(entry.get("id"), str) or entry["id"] not in known:
            raise ValueError(f"solution references unknown item: {entry!r}")
        item_id = entry["id"]
        if item_id in seen:
            raise ValueError(f"solution lists item {item_id!r} more than once")
        seen.add(item_id)
        if "selected" not in entry:
            continue
        if not isinstance(entry["selected"], bool):
            raise ValueError(f"item {item_id!r} has invalid selected value {entry['selected']!r}")
        decided[item_id] = entry["selected"]
    seeded = problem.model_copy(deep=True)
    fixed = [int(decided[item.id]) if item.id in decided else -1 for item in seeded.items]
    for item, selected in zip(seeded.items, _core.greedy_selection(seeded.to_core(), fixed), strict=True):
        item.selected = selected
    seeded.total_weight = seeded.total_value = seeded.score_hard = seeded.score_soft = None
    seeded.warm_start = True
    return seeded


def disruption_reference(problem: KnapsackProblemModel, plan) -> list[int]:
    """The selection of `plan` (a solved model or its dict) per item of `problem`, as a ``DisruptionCost``
    reference: 1 selected, 0 not, -1 for an item `plan` does not list (a new one, which never counts).

    ``with_initial_solution`` would not do here: it decides the items `plan` leaves out, and they would count.
    """
    with_initial_solution(problem, plan)  # its checks: an unknown or repeated item, a selected that is no bool
    if isinstance(plan, BaseModel):
        plan = plan.model_dump(mode="json")
    decided = {entry["id"]: entry["selected"] for entry in plan["items"] if "selected" in entry}
    return [int(decided[item.id]) if item.id in decided else -1 for item in problem.items]


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by item id.

    ``changed``: the items whose selection differs (what `DisruptionCost` counts). ``by_unit``: the same by
    their selection in `reference` (``True``: now left out, ``False``: now selected). Items the reference leaves
    out are new and never count.
    """
    from .constraints import DisruptionCost

    solved = solved if isinstance(solved, KnapsackProblemModel) else KnapsackProblemModel.model_validate(solved)
    earlier = disruption_reference(solved, reference)
    return disruption_report(_core.constraint_costs, DisruptionCost, solved.to_core(), earlier, [False, True])


class KnapsackRequest(SolveRequest):
    """The knapsack problem with the settings of one solve (see `SolveRequest`)."""

    model_input: KnapsackProblemModel = Field(description="The problem to solve.")


def solve_request(request: KnapsackRequest, *, constraints=None) -> KnapsackProblemModel:
    """Solve a pydantic request and return the solved problem model. The request is not changed.

    The same as ``solve(request.model_input, ...)`` with the request's settings as keywords (see
    `SolveRequest`); ``constraints`` is the selection ``solve`` takes.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)


def parameter_uses(problem: KnapsackProblemModel) -> list[ParameterUse]:
    """The parameters `problem` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.
    """
    uses = []
    if problem.resource_capacities:
        uses.append(ParameterUse("the problem", "resource_capacities", {}, ("resource_capacity_cost",)))
    for field, cost in (("mandatory_items", "mandatory_items_cost"), ("forbidden_items", "forbidden_items_cost")):
        if getattr(problem, field):
            uses.append(ParameterUse("the problem", field, [], (cost,)))
    for item in problem.items:
        if is_set(item.resource_usage, {}):
            uses.append(ParameterUse(f"item {item.id}", "resource_usage", {}, ("resource_capacity_cost",)))
        if is_set(item.requires, []):
            uses.append(ParameterUse(f"item {item.id}", "requires", [], ("item_dependency_cost",)))
    for group in problem.selection_groups:
        # A group without bounds restricts nothing.
        if group.min_selected > 0 or group.max_selected is not None:
            uses.append(
                ParameterUse(
                    f"selection group {group.id}",
                    "min_selected / max_selected",
                    "0 / None",
                    ("selection_group_bounds_cost",),
                )
            )
    return uses
