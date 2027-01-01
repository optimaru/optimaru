"""The quickstart domain: a smaller, approximate model of school timetabling, with its own classes and `solve`.

A request reaches it with ``mode="quickstart"`` (`models.solve_request`). In place, like the package's `solve`::

    from optimaru.school_timetabling import quickstart

    converted = quickstart.convert_problem(problem_dict)
    quickstart.solve(converted.table, time_limit_seconds=10.0, random_seed=42)
    result = quickstart.convert_solution(converted)

Each course becomes `periods_per_week` lessons ("{course_id}#1", ...) with `teacher_ids[0]` as the teacher;
`fixed_slots` are pinned. `TimetableModel` is a quickstart `Timetable` as JSON.

Rooms: a lesson has one variable for time and room together, and no constraint says which room type it needs.

- Each class has a placeholder home room. A lesson without a special room has room_id null in the result,
  wherever the engine put it.
- A lesson that needs a special room can end in any room, so `convert_solution` matches the lessons of each time
  to the free rooms of their type again. When there are too few, room_id is null and a note says so.
- Rooms of a type no course needs are dropped, with a note.

Not supported, with a note in the result: block_periods, parallel_group, forbidden_slots, class unavailability,
teacher period caps, preferred_free_days, preferred and avoided periods, clashes of the second teacher of a
team. The soft objective is the model's own: few room changes for teachers, consecutive lessons for teachers, a
class's subjects spread out.
"""

import time
from dataclasses import dataclass, field

from pydantic import Field, model_validator

from .._config import grouped as _grouped
from .._models import StrictModel
from .._solve import solve_clock, solver_config
from . import _core
from ._core import Lesson, Room, Score, Solver, Timeslot, Timetable, calculate_score
from ._problem import (
    check_unique_ids,
    read_periods_per_day,
    required_room_type,
    slot_indices,
    slot_key,
    slots_by_course,
    timeslots_of,
)

__all__ = [
    "ConvertedProblem",
    "Lesson",
    "LessonModel",
    "Room",
    "RoomModel",
    "Score",
    "Solver",
    "SolverConfig",
    "Timeslot",
    "TimeslotModel",
    "Timetable",
    "TimetableModel",
    "calculate_score",
    "convert_problem",
    "convert_solution",
    "inject_solution",
    "solve",
]

# The settings by stage of the solve (optimaru._config).
SolverConfig = _grouped(_core.SolverConfig, module=__name__)


