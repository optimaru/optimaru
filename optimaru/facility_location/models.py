"""The facility-location problem as a pydantic model, the JSON contract.

`from_core()` builds the model of an engine object, `to_core()` the engine object back::

    from optimaru.facility_location.models import FacilityLocationProblemModel

    model = FacilityLocationProblemModel.from_core(problem)
    clone = FacilityLocationProblemModel.model_validate_json(model.model_dump_json())
    problem2 = clone.to_core()
"""

from typing import Annotated

from pydantic import Field, model_validator

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, entities_by_id, require_same_order, solution_dict, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "ConsumerModel",
    "FacilityLocationProblemModel",
    "FacilityLocationRequest",
    "FacilityModel",
    "LocationModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


#: The largest given distance, in meters: above 2^53 the score does not hold every integer. The engine also
#: refuses a distance x `distance_weight` above it.
MAX_EXACT_METERS = 2**53


class LocationModel(StrictModel):
    """Latitude and longitude in degrees. Distances are Euclidean, with 1 degree = 111 km."""

    latitude: float
    longitude: float

    def to_core(self) -> "_core.Location":
        return _core.Location(self.latitude, self.longitude)

    @classmethod
    def from_core(cls, location: "_core.Location") -> "LocationModel":
        return cls(latitude=location.latitude, longitude=location.longitude)


class FacilityModel(StrictModel):
    """A candidate site with a setup cost and a capacity."""

    id: str
    location: LocationModel
    setup_cost: int = Field(ge=0)
    capacity: int = Field(ge=0)


class ConsumerModel(StrictModel):
    """A consumer; `facility` is an index into the facilities (-1 = unassigned).

    `distance_weight` is what one meter of this consumer's distance costs in `distance_from_facility_cost` (1 =
    plain meters), for example a volume or trips per period.
    """

    id: str
    location: LocationModel
    demand: int = Field(ge=0)
    distance_weight: float = Field(default=1.0, ge=0, allow_inf_nan=False)
    facility: int = -1


class FacilityLocationProblemModel(StrictModel):
    """The problem, its solution and the last score.

    It has no constraint weights: they come from the constraints of a solve
    (``facility_location.constraint_info()`` lists the defaults).
    """

    facilities: list[FacilityModel]
    consumers: list[ConsumerModel]
    south_west_corner: LocationModel = Field(default_factory=lambda: LocationModel(latitude=-90.0, longitude=-180.0))
    north_east_corner: LocationModel = Field(default_factory=lambda: LocationModel(latitude=90.0, longitude=180.0))
    #: Consumer-to-facility meters (`distances[consumer][facility]`), such as road distances, at most 2^53 each.
    #: Empty: the Euclidean `Location.distance_to`.
    distances: list[list[Annotated[int, Field(ge=0, le=MAX_EXACT_METERS)]]] = Field(default_factory=list)
    score_hard: int | None = None
    score_soft: float | None = None

    @model_validator(mode="after")
    def _check_indices(self):
        """`facility` must be a valid index, and `distances`, when given, needs one row per consumer and one value
        per facility.
        """
        value_count = len(self.facilities)
        for consumer in self.consumers:
            if not -1 <= consumer.facility < value_count:
                raise ValueError(
                    f"consumer {consumer.id!r}: facility {consumer.facility!r} is out of range -1..{value_count - 1}"
                )
        if self.distances:
            if len(self.distances) != len(self.consumers):
                raise ValueError(
                    f"distances has {len(self.distances)} rows; it needs one per consumer ({len(self.consumers)})"
                )
            for consumer, row in zip(self.consumers, self.distances, strict=True):
                if len(row) != value_count:
                    raise ValueError(
                        f"distances row of consumer {consumer.id!r} has {len(row)} values; "
                        f"it needs one per facility ({value_count})"
                    )
        return self

    def to_core(self) -> "_core.FacilityLocationProblem":
        """The engine object of this model. The score is not passed on: the engine recomputes it."""
        self._check_indices()  # the fields stay mutable after validation
        return _core.FacilityLocationProblem(
            [_core.Facility(f.id, f.location.to_core(), f.setup_cost, f.capacity) for f in self.facilities],
            [self._consumer_to_core(c) for c in self.consumers],
            self.south_west_corner.to_core(),
            self.north_east_corner.to_core(),
            [list(row) for row in self.distances],
        )

    @staticmethod
    def _consumer_to_core(c: ConsumerModel) -> "_core.Consumer":
        consumer = _core.Consumer(c.id, c.location.to_core(), c.demand, c.distance_weight)
        consumer.facility = c.facility
        return consumer

    @classmethod
    def from_core(cls, problem: "_core.FacilityLocationProblem") -> "FacilityLocationProblemModel":
        """The model of an engine object, with its assignment and score."""
        return cls(
            facilities=[
                FacilityModel(
                    id=f.id,
                    location=LocationModel.from_core(f.location),
                    setup_cost=f.setup_cost,
                    capacity=f.capacity,
                )
                for f in problem.facilities
            ],
            consumers=[
                ConsumerModel(
                    id=c.id,
                    location=LocationModel.from_core(c.location),
                    demand=c.demand,
                    distance_weight=c.distance_weight,
                    facility=c.facility,
                )
                for c in problem.consumers
            ],
            south_west_corner=LocationModel.from_core(problem.south_west_corner),
            north_east_corner=LocationModel.from_core(problem.north_east_corner),
            distances=[list(row) for row in problem.distances],
            score_hard=problem.score.hard,
            score_soft=problem.score.soft,
        )


