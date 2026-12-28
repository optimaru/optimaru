"""The max-cut problem as a pydantic model, the JSON contract, with vertices by id.

`to_core()` builds the engine's `MaxCutProblem` (vertices by index), `from_core()` the model back, with
partition and results::

    from optimaru.max_cut.models import MaxCutProblemModel

    core = MaxCutProblemModel.model_validate(data).to_core()
    max_cut.solve(core, time_limit_seconds=5)                # in place
    result = MaxCutProblemModel.from_core(core)
"""

from __future__ import annotations

from pydantic import BaseModel, Field, model_validator

from .._constraint import ParameterUse, is_set
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "EdgeModel",
    "MaxCutProblemModel",
    "MaxCutRequest",
    "VertexPairModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class EdgeModel(StrictModel):
    source: str
    target: str
    weight: int = Field(default=1, ge=0)


class VertexPairModel(StrictModel):
    first: str
    second: str


class MaxCutProblemModel(StrictModel):
    vertices: list[str] = Field(description="Unique graph vertex ids.")
    edges: list[EdgeModel] = Field(description="Weighted undirected graph edges.")
    fixed_partition: dict[str, int] = Field(
        default_factory=dict,
        description="Vertices pinned to side 0 or 1.",
    )
    same_partition_pairs: list[VertexPairModel] = Field(default_factory=list)
    different_partition_pairs: list[VertexPairModel] = Field(default_factory=list)
    min_partition_size: int | None = Field(default=None, ge=0)
    max_partition_size: int | None = Field(default=None, ge=0)
    partition: dict[str, int] = Field(default_factory=dict, description="Solution side, 0 or 1, for each vertex.")
    cut_weight: int | None = Field(default=None, description="Total weight of edges crossing the partition.")
    score_hard: int | None = None
    score_soft: float | None = None
    warm_start: bool = Field(
        default=False,
        description="Start the search from `partition`; vertices it leaves out take the default start.",
    )

    @model_validator(mode="after")
    def valid_graph(self) -> MaxCutProblemModel:
        known = set(self.vertices)
        if len(known) != len(self.vertices):
            raise ValueError("vertices must be unique")
        if any(edge.source not in known or edge.target not in known for edge in self.edges):
            raise ValueError("every edge endpoint must be a vertex")
        pair_endpoints = {
            endpoint
            for pair in self.same_partition_pairs + self.different_partition_pairs
            for endpoint in (pair.first, pair.second)
        }
        unknown = (set(self.fixed_partition) | pair_endpoints) - known
        if unknown:
            raise ValueError(f"unknown vertex references: {sorted(unknown)}")
        if any(side not in (0, 1) for side in self.fixed_partition.values()):
            raise ValueError("fixed partition sides must be 0 or 1")
        maximum = len(self.vertices) if self.max_partition_size is None else self.max_partition_size
        minimum = 0 if self.min_partition_size is None else self.min_partition_size
        if minimum > maximum or maximum > len(self.vertices):
            raise ValueError("partition size bounds must fit the vertex count")
        if stray := set(self.partition) - known:
            raise ValueError(f"partition references unknown vertices: {sorted(stray)}")
        if any(side not in (0, 1) for side in self.partition.values()):
            raise ValueError("partition sides must be 0 or 1")
        return self

    def is_complete(self) -> bool:
        """Whether every vertex has a side (scoring needs that)."""
        return set(self.partition) >= set(self.vertices)

    def to_core(self) -> _core.MaxCutProblem:
        """The engine object of this model, with its partition (-1 = left out) and `warm_start`. The results are
        not passed on: the engine recomputes them.
        """
        self.valid_graph()  # the fields stay mutable after validation
        index = {vertex: position for position, vertex in enumerate(self.vertices)}
        return _core.MaxCutProblem(
            list(self.vertices),
            [_core.Edge(index[edge.source], index[edge.target], edge.weight) for edge in self.edges],
            [self.fixed_partition.get(vertex, -1) for vertex in self.vertices],
            [_core.VertexPair(index[pair.first], index[pair.second]) for pair in self.same_partition_pairs],
            [_core.VertexPair(index[pair.first], index[pair.second]) for pair in self.different_partition_pairs],
            self.min_partition_size,
            self.max_partition_size,
            [self.partition.get(vertex, -1) for vertex in self.vertices],
            self.warm_start,
        )

    @classmethod
    def from_core(cls, problem: _core.MaxCutProblem) -> MaxCutProblemModel:
        """The model of an engine object, with its partition (vertices at -1 are left out), `warm_start`, cut
        weight and score (None if it was never scored).
        """
        ids = list(problem.vertex_ids)
        model = cls(
            vertices=ids,
            edges=[
                EdgeModel(source=ids[edge.source], target=ids[edge.target], weight=edge.weight)
                for edge in problem.edges
            ],
            fixed_partition={ids[index]: side for index, side in enumerate(problem.fixed_side) if side >= 0},
            same_partition_pairs=[
                VertexPairModel(first=ids[pair.first], second=ids[pair.second]) for pair in problem.same_partition_pairs
            ],
            different_partition_pairs=[
                VertexPairModel(first=ids[pair.first], second=ids[pair.second])
                for pair in problem.different_partition_pairs
            ],
            min_partition_size=problem.min_partition_size,
            max_partition_size=problem.max_partition_size,
        )
        model._update_from_core(problem)
        return model

    def _update_from_core(self, problem: _core.MaxCutProblem) -> None:
        """Write a solved core's partition, results and `warm_start` into this model."""
        self.partition = {
            vertex: side for vertex, side in zip(self.vertices, problem.assignment(), strict=True) if side >= 0
        }
        if problem.scored:
            self.cut_weight = problem.cut_weight()
            self.score_hard = problem.score.hard
            self.score_soft = problem.score.soft
        else:
            self.cut_weight = self.score_hard = self.score_soft = None
        self.warm_start = problem.warm_start


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Vertices are matched by id. One left out takes its `fixed_partition` side, else the alternating one. The
    solution may be infeasible; with exact size bounds a seed of the wrong size keeps its size and its hard
    cost. Raises ValueError for a side that contradicts `fixed_partition`, because the search never moves a
    fixed vertex.
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or not isinstance(solution.get("partition"), dict):
        raise ValueError("solution must be a problem model or a dict with a 'partition' mapping")
    known = set(problem.vertices)
    for vertex, side in solution["partition"].items():
        if vertex not in known:
            raise ValueError(f"solution references unknown vertex: {vertex!r}")
        if type(side) is not int or side not in (0, 1):
            raise ValueError(f"vertex {vertex!r} has side {side!r}, expected 0 or 1")
        if problem.fixed_partition.get(vertex, side) != side:
            raise ValueError(
                f"vertex {vertex!r} is fixed to side {problem.fixed_partition[vertex]} but seeded on side {side}; "
                "the search never moves a fixed vertex"
            )
    seeded = problem.model_copy(deep=True)
    seeded.partition = dict(solution["partition"])
    seeded.cut_weight = seeded.score_hard = seeded.score_soft = None
    seeded.warm_start = True
    return seeded