@solve_clock()  # the time limit counts from the call (optimaru._solve)
def solve(
    table: Timetable,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> Timetable:
    """Solve a quickstart `table` in place and return it. The keywords are those of the package's `solve`, with
    this module's `SolverConfig`.

    The model has seven fixed terms: ``constraints`` must stay None. Lessons that already have a ``slot_room``
    are where the search starts (`inject_solution` writes them); pinned ones never move. It always runs on this
    machine: for the optimaru API, send a request with ``mode="quickstart"``.
    """
    if not isinstance(table, Timetable):
        raise TypeError(
            f"table must be an instance of quickstart.Timetable: {type(table)!r} "
            "(quickstart.convert_problem builds one from a problem dict)"
        )
    if constraints is not None:
        raise ValueError("the quickstart model has no constraint selection: constraints must be None")
    cfg = solver_config(
        SolverConfig,
        config,
        time_limit_seconds=time_limit_seconds,
        random_seed=random_seed,
        parallel_solver_count=parallel_solver_count,
        stop_at_first_feasible=stop_at_first_feasible,
        full_assert=full_assert,
        on_new_best=on_new_best,
    )
    Solver(cfg).solve(table)
    return table


def solve_converted(converted: "ConvertedProblem", lessons: list[dict] | None, **keywords) -> dict:
    """The quickstart path of `models.solve_request`: start from `lessons` (or nothing), solve, convert back."""
    if lessons is not None:
        inject_solution(converted, lessons)
    start = time.perf_counter()
    solve(converted.table, **keywords)
    return convert_solution(converted, wall_time_seconds=time.perf_counter() - start)


# The quickstart classes as pydantic models, for JSON.


class TimeslotModel(StrictModel):
    """One (weekday, period) cell: day 0 = Monday, period from 1."""

    day: int = Field(ge=0)
    period: int = Field(ge=1)


class RoomModel(StrictModel):
    """A room. `type` is information only."""

    name: str
    type: str = ""


class LessonModel(StrictModel):
    """One lesson. `slot_room` holds the timeslot and the room together (-1 = unassigned)."""

    id: str
    subject: str
    teacher: str
    student_group: str
    slot_room: int = -1
    pinned: bool = False


class TimetableModel(StrictModel):
    """A quickstart `Timetable` as JSON. The score is a read-only result."""

    timeslots: list[TimeslotModel]
    rooms: list[RoomModel]
    lessons: list[LessonModel]
    teacher_unavailable: dict[str, list[int]] = Field(default_factory=dict)
    score_hard: int | None = None
    score_soft: float | None = None

    @model_validator(mode="after")
    def _check_indices(self):
        """The engine reads `slot_room` without a range check. Slots out of range in `teacher_unavailable` it
        skips.
        """
        value_count = len(self.timeslots) * len(self.rooms)
        for lesson in self.lessons:
            if not -1 <= lesson.slot_room < value_count:
                raise ValueError(
                    f"lesson {lesson.id!r}: slot_room {lesson.slot_room!r} is out of range -1..{value_count - 1}"
                )
        return self

    def to_core(self) -> "Timetable":
        """The engine object of this model. The score is not passed on: the engine recomputes it."""
        self._check_indices()  # the fields stay mutable after validation
        return Timetable(
            [Timeslot(t.day, t.period) for t in self.timeslots],
            [Room(r.name, r.type) for r in self.rooms],
            [self._lesson_to_core(l) for l in self.lessons],
            {name: set(slots) for name, slots in self.teacher_unavailable.items()},
        )

    @staticmethod
    def _lesson_to_core(l: LessonModel) -> "Lesson":
        lesson = Lesson(l.id, l.subject, l.teacher, l.student_group)
        lesson.slot_room = l.slot_room
        lesson.pinned = l.pinned
        return lesson

    @classmethod
    def from_core(cls, table: "Timetable") -> "TimetableModel":
        """The model of an engine object, with its assignment and score."""
        return cls(
            timeslots=[TimeslotModel(day=t.day, period=t.period) for t in table.timeslots],
            rooms=[RoomModel(name=r.name, type=r.type) for r in table.rooms],
            lessons=[
                LessonModel(
                    id=l.id,
                    subject=l.subject,
                    teacher=l.teacher,
                    student_group=l.student_group,
                    slot_room=l.slot_room,
                    pinned=l.pinned,
                )
                for l in table.lessons
            ],
            teacher_unavailable={name: sorted(slots) for name, slots in table.teacher_unavailable.items()},
            score_hard=table.score.hard,
            score_soft=table.score.soft,
        )


# room_type of the placeholder home rooms.
CLASS_ROOM_TYPE = "__class_home_room__"


@dataclass
class ConvertedProblem:
    """What `convert_problem` returns: the table to solve and what `convert_solution` needs."""

    table: "_core.Timetable"
    timeslots: list[tuple[int, int]]  # timeslot index -> (day, period)
    slot_index: dict[tuple[int, int], int]  # (day, period) -> timeslot index
    room_ids: list[str | None]  # room index -> canonical room id (None = placeholder room)
    room_types: list[str]  # room index -> room_type
    lesson_courses: list[str]  # lesson index -> course id
    courses_by_id: dict[str, dict]
    subjects_by_id: dict[str, dict]
    homeroom_index: dict[str, int]  # class id -> room index of its placeholder home room
    notes: list[str] = field(default_factory=list)


def _has_a_cap(teacher: dict) -> bool:
    """Whether a cap differs from its default, read as the canonical model reads it."""
    return (
        teacher.get("max_periods_per_week") is not None
        or (teacher.get("max_periods_per_day") or 6) != 6
        or (teacher.get("max_consecutive_periods") or 4) != 4
    )


def _unsupported_notes(problem: dict) -> list[str]:
    """What the problem asks for and the quickstart model does not support."""
    courses, teachers = problem["courses"], problem.get("teachers", [])

    def ids(items: list[dict], asks) -> str:
        return ", ".join(item["id"] for item in items if asks(item))

    notes = []
    if team_teaching := ids(courses, lambda c: len(c["teacher_ids"]) > 1):
        notes.append(
            f"team-taught courses use only teacher_ids[0] as the teacher (co-teacher clashes not checked): {team_teaching}"
        )
    if blocked := ids(courses, lambda c: c.get("block_periods", 0) >= 2):
        notes.append(f"block_periods is not supported and was ignored: {blocked}")
    parallel = {c["parallel_group"] for c in courses if c.get("parallel_group") is not None}
    if parallel:
        notes.append(
            "parallel_group is not supported, so its courses are placed independently and each takes a slot of the class: "
            + ", ".join(sorted(parallel))
        )
    if forbidden := ids(courses, lambda c: c.get("forbidden_slots")):
        notes.append(f"forbidden_slots is not supported and was ignored: {forbidden}")
    if unavailable := ids(problem["class_groups"], lambda cg: cg.get("unavailable")):
        notes.append(f"the unavailable slots of a class group are not supported and were ignored: {unavailable}")
    if capped := ids(teachers, _has_a_cap):
        notes.append(
            "the period caps of a teacher (max_periods_per_week, max_periods_per_day, max_consecutive_periods) "
            f"are not supported and were ignored: {capped}"
        )
    if free_days := ids(teachers, lambda t: t.get("preferred_free_days")):
        notes.append(f"preferred_free_days is not supported and was ignored: {free_days}")
    if any(s.get("preferred_periods") or s.get("avoided_periods") for s in problem["subjects"]):
        notes.append("preferred_periods and avoided_periods of a subject are not supported and were ignored")
    return notes


def convert_problem(problem) -> ConvertedProblem:
    """A `TimetableProblem` (dict or `models.TimetableProblemModel`) as a quickstart Timetable. An unknown subject,
    class or special room raises ValueError.
    """
    if hasattr(problem, "model_dump"):
        problem = problem.model_dump(mode="json", exclude_none=True)
    check_unique_ids(problem)
    notes: list[str] = []

    timeslots = timeslots_of(read_periods_per_day(problem))
    slot_index = {slot: i for i, slot in enumerate(timeslots)}

    subjects_by_id = {s["id"]: s for s in problem["subjects"]}
    class_groups = list(problem["class_groups"])
    class_ids = {cg["id"] for cg in class_groups}
    courses = list(problem["courses"])

    # Rooms: a placeholder home room per class and the special rooms some course needs.
    rooms: list[_core.Room] = []
    room_ids: list[str | None] = []
    room_types: list[str] = []
    homeroom_index: dict[str, int] = {}
    for cg in class_groups:
        homeroom_index[cg["id"]] = len(rooms)
        rooms.append(_core.Room(cg["id"], CLASS_ROOM_TYPE))
        room_ids.append(None)
        room_types.append(CLASS_ROOM_TYPE)

    needed_types = {rt for c in courses if (rt := required_room_type(c, subjects_by_id)) is not None}
    rooms_of_type: dict[str, list[int]] = {rt: [] for rt in needed_types}
    dropped: list[str] = []
    for room in problem.get("rooms", []):
        if room["room_type"] in needed_types:
            rooms_of_type[room["room_type"]].append(len(rooms))
            rooms.append(_core.Room(room["id"], room["room_type"]))
            room_ids.append(room["id"])
            room_types.append(room["room_type"])
        else:
            dropped.append(room["id"])
    for room_type in sorted(needed_types):
        if not rooms_of_type[room_type]:
            raise ValueError(f"no room of the required type: {room_type}")
    if dropped:
        notes.append(f"rooms dropped because no course uses them: {', '.join(dropped)}")
    if needed_types:
        notes.append(
            "required_room_type is not a hard constraint in the engine: special rooms are "
            "re-matched to free rooms of the same time in the result conversion, and a "
            "shortage is reported as room_id=null + notes"
        )

    lessons: list[_core.Lesson] = []
    lesson_courses: list[str] = []
    pinned_used: set[tuple[int, int]] = set()  # (timeslot index, room index)
    for course in courses:
        course_id = course["id"]
        group_id = course["class_group_id"]
        if group_id not in class_ids:
            raise ValueError(f"[{course_id}] unknown class: {group_id}")
        room_type = required_room_type(course, subjects_by_id)
        candidates = [homeroom_index[group_id]] if room_type is None else rooms_of_type[room_type]

        # fixed_slots pin the first lessons, in (day, period) order.
        fixed = sorted(slot_key(s) for s in course.get("fixed_slots", []))
        for k in range(1, int(course["periods_per_week"]) + 1):
            lesson = _core.Lesson(f"{course_id}#{k}", course["subject_id"], course["teacher_ids"][0], group_id)
            if k <= len(fixed):
                slot = fixed[k - 1]
                if slot not in slot_index:
                    raise ValueError(f"[{course_id}] fixed_slot not in the calendar: {slot}")
                ts = slot_index[slot]
                room = next((r for r in candidates if (ts, r) not in pinned_used), candidates[0])
                if (ts, room) in pinned_used:
                    notes.append(
                        f"{course_id}: no free room for fixed_slot {slot}, so pinned "
                        "lessons overlap (the input itself is overbooked)"
                    )
                pinned_used.add((ts, room))
                lesson.slot_room = ts * len(rooms) + room
                lesson.pinned = True
            lessons.append(lesson)
            lesson_courses.append(course_id)

    teacher_unavailable: dict[str, set[int]] = {}
    for teacher in problem.get("teachers", []):
        slots = slot_indices(teacher.get("unavailable", []), slot_index)
        if slots:
            teacher_unavailable[teacher["id"]] = slots

    notes += _unsupported_notes(problem)
    notes.append(
        "the soft objective is this model's own, not the canonical weights: few room changes for teachers, "
        "consecutive lessons for teachers, a class's subjects spread out"
    )

    table = _core.Timetable(
        [_core.Timeslot(day, period) for day, period in timeslots],
        rooms,
        lessons,
        teacher_unavailable,
    )
    return ConvertedProblem(
        table=table,
        timeslots=timeslots,
        slot_index=slot_index,
        room_ids=room_ids,
        room_types=room_types,
        lesson_courses=lesson_courses,
        courses_by_id={c["id"]: c for c in courses},
        subjects_by_id=subjects_by_id,
        homeroom_index=homeroom_index,
        notes=notes,
    )


def inject_solution(converted: ConvertedProblem, lessons: list[dict]) -> None:
    """Write an earlier result onto the quickstart lessons.

    ``lessons`` is a list shaped like ``Timetable.lessons``, matched to courses by id. Pinned lessons keep their
    time; a course's other lessons take its other slots in (day, period) order, and lessons left over stay
    unassigned (-1). room_id is ignored: a lesson takes its class's home room, or the first free room of the
    type it needs.

    Raises ValueError on what `slots_by_course` refuses, and on more slots than a course has free lessons, as
    when a fixed lesson was moved.
    """
    table = converted.table
    room_count = len(converted.room_ids)
    assignment = table.assignment()  # already holds the pinned slotRooms
    by_course = slots_by_course(lessons, converted.slot_index, converted.courses_by_id)

    free_lessons: dict[str, list[int]] = {}
    used: set[tuple[int, int]] = set()  # (timeslot index, room index)
    for index, lesson in enumerate(table.lessons):
        course_id = converted.lesson_courses[index]
        if lesson.pinned:
            timeslot, room = divmod(assignment[index], room_count)
            used.add((timeslot, room))
            if timeslot in by_course.get(course_id, []):
                by_course[course_id].remove(timeslot)
        else:
            free_lessons.setdefault(course_id, []).append(index)

    for course_id, slots in by_course.items():
        indices = free_lessons.get(course_id, [])
        if len(slots) > len(indices):
            raise ValueError(
                f"[{course_id}] {len(slots)} slots besides its fixed ones, for {len(indices)} free lessons"
            )
        course = converted.courses_by_id[course_id]
        required = converted.subjects_by_id[course["subject_id"]].get("required_room_type")
        candidates = (
            [r for r, room_type in enumerate(converted.room_types) if room_type == required]
            if required is not None
            else [converted.homeroom_index[course["class_group_id"]]]
        )
        for index, timeslot in zip(indices, slots):
            room = next((r for r in candidates if (timeslot, r) not in used), candidates[0])
            used.add((timeslot, room))
            assignment[index] = timeslot * room_count + room
    table.set_assignment(assignment)


def _required_of(converted: ConvertedProblem, index: int) -> str | None:
    """The special-room type the lesson needs, or None."""
    course = converted.courses_by_id[converted.lesson_courses[index]]
    return converted.subjects_by_id[course["subject_id"]].get("required_room_type")


def _matched_special_rooms(converted: ConvertedProblem) -> dict[int, int | None]:
    """Lesson index -> room index for the placed lessons that need a special room; None where a time has more of
    them than rooms.
    """
    room_count = len(converted.room_ids)
    assignment = converted.table.assignment()
    rooms_of_type: dict[str, list[int]] = {}
    for room_index, room_type in enumerate(converted.room_types):
        if room_type != CLASS_ROOM_TYPE:
            rooms_of_type.setdefault(room_type, []).append(room_index)

    # The lessons that need a special room, by (timeslot, type).
    special: dict[tuple[int, str], list[int]] = {}
    for index, slot_room in enumerate(assignment):
        if slot_room < 0:
            continue
        required = _required_of(converted, index)
        if required is not None:
            special.setdefault((slot_room // room_count, required), []).append(index)

    matched: dict[int, int | None] = {}
    for (_, required), members in special.items():
        taken: set[int] = set()
        pending: list[int] = []
        for index in members:  # pass 1: keep a room of the right type it already has
            room_index = assignment[index] % room_count
            if converted.room_types[room_index] == required and room_index not in taken:
                matched[index] = room_index
                taken.add(room_index)
            else:
                pending.append(index)
        free = [r for r in rooms_of_type[required] if r not in taken]
        for index in pending:  # pass 2: re-match to free special rooms; report a shortage
            matched[index] = free.pop(0) if free else None
    return matched


def convert_solution(converted: ConvertedProblem, *, wall_time_seconds: float = 0.0) -> dict:
    """The solved `converted.table` as `Timetable` JSON (a dict), with every course's full teacher_ids.

    The engine can put a lesson outside the room type it needs, so the special rooms are matched again: a lesson
    in a room of the right type keeps it, the others take free ones. room_id is null for a lesson in the class's
    own room, and with a note when no special room was free.
    """
    table = converted.table
    score = table.score
    room_count = len(converted.room_ids)
    notes = list(converted.notes)
    assignment = table.assignment()

    repaired_room = _matched_special_rooms(converted)

    lessons_out: list[dict] = []
    for index, slot_room in enumerate(assignment):
        course = converted.courses_by_id[converted.lesson_courses[index]]
        if slot_room < 0:
            notes.append(f"{course['id']}: unassigned lessons left (search failure)")
            continue
        day, period = converted.timeslots[slot_room // room_count]

        room_id = None
        required = _required_of(converted, index)
        if required is not None:
            room_index = repaired_room[index]
            if room_index is not None:
                room_id = converted.room_ids[room_index]
            else:
                notes.append(f"{course['id']}: no free {required} room on day {day}, period {period}")
        lessons_out.append(
            {
                "course_id": course["id"],
                "class_group_id": course["class_group_id"],
                "subject_id": course["subject_id"],
                "teacher_ids": list(course["teacher_ids"]),
                "slot": {"day": day, "period": period},
                "room_id": room_id,
            }
        )

    # INFEASIBLE is not proven: it means hard violations are left. The best assignment is returned all the same.
    feasible = score.hard == 0
    if not feasible:
        notes.append(f"hard violations left: {score}")
    return {
        "status": "FEASIBLE" if feasible else "INFEASIBLE",
        "lessons": lessons_out,
        # Another unit than the canonical objective (see the soft-objective note).
        "objective_value": -score.soft,
        "best_objective_bound": None,
        "wall_time_seconds": wall_time_seconds,
        "penalties": {},
        "notes": notes,
    }
