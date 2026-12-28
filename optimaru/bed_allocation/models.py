"""The bed plan as a pydantic model, the JSON contract, with references by id and dates as `datetime.date`.

`to_core()` builds the engine's `BedPlan` (indices and day numbers), `from_core()` the model back, with beds and
score::

    from optimaru.bed_allocation.models import BedPlanModel

    plan = BedPlanModel.model_validate_json(payload).to_core()
    ba.solve(plan, time_limit_seconds=5)                # in place
    solved = BedPlanModel.from_core(plan)

`stays[i].bed_id` is the assigned bed, None = unassigned or left without a bed.
"""

from datetime import date

from pydantic import Field, model_validator

from .._constraint import ParameterUse, is_set
from .._models import SolveRequest, StrictModel, entities_by_id, solution_dict, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "GENDERS",
    "GENDER_LIMITATIONS",
    "BedModel",
    "BedPlanModel",
    "BedPlanRequest",
    "DepartmentModel",
    "RoomModel",
    "StayModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]

GENDERS = ("MALE", "FEMALE")
GENDER_LIMITATIONS = ("ANY_GENDER", "MALE_ONLY", "FEMALE_ONLY", "SAME_GENDER")


class DepartmentModel(StrictModel):
    """A department. specialty_to_priority: the specialties it offers and their priority (1 = highest)."""

    id: str
    name: str = ""
    specialty_to_priority: dict[str, int] = Field(default_factory=dict)
    minimum_age: int | None = None
    maximum_age: int | None = None


class RoomModel(StrictModel):
    """A room. gender_limitation: ANY_GENDER, MALE_ONLY, FEMALE_ONLY or SAME_GENDER (patients there at the same
    time have one gender).
    """

    id: str
    name: str = ""
    department_id: str
    capacity: int = Field(ge=0)
    gender_limitation: str = "ANY_GENDER"
    equipment: list[str] = Field(default_factory=list)

    @model_validator(mode="after")
    def _valid_limitation(self):
        if self.gender_limitation not in GENDER_LIMITATIONS:
            raise ValueError(f"gender_limitation must be one of {GENDER_LIMITATIONS}: {self.gender_limitation!r}")
        return self


class BedModel(StrictModel):
    """A bed."""

    id: str
    room_id: str
    index_in_room: int = 0


class StayModel(StrictModel):
    """A patient stay. `bed_id` is the decision (None = unassigned)."""

    id: str
    patient_name: str = ""
    patient_gender: str = "MALE"
    patient_age: int = Field(ge=0)
    patient_preferred_maximum_room_capacity: int | None = None
    patient_required_equipment: list[str] = Field(default_factory=list)
    patient_preferred_equipment: list[str] = Field(default_factory=list)
    arrival_date: date
    departure_date: date
    specialty: str = ""
    bed_id: str | None = None

    @model_validator(mode="after")
    def _valid(self):
        if self.patient_gender not in GENDERS:
            raise ValueError(f"patient_gender must be one of {GENDERS}: {self.patient_gender!r}")
        if self.departure_date < self.arrival_date:
            raise ValueError("departure_date cannot be before arrival_date")
        return self


class BedPlanModel(StrictModel):
    """The bed plan and its solution. The score_* fields are results, not read as input."""

    departments: list[DepartmentModel]
    rooms: list[RoomModel]
    beds: list[BedModel]
    stays: list[StayModel]
    score_hard: int | None = None
    score_medium: int | None = None
    score_soft: int | None = None

    @model_validator(mode="after")
    def _valid_references(self):
        department_ids = {d.id for d in self.departments}
        room_ids = {r.id for r in self.rooms}
        bed_ids = {b.id for b in self.beds}
        if len(department_ids) != len(self.departments):
            raise ValueError("duplicate department id")
        if len(room_ids) != len(self.rooms):
            raise ValueError("duplicate room id")
        if len(bed_ids) != len(self.beds):
            raise ValueError("duplicate bed id")
        for room in self.rooms:
            if room.department_id not in department_ids:
                raise ValueError(f"room {room.id!r} has unknown department_id {room.department_id!r}")
        for bed in self.beds:
            if bed.room_id not in room_ids:
                raise ValueError(f"bed {bed.id!r} has unknown room_id {bed.room_id!r}")
        for stay in self.stays:
            if stay.bed_id is not None and stay.bed_id not in bed_ids:
                raise ValueError(f"stay {stay.id!r} has unknown bed_id {stay.bed_id!r}")
        return self

    def to_core(self) -> "_core.BedPlan":
        """The engine object of this model. A bed_id of None becomes -1, which the construction places. The score
        is not passed on.
        """
        department_index = {d.id: i for i, d in enumerate(self.departments)}
        room_index = {r.id: i for i, r in enumerate(self.rooms)}
        bed_index = {b.id: i for i, b in enumerate(self.beds)}
        return _core.BedPlan(
            [
                _core.Department(
                    d.id,
                    d.name,
                    dict(d.specialty_to_priority),
                    d.minimum_age,
                    d.maximum_age,
                )
                for d in self.departments
            ],
            [
                _core.Room(
                    r.id,
                    r.name,
                    department_index[r.department_id],
                    r.capacity,
                    getattr(_core.GenderLimitation, r.gender_limitation),
                    list(r.equipment),
                )
                for r in self.rooms
            ],
            [_core.Bed(b.id, room_index[b.room_id], b.index_in_room) for b in self.beds],
            [
                _core.Stay(
                    s.id,
                    s.patient_name,
                    getattr(_core.Gender, s.patient_gender),
                    s.patient_age,
                    s.arrival_date.toordinal(),
                    s.departure_date.toordinal(),
                    s.specialty,
                    s.patient_preferred_maximum_room_capacity,
                    list(s.patient_required_equipment),
                    list(s.patient_preferred_equipment),
                    -1 if s.bed_id is None else bed_index[s.bed_id],
                )
                for s in self.stays
            ],
        )

    @classmethod
    def from_core(cls, plan: "_core.BedPlan") -> "BedPlanModel":
        """The model of an engine object, with its beds and score. -1 and "no bed" both become bed_id None."""
        # Each read copies the whole list out of the engine.
        beds, departments, rooms = plan.beds, plan.departments, plan.rooms
        bed_count = plan.bed_count()
        return cls(
            departments=[
                DepartmentModel(
                    id=d.id,
                    name=d.name,
                    specialty_to_priority=dict(d.specialty_to_priority),
                    minimum_age=d.minimum_age,
                    maximum_age=d.maximum_age,
                )
                for d in plan.departments
            ],
            rooms=[
                RoomModel(
                    id=r.id,
                    name=r.name,
                    department_id=departments[r.department].id,
                    capacity=r.capacity,
                    gender_limitation=r.gender_limitation.name,
                    equipment=list(r.equipment),
                )
                for r in plan.rooms
            ],
            beds=[
                BedModel(
                    id=b.id,
                    room_id=rooms[b.room].id,
                    index_in_room=b.index_in_room,
                )
                for b in plan.beds
            ],
            stays=[
                StayModel(
                    id=s.id,
                    patient_name=s.patient_name,
                    patient_gender=s.patient_gender.name,
                    patient_age=s.patient_age,
                    patient_preferred_maximum_room_capacity=(s.patient_preferred_maximum_room_capacity),
                    patient_required_equipment=list(s.patient_required_equipment),
                    patient_preferred_equipment=list(s.patient_preferred_equipment),
                    arrival_date=date.fromordinal(s.arrival_day),
                    departure_date=date.fromordinal(s.departure_day),
                    specialty=s.specialty,
                    bed_id=(beds[s.bed].id if 0 <= s.bed < bed_count else None),
                )
                for s in plan.stays
            ],
            score_hard=plan.score.hard,
            score_medium=plan.score.medium,
            score_soft=plan.score.soft,
        )


