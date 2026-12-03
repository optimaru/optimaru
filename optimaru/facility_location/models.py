"""Pydantic v2 mirror of the engine domain — for JSON serialization/deserialization.

Mirrors `_core`'s Location/Facility/Consumer/FacilityLocationProblem 1:1. Use it
to store or transfer the engine shape as-is (debug dumps, regression snapshots,
...)::

    from optimaru.facility_location.models import FacilityLocationProblemModel

    model = FacilityLocationProblemModel.from_core(problem)  # engine -> pydantic
    clone = FacilityLocationProblemModel.model_validate_json(model.model_dump_json())
    problem2 = clone.to_core()                               # pydantic -> engine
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


#: The largest given distance, in meters: 2^53, where the score stops holding every integer. The engine also
#: refuses a distance x `distance_weight` above it.
MAX_EXACT_METERS = 2**53


class LocationModel(StrictModel):
    """Latitude/longitude (degrees). Distance uses the 1 degree = 111 km Euclidean approximation."""

    latitude: float
    longitude: float

    def to_core(self) -> "_core.Location":
        return _core.Location(self.latitude, self.longitude)

    @classmethod
    def from_core(cls, location: "_core.Location") -> "LocationModel":
        return cls(latitude=location.latitude, longitude=location.longitude)


class FacilityModel(StrictModel):
    """Candidate facility: a problem fact with a setup cost and a capacity."""

    id: str
    location: LocationModel
    setup_cost: int = Field(ge=0)
    capacity: int = Field(ge=0)


class ConsumerModel(StrictModel):
    """Facility is a facility index (-1 = unassigned).

    `distance_weight` is what one meter of this consumer's distance costs in
    `distance_from_facility_cost` (1 = plain meters): a volume or a number of trips per
    period makes that cost volume x distance."""

    id: str
    location: LocationModel
    demand: int = Field(ge=0)
    distance_weight: float = Field(default=1.0, ge=0, allow_inf_nan=False)
    facility: int = -1


class FacilityLocationProblemModel(StrictModel):
    """Solution mirror. score is a read-only result, kept as a separate field.

    The canonical problem carries no constraint weights: weights
    come only from constraint selections, and the defaults (setup 2, distance 6)
    are the C++ components' (``facility_location.constraint_info()``).
    """

    facilities: list[FacilityModel]
    consumers: list[ConsumerModel]
    south_west_corner: LocationModel = Field(default_factory=lambda: LocationModel(latitude=-90.0, longitude=-180.0))
    north_east_corner: LocationModel = Field(default_factory=lambda: LocationModel(latitude=90.0, longitude=180.0))
    #: Consumer-to-facility meters, consumer-major (`distances[consumer][facility]`), such as road
    #: distances. Empty: the Euclidean `Location.distance_to`.
    #: At most 2^53 m each (where the score stops being exact).
    distances: list[list[Annotated[int, Field(ge=0, le=MAX_EXACT_METERS)]]] = Field(default_factory=list)
    score_hard: int | None = None
    score_soft: float | None = None

    @model_validator(mode="after")
    def _check_indices(self):
        """`facility` is a raw position the engine reads without a range check; `distances`, when
        given, needs one row per consumer and one value per facility (the field bounds each value)."""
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
        """pydantic -> engine object (the score field is ignored; the engine recomputes it)."""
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
        """engine object -> pydantic (including the current assignment and score)."""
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
    """The parameters `problem` sets away from their defaults that act only through a cost.

    `solve` refuses a model whose selection holds none of a parameter's costs
    (`optimaru._constraint.require_costs`); the table is "Parameters and their costs" in
    docs/use-cases/README.md. Only a consumer's `distance_weight` other than 1 counts: setup
    costs, capacities, demands and locations are required, `distances` also gives the reported
    meters (`total_distance_meters`), and the two corners are read by nothing."""
    return [
        ParameterUse(f"consumer {consumer.id}", "distance_weight", 1.0, ("distance_from_facility_cost",))
        for consumer in problem.consumers
        if consumer.distance_weight != 1.0
    ]


def with_initial_solution(problem, solution):
    """Return a copy of `problem` whose search starts from `solution`.

    `solution` is a solved problem (`FacilityLocationProblemModel.from_core`), or a
    plain dict of that shape (the JSON the API returned). Consumers are matched by id.
    A consumer left out becomes unassigned and the construction heuristic places it,
    and only it, so a complete solution starts the search exactly from it. `problem`
    is not mutated.

    `facility` is a position in `facilities`, so it is only valid for the same
    facilities in the same order: ValueError if `solution` lists different ones.

    Raises ValueError naming the consumer for an unknown or repeated id and for a
    `facility` outside -1..facility_count - 1 (the engine does not range-check).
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
    """How far `solved` (a solved model) moved from `reference` (another, or its dict), matched by consumer id.

    ``changed`` is the consumers on another facility than in `reference`, or now unassigned (what
    `DisruptionCost` counts), ``by_unit`` the same by the facility id they left. `reference` may be a
    plan of an earlier problem on the same facilities: consumers it leaves out are new and never count."""
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [facility.id for facility in solved.facilities]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


class FacilityLocationRequest(SolveRequest):
    """The facility location problem with the settings of one solve (see `SolveRequest` for those)."""

    model_input: FacilityLocationProblemModel


def solve_request(request: FacilityLocationRequest, *, constraints=None) -> FacilityLocationProblemModel:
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
