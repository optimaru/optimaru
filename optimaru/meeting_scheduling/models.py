"""Pydantic v2 mirror of the engine domain — for JSON serialization/deserialization.

Mirrors `_core`'s Person/TimeGrain/Room/Meeting/MeetingAssignment/MeetingSchedule
1:1. People/meetings/time grains/rooms are referenced by list index. Meetings and
assignments are 1:1.

Score mapping (hard / medium / soft -> engine Score):
``score_hard`` is the hard level as-is, ``score_soft`` is
``-(medium penalty * 1e6 + soft penalty)`` — folded with a 1e6 offset so medium
(required+preferred / preferred attendance conflicts) always dominates soft::

    from optimaru.meeting_scheduling.models import MeetingScheduleModel, generate_demo_data

    model = generate_demo_data()                 # the demo instance
    clone = MeetingScheduleModel.model_validate_json(model.model_dump_json())
    schedule = clone.to_core()                   # pydantic -> engine
"""

from pydantic import Field, model_validator

from .._constraint import ParameterUse, is_set
from .._models import (
    SolveRequest,
    StrictModel,
    entities_by_id,
    require_same_order,
    solution_dict,
    solve_model_request,
    valid_positions,
)
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "MeetingAssignmentModel",
    "MeetingModel",
    "MeetingScheduleModel",
    "MeetingScheduleRequest",
    "PersonModel",
    "RoomModel",
    "TimeGrainModel",
    "disruption",
    "disruption_reference",
    "generate_demo_data",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class PersonModel(StrictModel):
    """An attendee. Referenced by index into the people list."""

    id: str = Field(description="Id of the person. Meetings name people by their position in `people`, not by this.")
    full_name: str = Field(default="", description="A name for people to read; no solve reads it.")


class TimeGrainModel(StrictModel):
    """A 15-minute time grain. grain_index is the unit duration/overlap is computed in
    (consecutive and 1-based in the demo)."""

    id: str = Field(description="Id of the time grain.")
    grain_index: int = Field(
        ge=0,
        description=(
            "Position on the time axis: a meeting that starts here covers this and the next "
            "`duration_in_grains - 1` numbers."
        ),
    )
    day_of_year: int = Field(
        description=(
            "The day the grain is on. A meeting should not run from one day into the next (`day_crossing_cost`)."
        )
    )
    starting_minute_of_day: int = Field(ge=0, description="When the grain starts, in minutes from midnight.")


class RoomModel(StrictModel):
    """A meeting room. capacity feeds the hard room_capacity_cost (and larger_room_capacity_cost)."""

    id: str = Field(description="Id of the room.")
    name: str = Field(default="", description="A name for people to read; no solve reads it.")
    capacity: int = Field(default=0, description="Seats in the room; 0 is no seats, not no limit.")


class MeetingModel(StrictModel):
    """A meeting (fixed input). required/preferred_attendees are lists of people
    indices — one element is one attendance."""

    id: str = Field(description="Id of the meeting.")
    topic: str = Field(default="", description="What the meeting is about; no solve reads it.")
    duration_in_grains: int = Field(default=1, ge=1, description="How many time grains the meeting takes.")
    required_attendees: list[int] = Field(
        default_factory=list, description="Who must be there, as positions in `people`."
    )
    preferred_attendees: list[int] = Field(
        default_factory=list, description="Who should be there if possible, as positions in `people`."
    )
    entire_group_meeting: bool = Field(
        default=False,
        description="Whether everybody is invited. Information only: no solve reads it, so list the attendees too.",
    )


class MeetingAssignmentModel(StrictModel):
    """One meeting's assignment. grain_room is the composite variable time_grain_pos * room_count +
    room_index (None == unassigned); meeting is a meetings index."""

    id: str = Field(description="Id of the assignment.")
    meeting: int = Field(ge=0, description="The meeting it plans, as a position in `meetings`.")
    grain_room: int | None = Field(
        default=None,
        description=(
            "Start and room in one number: the position of the time grain in `time_grains`, times the number "
            "of rooms, plus the position of the room in `rooms`. None is not planned. In a problem it is "
            "where the search starts, in a result the plan."
        ),
    )
    pinned: bool = Field(default=False, description="Keep the meeting at its `grain_room`, which must then be set.")


