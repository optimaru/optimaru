"""Pydantic JSON contract for the bin-packing domain.

The canonical problem as JSON, mirroring `_core`'s Item / BinPackingProblem::

    from optimaru.bin_packing.models import BinPackingProblemModel

    model = BinPackingProblemModel.model_validate(data)        # JSON -> pydantic
    problem = model.to_core()                                  # pydantic -> engine
    bp.solve(problem, time_limit_seconds=5.0)
    solved = BinPackingProblemModel.from_core(problem)         # engine -> pydantic (+ outputs)

The canonical problem carries no constraint weights (``extra="forbid"``): weights come
only from constraint selections, and the defaults (1 each) are the C++ components'
(``bin_packing.constraint_info()``).
"""

from __future__ import annotations

from pydantic import BaseModel, Field, model_validator

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "BinPackingProblemModel",
    "BinPackingRequest",
    "ConflictModel",
    "ItemModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class ItemModel(StrictModel):
    id: str = Field(min_length=1, description="Unique item identifier.")
    weight: int = Field(gt=0, description="One-dimensional item weight or size.")
    bin: int = Field(
        default=-1,
        ge=-1,
        description="Assigned zero-based bin index (0 to one below the item count); -1 means unsolved.",
    )
    color: str | None = Field(
        default=None, description="Optional color; two items of one color should not share a bin."
    )


class ConflictModel(StrictModel):
    first: str = Field(description="Id of one item of the pair.")
    second: str = Field(description="Id of the other item; the two should not share a bin.")


class BinPackingProblemModel(StrictModel):
    bin_capacity: int = Field(gt=0, description="Maximum load of each identical bin.")
    items: list[ItemModel] = Field(description="Items that must each be assigned exactly once.")
    conflicts: list[ConflictModel] = Field(
        default_factory=list,
        description="Item pairs that should be packed apart; a pair listed twice counts twice.",
    )
    score_hard: int | None = Field(
        default=None, description="Negative weighted hard score (capacity overload, color and item conflicts)."
    )
    score_soft: float | None = Field(default=None, description="Negative weighted soft score (bins used).")
    bins_used: int | None = Field(default=None, ge=0, description="Number of non-empty bins in the solution.")
    bin_loads: list[int] | None = Field(default=None, description="Total item weight in each zero-based bin.")
    warm_start: bool = Field(
        default=False,
        description=(
            "Start the search from the bins on `items`; items still at -1 are placed around them by the "
            "best-fit construction."
        ),
    )

    @model_validator(mode="after")
    def validate_ids(self) -> BinPackingProblemModel:
        ids = [item.id for item in self.items]
        if len(ids) != len(set(ids)):
            raise ValueError("item ids must be unique")
        known = set(ids)
        if any(
            pair.first not in known or pair.second not in known or pair.first == pair.second for pair in self.conflicts
        ):
            raise ValueError("conflict endpoints must be two different item ids")
        return self

    def to_core(self) -> _core.BinPackingProblem:
        """pydantic -> engine object (the output fields are ignored; the engine recomputes them)."""
        return _core.BinPackingProblem(
            bin_capacity=self.bin_capacity,
            items=[_core.Item(item.id, item.weight, item.bin, item.color) for item in self.items],
            conflicts=[(pair.first, pair.second) for pair in self.conflicts],
            warm_start=self.warm_start,
        )

    @classmethod
    def from_core(cls, problem: _core.BinPackingProblem) -> BinPackingProblemModel:
        """engine object -> pydantic, including the bins, the score and the derived outputs."""
        return cls(
            bin_capacity=problem.bin_capacity,
            items=[ItemModel(id=item.id, weight=item.weight, bin=item.bin, color=item.color) for item in problem.items],
            conflicts=[ConflictModel(first=left, second=right) for left, right in problem.conflicts],
            score_hard=problem.score.hard,
            score_soft=problem.score.soft,
            bins_used=problem.bins_used(),
            bin_loads=problem.bin_loads(),
            warm_start=problem.warm_start,
        )


def parameter_uses(problem: BinPackingProblemModel) -> list[ParameterUse]:
    """The parameters `problem` sets away from their defaults that act only through a cost.

    `solve` refuses a model whose selection holds none of a parameter's costs
    (`optimaru._constraint.require_costs`); the table is "Parameters and their costs" in
    docs/use-cases/README.md. `bin_capacity` and the weights are required, so never "set"."""
    uses = [
        ParameterUse(f"item {item.id}", "color", None, ("color_conflict_cost",)) for item in problem.items if item.color
    ]
    if problem.conflicts:
        uses.append(ParameterUse("the problem", "conflicts", [], ("item_conflict_cost",)))
    return uses


def with_initial_solution(problem, solution):
    """Return a copy of `problem` whose search starts from `solution`.

    `solution` is a solved problem model or a dict of the same shape; items are matched by id. An item the solution
    leaves out, or holds at -1, is placed around the seeded bins by the best-fit construction before the search
    starts. Bins run from 0 to one below the item count, which is every bin a solve can return.
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or not isinstance(solution.get("items"), list):
        raise ValueError("solution must be a problem model or a dict with an 'items' list")
    known = {item.id for item in problem.items}
    bins: dict[str, int] = {}
    for entry in solution["items"]:
        if not isinstance(entry, dict) or not isinstance(entry.get("id"), str) or entry["id"] not in known:
            raise ValueError(f"solution references unknown item: {entry!r}")
        item_id = entry["id"]
        if item_id in bins:
            raise ValueError(f"solution assigns item {item_id!r} more than once")
        bin_index = entry.get("bin", -1)
        if type(bin_index) is not int or not -1 <= bin_index < len(problem.items):
            raise ValueError(f"item {item_id!r} has bin {bin_index!r}, outside -1..{len(problem.items) - 1}")
        bins[item_id] = bin_index
    seeded = problem.model_copy(deep=True)
    for item in seeded.items:
        item.bin = bins.get(item.id, -1)
    seeded.bins_used = seeded.bin_loads = seeded.score_hard = seeded.score_soft = None
    seeded.warm_start = True
    return seeded


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by item id.

    ``changed`` is the items in another bin than in `reference` (what `DisruptionCost` counts),
    ``by_unit`` the same by the bin they left. `reference` may be a plan of an earlier problem:
    items it leaves out are new and never count."""
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier)


class BinPackingRequest(SolveRequest):
    """The bin packing problem with the settings of one solve (see `SolveRequest` for those)."""

    model_input: BinPackingProblemModel


def solve_request(request: BinPackingRequest, *, constraints=None) -> BinPackingProblemModel:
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