def parameter_uses(problem: FacilityLocationProblemModel) -> list[ParameterUse]:
    """The parameters `problem` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.

    Only a `distance_weight` other than 1 counts: the other inputs are required, `distances` also gives the
    reported meters, and nothing reads the two corners.
    """
    return [
        ParameterUse(f"consumer {consumer.id}", "distance_weight", 1.0, ("distance_from_facility_cost",))
        for consumer in problem.consumers
        if consumer.distance_weight != 1.0
    ]


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Consumers are matched by id. One left out is unassigned and placed by the construction.

    `facility` is an index into `facilities`, so it is only valid for the same facilities in the same order.
    Raises ValueError for other facilities, an unknown or repeated consumer id and a `facility` outside
    -1..facility_count - 1.
    """
    if not isinstance(problem, FacilityLocationProblemModel):
        raise TypeError(f"problem must be a FacilityLocationProblemModel: {type(problem)!r}")
    solved = solution_dict(solution)
    require_same_order(solved, "facilities", [f.id for f in problem.facilities])
    consumers = entities_by_id(solved, "consumers", [c.id for c in problem.consumers])
    value_count = len(problem.facilities)
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_soft = None
    for consumer in seeded.consumers:
        value = consumers.get(consumer.id, {}).get("facility", -1)
        if not isinstance(value, int) or isinstance(value, bool) or not -1 <= value < value_count:
            raise ValueError(f"consumer {consumer.id!r}: facility {value!r} is out of range -1..{value_count - 1}")
        consumer.facility = value
    return seeded


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by consumer id.

    ``changed``: the consumers on another facility, or now unassigned (what `DisruptionCost` counts).
    ``by_unit``: the same by the facility id they left. Consumers the reference leaves out are new and never
    count.
    """
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [facility.id for facility in solved.facilities]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


class FacilityLocationRequest(SolveRequest):
    """The facility location problem with the settings of one solve (see `SolveRequest`)."""

    model_input: FacilityLocationProblemModel


def solve_request(request: FacilityLocationRequest, *, constraints=None) -> FacilityLocationProblemModel:
    """Solve a pydantic request and return the solved problem model. The request is not changed.

    The same as ``solve(request.model_input, ...)`` with the request's settings as keywords (see
    `SolveRequest`); ``constraints`` is the selection ``solve`` takes.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)


def disruption_reference(problem, plan):
    """`plan` (a solved model or its dict) as a ``DisruptionCost`` reference on `problem`, matched by id.

    ``solve()`` of a model converts its reference itself; call this for a compiled problem.
    """
    return with_initial_solution(problem, plan).to_core()