# (problem field, default, the costs that read it). fixed_partition is not here: its vertices are pinned, so it
# holds with any constraints.
_PROBLEM_COSTS = (
    ("same_partition_pairs", [], ("same_partition_pairs_cost",)),
    ("different_partition_pairs", [], ("different_partition_pairs_cost",)),
    ("min_partition_size", None, ("partition_size_bounds_cost",)),
    ("max_partition_size", None, ("partition_size_bounds_cost",)),
)


def parameter_uses(model: MaxCutProblemModel) -> list[ParameterUse]:
    """The parameters `model` sets that act only through a cost (docs/input-fields.md). A selection without any of
    their costs is refused.
    """
    return [
        ParameterUse("the problem", field, default, costs)
        for field, default, costs in _PROBLEM_COSTS
        if is_set(getattr(model, field), default)
    ]


def disruption_reference(problem: MaxCutProblemModel, plan) -> _core.MaxCutProblem:
    """The compiled `problem` with the partition of `plan` (a solved model or its dict), as a ``DisruptionCost``
    reference. A vertex `plan` leaves out has side -1 (new: it never counts).
    """
    return with_initial_solution(problem, plan).to_core()


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by vertex id.

    ``changed``: the vertices on the other side (what `DisruptionCost` counts). ``by_unit``: the same by the
    side they left. The same cut with its sides swapped moves every vertex. Vertices the reference leaves out
    are new and never count.
    """
    from .constraints import DisruptionCost

    solved = solved if isinstance(solved, MaxCutProblemModel) else MaxCutProblemModel.model_validate(solved)
    earlier = disruption_reference(solved, reference)
    return disruption_report(_core.constraint_costs, DisruptionCost, solved.to_core(), earlier)


class MaxCutRequest(SolveRequest):
    """The max-cut problem with the settings of one solve (see `SolveRequest`)."""

    model_input: MaxCutProblemModel


def solve_request(request: MaxCutRequest, *, constraints=None) -> MaxCutProblemModel:
    """Solve a pydantic request and return the solved problem model. The request is not changed.

    The same as ``solve(request.model_input, ...)`` with the request's settings as keywords (see
    `SolveRequest`); ``constraints`` is the selection ``solve`` takes.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)