class MeetingScheduleModel(StrictModel):
    """Mirror of the whole schedule. score is a read-only result, kept as a separate field."""

    people: list[PersonModel] = Field(description="Everybody who attends a meeting.")
    time_grains: list[TimeGrainModel] = Field(description="The times a meeting can start at.")
    rooms: list[RoomModel] = Field(description="The rooms a meeting can be in.")
    meetings: list[MeetingModel] = Field(description="The meetings.")
    meeting_assignments: list[MeetingAssignmentModel] = Field(
        default_factory=list, description="What to plan: one for each meeting. A meeting without one is not planned."
    )
    score_hard: int | None = Field(
        default=None, description="Result: the hard score, 0 when no hard constraint is broken and negative otherwise."
    )
    score_soft: float | None = Field(
        default=None,
        description=(
            "Result: the soft score, the higher the better. One unit of the medium level counts 1,000,000 in it."
        ),
    )

    @model_validator(mode="after")
    def _check_indices(self):
        """`grain_room` is a raw value the engine reads without a range check. It refuses
        bad people and meetings itself."""
        value_count = len(self.time_grains) * len(self.rooms)
        valid_values = valid_positions(value_count)
        for assignment in self.meeting_assignments:
            value = assignment.grain_room
            if value is not None and not 0 <= value < value_count:
                raise ValueError(
                    f"meeting assignment {assignment.id!r}: grain_room {value!r} is out of range {valid_values}"
                )
        return self

    def to_core(self) -> "_core.MeetingSchedule":
        """pydantic -> engine object (the score field is ignored; the engine recomputes it)."""
        self._check_indices()  # the fields stay mutable after validation
        return _core.MeetingSchedule(
            [_core.Person(p.id, p.full_name) for p in self.people],
            [_core.TimeGrain(g.id, g.grain_index, g.day_of_year, g.starting_minute_of_day) for g in self.time_grains],
            [_core.Room(r.id, r.name, r.capacity) for r in self.rooms],
            [
                _core.Meeting(
                    m.id,
                    topic=m.topic,
                    duration_in_grains=m.duration_in_grains,
                    required_attendees=list(m.required_attendees),
                    preferred_attendees=list(m.preferred_attendees),
                    entire_group_meeting=m.entire_group_meeting,
                )
                for m in self.meetings
            ],
            [
                _core.MeetingAssignment(
                    a.id,
                    a.meeting,
                    grain_room=-1 if a.grain_room is None else a.grain_room,
                    pinned=a.pinned,
                )
                for a in self.meeting_assignments
            ],
        )

    @classmethod
    def from_core(cls, schedule: "_core.MeetingSchedule") -> "MeetingScheduleModel":
        """engine object -> pydantic (including the current assignment and score)."""
        return cls(
            people=[PersonModel(id=p.id, full_name=p.full_name) for p in schedule.people],
            time_grains=[
                TimeGrainModel(
                    id=g.id,
                    grain_index=g.grain_index,
                    day_of_year=g.day_of_year,
                    starting_minute_of_day=g.starting_minute_of_day,
                )
                for g in schedule.time_grains
            ],
            rooms=[RoomModel(id=r.id, name=r.name, capacity=r.capacity) for r in schedule.rooms],
            meetings=[
                MeetingModel(
                    id=m.id,
                    topic=m.topic,
                    duration_in_grains=m.duration_in_grains,
                    required_attendees=list(m.required_attendees),
                    preferred_attendees=list(m.preferred_attendees),
                    entire_group_meeting=m.entire_group_meeting,
                )
                for m in schedule.meetings
            ],
            meeting_assignments=[
                MeetingAssignmentModel(
                    id=a.id,
                    meeting=a.meeting,
                    grain_room=None if a.grain_room < 0 else a.grain_room,
                    pinned=a.pinned,
                )
                for a in schedule.meeting_assignments
            ],
            score_hard=schedule.score.hard,
            score_soft=schedule.score.soft,
        )


def generate_demo_data() -> MeetingScheduleModel:
    """The demo instance (deterministic; exposes C++ `ms::buildDemoData` as-is): 20 people, 160 time
    grains (4 days x 40), 3 rooms (30/20/16 seats), 24 meetings (8/12/16 grains)."""
    return MeetingScheduleModel.from_core(_core.generate_demo_data())


demo_data = generate_demo_data  # the name before 0.5.1


