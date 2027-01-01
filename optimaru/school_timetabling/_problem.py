"""Reading a `TimetableProblem` dict, for the canonical and the quickstart model."""

__all__ = [
    "check_unique_ids",
    "read_periods_per_day",
    "required_room_type",
    "slot_indices",
    "slot_key",
    "slots_by_course",
    "timeslots_of",
]


def check_unique_ids(problem: dict) -> None:
    """Refuse repeated ids: the tables are keyed by id, so one entry would replace the other."""
    for label, items in (
        ("subject", problem["subjects"]),
        ("teacher", problem.get("teachers", [])),
        ("class", problem["class_groups"]),
        ("room", problem.get("rooms", [])),
        ("course", problem["courses"]),
    ):
        ids = [item["id"] for item in items]
        duplicates = sorted({i for i in ids if ids.count(i) > 1})
        if duplicates:
            raise ValueError(f"duplicate {label} ids: {duplicates}")


def read_periods_per_day(problem: dict) -> dict[int, int]:
    return {int(day): int(count) for day, count in problem["calendar"]["periods_per_day"].items()}


def timeslots_of(periods_per_day: dict[int, int]) -> list[tuple[int, int]]:
    """The calendar's (day, period) grid, in order."""
    return [(day, period) for day in sorted(periods_per_day) for period in range(1, periods_per_day[day] + 1)]


def slot_key(slot: dict) -> tuple[int, int]:
    return (int(slot["day"]), int(slot["period"]))


def slot_indices(slots: list[dict], slot_index: dict[tuple[int, int], int]) -> set[int]:
    """The slot indices of ``slots``; those outside the calendar are ignored."""
    return {slot_index[key] for slot in slots if (key := slot_key(slot)) in slot_index}


def required_room_type(course: dict, subjects_by_id: dict[str, dict]) -> str | None:
    subject = subjects_by_id.get(course["subject_id"])
    if subject is None:
        raise ValueError(f"[{course['id']}] unknown subject: {course['subject_id']}")
    return subject.get("required_room_type")


def slots_by_course(
    lessons: list[dict], slot_index: dict[tuple[int, int], int], courses_by_id: dict[str, dict]
) -> dict[str, list[int]]:
    """Course id -> sorted slot indices, from a list shaped like ``Timetable.lessons``.

    Raises ValueError for a malformed entry, an unknown course, a slot outside the calendar, or a course given
    twice at the same time.
    """
    by_course: dict[str, list[int]] = {}
    for lesson in lessons:
        try:
            course_id, key = lesson["course_id"], slot_key(lesson["slot"])
        except (KeyError, TypeError, ValueError) as exc:
            raise ValueError(f"malformed lesson: {lesson!r}") from exc
        if course_id not in courses_by_id:
            raise ValueError(f"unknown course: {course_id}")
        if key not in slot_index:
            raise ValueError(f"[{course_id}] slot not in the calendar: {key}")
        slots = by_course.setdefault(course_id, [])
        if slot_index[key] in slots:
            raise ValueError(f"[{course_id}] appears twice at {key}")
        slots.append(slot_index[key])
    return {course_id: sorted(slots) for course_id, slots in by_course.items()}