# The fields that act only through a cost: (field, default, the costs that read it).
_DEPARTMENT_COSTS = (
    ("minimum_age", None, ("department_min_age_cost",)),
    ("maximum_age", None, ("department_max_age_cost",)),
    ("specialty_to_priority", {}, ("department_specialty_cost", "department_specialty_priority_cost")),
)
_ROOM_COSTS = (("equipment", [], ("required_patient_equipment_cost", "preferred_patient_equipment_cost")),)
_STAY_COSTS = (
    ("patient_preferred_maximum_room_capacity", None, ("preferred_max_room_capacity_cost",)),
    ("patient_required_equipment", [], ("required_patient_equipment_cost",)),
    ("patient_preferred_equipment", [], ("preferred_patient_equipment_cost",)),
    ("specialty", "", ("department_specialty_cost", "department_specialty_priority_cost")),
)
# A room's gender_limitation, by value: the cost that reads it.
_GENDER_LIMITATION_COSTS = {
    "MALE_ONLY": ("female_in_male_room_cost",),
    "FEMALE_ONLY": ("male_in_female_room_cost",),
    "SAME_GENDER": ("mixed_gender_room_cost",),
}


def parameter_uses(plan: BedPlanModel) -> list[ParameterUse]:
    """The parameters `plan` sets that act only through a cost (docs/input-fields.md). A selection without any of
    their costs is refused.
    """
    uses = []
    for kind, items, table in (
        ("department", plan.departments, _DEPARTMENT_COSTS),
        ("room", plan.rooms, _ROOM_COSTS),
        ("stay", plan.stays, _STAY_COSTS),
    ):
        for item in items:
            for field, default, costs in table:
                if is_set(getattr(item, field), default):
                    uses.append(ParameterUse(f"{kind} {item.id}", field, default, costs))
    for room in plan.rooms:
        if room.gender_limitation in _GENDER_LIMITATION_COSTS:
            costs = _GENDER_LIMITATION_COSTS[room.gender_limitation]
            uses.append(ParameterUse(f"room {room.id}", "gender_limitation", "ANY_GENDER", costs))
    return uses


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Stays are matched by id. One left out, or with bed_id None (a solve's "no bed" too), is unassigned and
    placed by the construction; a complete solution is the start as it is.

    Raises ValueError for an unknown or repeated stay id and for an unknown bed id.
    """
    if not isinstance(problem, BedPlanModel):
        raise TypeError(f"problem must be a BedPlanModel: {type(problem)!r}")
    stays = entities_by_id(solution_dict(solution), "stays", [s.id for s in problem.stays])
    bed_ids = {b.id for b in problem.beds}
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_medium = seeded.score_soft = None
    for stay in seeded.stays:
        stay.bed_id = stays.get(stay.id, {}).get("bed_id")
        if stay.bed_id is not None and (not isinstance(stay.bed_id, str) or stay.bed_id not in bed_ids):
            raise ValueError(f"stay {stay.id!r} has unknown bed_id {stay.bed_id!r}")
    return seeded


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by stay id.

    ``changed``: the stays in another bed, or now without one (what `DisruptionCost` counts). ``by_unit``: the
    same by the bed id they left. Stays the reference leaves out, or leaves without a bed, never count.
    """
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    # The engine's values: the beds, then "no bed" (never in a reference).
    units = [bed.id for bed in solved.beds] + ["(no bed)"]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


class BedPlanRequest(SolveRequest):
    """The bed plan with the settings of one solve (see `SolveRequest`)."""

    model_input: BedPlanModel


def solve_request(request: BedPlanRequest, *, constraints=None) -> BedPlanModel:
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