def with_initial_solution(problem, solution):
    """Return a copy of `problem` whose search starts from `solution`.

    `solution` is what a solve returns: a `MeetingScheduleModel`, or a plain dict of
    that shape (the JSON the API returned). Assignments are matched by id. An
    assignment left out becomes unassigned and the construction heuristic places it,
    and only it, so a complete solution starts the search exactly from it. `problem`
    is not mutated. Pinned assignments keep their value on `problem`, whatever
    `solution` says.

    `grain_room` is the composite `time_grain_pos * room_count + room_index` (the
    position in `time_grains`, not `grain_index`), so it is only valid for the same
    time grains and rooms in the same order: ValueError if `solution` lists different
    ones.

    Raises ValueError naming the assignment for an unknown or repeated id and for a
    `grain_room` outside 0..grain_room_count - 1 (None is unassigned; the engine does
    not range-check).
    """
    if not isinstance(problem, MeetingScheduleModel):
        raise TypeError(f"problem must be a MeetingScheduleModel: {type(problem)!r}")
    solved = solution_dict(solution)
    require_same_order(solved, "time_grains", [g.id for g in problem.time_grains])
    require_same_order(solved, "rooms", [r.id for r in problem.rooms])
    assignments = entities_by_id(solved, "meeting_assignments", [a.id for a in problem.meeting_assignments])
    value_count = len(problem.time_grains) * len(problem.rooms)
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_soft = None
    for assignment in seeded.meeting_assignments:
        if not assignment.pinned:
            assignment.grain_room = assignments.get(assignment.id, {}).get("grain_room")
        value = assignment.grain_room
        if value is None:
            continue
        if not isinstance(value, int) or isinstance(value, bool) or not 0 <= value < value_count:
            valid_values = valid_positions(value_count)
            raise ValueError(
                f"meeting assignment {assignment.id!r}: grain_room {value!r} is out of range {valid_values}"
            )
    return seeded


def disruption_reference(problem: MeetingScheduleModel, plan) -> "_core.MeetingSchedule":
    """The compiled `problem` holding `plan` (a solved model or its dict): a ``DisruptionCost`` reference."""
    return with_initial_solution(problem, plan).to_core()


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by meeting assignment id.

    ``changed`` is the meetings with another starting time grain or another room than in `reference`,
    or now unassigned (what `DisruptionCost` counts), ``by_unit`` the same by the
    ``(time_grain_id, room_id)`` they left. `reference` may be a plan of an earlier problem with the
    same time grains and rooms: assignments it leaves out are new and never count."""
    from .constraints import DisruptionCost

    solved = solved if isinstance(solved, MeetingScheduleModel) else MeetingScheduleModel.model_validate(solved)
    plan = disruption_reference(solved, solved)
    units = [(grain.id, room.id) for grain in solved.time_grains for room in solved.rooms]
    return disruption_report(
        _core.constraint_costs, DisruptionCost, plan, disruption_reference(solved, reference), units
    )


# The parameters that act only through a cost: (field, default, the costs that read it).
_ROOM_COSTS = (("capacity", 0, ("room_capacity_cost", "larger_room_capacity_cost")),)
_MEETING_COSTS = (
    (
        "required_attendees",
        [],
        (
            "room_capacity_cost",
            "required_attendance_conflict_cost",
            "required_and_preferred_attendance_conflict_cost",
            "room_change_cost",
        ),
    ),
    (
        "preferred_attendees",
        [],
        (
            "room_capacity_cost",
            "required_and_preferred_attendance_conflict_cost",
            "preferred_attendance_conflict_cost",
            "room_change_cost",
        ),
    ),
)


def parameter_uses(model: MeetingScheduleModel) -> list[ParameterUse]:
    """The parameters `model` sets away from their defaults that act only through a cost.

    `solve` refuses a selection that holds none of a parameter's costs
    (`optimaru._constraint.require_costs`); the table is "Parameters and their costs" in
    docs/use-cases/README.md."""
    uses = [
        ParameterUse(f"room {room.id}", field, default, costs)
        for room in model.rooms
        for field, default, costs in _ROOM_COSTS
        if is_set(getattr(room, field), default)
    ]
    uses += [
        ParameterUse(f"meeting {meeting.id}", field, default, costs)
        for meeting in model.meetings
        for field, default, costs in _MEETING_COSTS
        if is_set(getattr(meeting, field), default)
    ]
    return uses


class MeetingScheduleRequest(SolveRequest):
    """The meeting schedule with the settings of one solve (see `SolveRequest` for those)."""

    model_input: MeetingScheduleModel = Field(description="The problem to solve.")


def solve_request(request: MeetingScheduleRequest, *, constraints=None) -> MeetingScheduleModel:
    """Solve a pydantic request and return the solved problem model.

    This is ``solve(request.model_input, ...)`` with the request's settings as the keywords
    of the same names (see `SolveRequest`), and ``constraints`` the selection ``solve``
    takes. The request is not changed.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)
