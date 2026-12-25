"""Canonical `TimetableProblem` JSON (dict) <-> the compiled canonical domain (full parity).

Moves the canonical problem JSON of API_SPEC.md into the canonical C++
domain (the package's `Timetable`, `Lesson`, ...: `st::canon`). st::canon implements every hard and soft constraint of
the CP-SAT reference package (teacher_scheduling in
benchmarks/school-timetabling/cpsat) with validate.py's semantics and under the
same names, so through this conversion the engine backend honours every
canonical constraint as well — the approximate quickstart conversion lives in
`optimaru.school_timetabling.quickstart`.

Conversion rules
----------------
- Occupancy group: courses sharing a `parallel_group` form one merged group;
  every other course is a group of its own. A group becomes as many engine
  Lessons ("{key}#k") as its weekly periods; its teachers are the concatenated
  teacher_ids of the member courses (duplicates kept — a teacher taking two
  parallel sections at once then shows up as a hard clash), its special-room
  demand is the members' sum and its class occupancy is 1 (same as cpsat's
  Course.occupancy_key). parallel_groups_cost (parallel sections run
  together) holds by the merge itself.
- avoided_period_cost / non_preferred_period_cost (avoided/preferred periods
  per subject) count one unit per member course through
  Lesson.preference_units, matching validate.py's per-lesson counts exactly.
- `fixed_slots` -> pinned Lesson (fixed_slots_cost: the engine never moves it).
- `forbidden_slots` + class/teacher `unavailable` -> per-lesson allowed_slot
  table (disallowed_slot_cost, hard).
- `block_periods` >= 2 -> blockGroup on the group's last block_periods Lessons
  (block_adjacency_cost: consecutive periods on one day). Which fixed slots are pinned
  to those Lessons and which to the others is decided here (`_pin_positions`).
- `required_room_type` -> roomTypeDemand + roomCapacityByType
  (room_capacity_cost, hard). Concrete rooms are chosen afterwards by a greedy
  pass (convert_solution), as in cpsat — the constraint being hard, it always
  succeeds on a hard-0 solution.
- Per-teacher caps (max_periods_per_week/day, max_consecutive_periods),
  preferred_free_days and the per-course daily cap (max_periods_per_day) are
  all passed through.

Input errors (unknown subject/class/teacher/special room, a repeated id, a
course id that is also a parallel_group name, contradictory fixed times, ...)
raise ValueError — the same layer of failure as the canonical
pydantic validation (HTTP 422). A parallel group spanning different classes
cannot be expressed as a merge and also raises ValueError (by definition a
parallel group splits one class, so valid input never has one).
"""

from collections.abc import Mapping
from dataclasses import dataclass, field
from typing import Any

from .._constraint import EnterpriseConstraint, _check_knobs, refuse_enterprise_picks
from ._core import canon, constraint_info
from .constraints import default_weights

__all__ = [
    "ConvertedProblem",
    "OccupancyGroup",
    "convert_problem",
    "convert_solution",
    "inject_solution",
    "selection_weights",
]

# Constraint name -> its component default weight (kDefaultWeight), every constraint and the
# soft ones, in catalog order.
_DEFAULTS = {row.name: row.default_weight for row in constraint_info()}
_SOFT_DEFAULTS = default_weights()
# The fields of canon.ObjectiveWeights: the soft constraints a solve without constraints= can
# reweight. A soft component joins the catalog first and gets its field when it goes on by
# default (extending.md, step 5), so the fields may be fewer than the soft names, never other
# names: a field the catalog does not know is a misspelt binding.
_WEIGHT_FIELDS = frozenset(name for name, value in vars(canon.ObjectiveWeights).items() if isinstance(value, property))
if not _WEIGHT_FIELDS <= _SOFT_DEFAULTS.keys():
    raise RuntimeError(
        f"canon.ObjectiveWeights fields {sorted(_WEIGHT_FIELDS - _SOFT_DEFAULTS.keys())} "
        f"are not soft constraints of the catalog {list(_SOFT_DEFAULTS)}"
    )


def _soft_weights(weights: "canon.ObjectiveWeights | Mapping[str, float] | None" = None) -> dict[str, float]:
    """The weight of every soft constraint, keyed by name in catalog order.

    An `ObjectiveWeights` (None = the defaults) gives its field to each soft
    constraint that has one. A soft constraint without a field takes its
    component default weight, the one it is solved with and the value its field
    will have (`st_canonical_plugin_test` fails once that is not 0 while the full
    recompute does not count it). A mapping is a
    selection's weights: a soft constraint it leaves out weighs 0, and a key that
    is not a soft constraint raises ValueError."""
    if weights is None:
        weights = canon.ObjectiveWeights()
    if isinstance(weights, canon.ObjectiveWeights):
        return {
            name: getattr(weights, name) if name in _WEIGHT_FIELDS else default
            for name, default in _SOFT_DEFAULTS.items()
        }
    unknown = sorted(set(weights) - _SOFT_DEFAULTS.keys())
    if unknown:
        raise ValueError(f"unknown soft weight(s) {unknown}; the weights are keyed by {list(_SOFT_DEFAULTS)}")
    return {name: float(weights.get(name, 0.0)) for name in _SOFT_DEFAULTS}


def _default_solve_weights(weights: Mapping[str, Any]) -> "canon.ObjectiveWeights":
    """The `ObjectiveWeights` of a solve without constraints= for soft weights keyed by constraint name.

    The one rule for a request's ``weights`` and `models.ObjectiveWeightsModel.to_core()`. A
    name that is not a soft constraint raises ValueError. A field takes its value
    (`ObjectiveWeights` checks it). A soft constraint without a field is always
    solved at its default weight: its value is checked like any weight (a bool, NaN, infinity or a
    negative number raises), dropped at its default weight (so a full default dict
    passes), and any other value, which would be ignored, raises ValueError."""
    unknown = sorted(set(weights) - _SOFT_DEFAULTS.keys())
    if unknown:
        raise ValueError(f"unknown soft weight(s) {unknown}; the weights are keyed by {list(_SOFT_DEFAULTS)}")
    fixed = []
    for name, value in weights.items():
        if name in _WEIGHT_FIELDS:
            continue
        checked, _, _ = _check_knobs(name, value, None, 1.0)
        if checked != _SOFT_DEFAULTS[name]:
            fixed.append(name)
    if fixed:
        raise ValueError(f"{fixed} cannot be reweighted here (no ObjectiveWeights field); pick them with constraints=")
    return canon.ObjectiveWeights(**{name: value for name, value in weights.items() if name in _WEIGHT_FIELDS})


@dataclass
class OccupancyGroup:
    """One occupancy group spread over engine Lessons (a parallel group or a single course)."""

    key: str  # parallel_group name or course id
    course_ids: list[str]  # member courses (one unless it is a parallel group)
    class_group_id: str
    periods_per_week: int
    block_periods: int  # 0/1 = no block
    fixed: list[tuple[int, int]]  # sorted fixed (day, period)
    fixed_positions: list[int]  # the Lesson pinned to each of them, as its position in lesson_indices
    lesson_indices: list[int]  # engine lesson indices (from "#1" in order)
    block_fits: bool = True  # False: the fixed slots leave no consecutive periods for the block


@dataclass
class ConvertedProblem:
    """Result of convert_problem: the engine solution + the metadata the reverse conversion needs."""

    table: "canon.Timetable"
    timeslots: list[tuple[int, int]]  # slot index -> (day, period)
    slot_index: dict[tuple[int, int], int]  # (day, period) -> slot index
    groups: list[OccupancyGroup]
    courses_by_id: dict[str, dict]
    subjects_by_id: dict[str, dict]
    room_ids_by_type: dict[str, list[str]]  # room_type -> canonical room ids
    notes: list[str] = field(default_factory=list)


def _slot_key(slot: dict) -> tuple[int, int]:
    return (int(slot["day"]), int(slot["period"]))


def _slot_indices(slots: list[dict], slot_index: dict[tuple[int, int], int]) -> set[int]:
    """The slots of the calendar among ``slots``; the others are impossible anyway and ignored."""
    return {slot_index[key] for slot in slots if (key := _slot_key(slot)) in slot_index}


def _required_room_type(course: dict, subjects_by_id: dict[str, dict]) -> str | None:
    subject = subjects_by_id.get(course["subject_id"])
    if subject is None:
        raise ValueError(f"[{course['id']}] unknown subject: {course['subject_id']}")
    return subject.get("required_room_type")


def _period_mask(periods) -> int:
    """1-based periods -> 16-bit mask (periods outside the calendar are impossible and ignored)."""
    mask = 0
    for period in periods or ():
        if 1 <= int(period) <= 16:
            mask |= 1 << (int(period) - 1)
    return mask


def _pin_positions(
    fixed: list[tuple[int, int]], periods_per_week: int, block: int, usable: set[tuple[int, int]]
) -> list[int] | None:
    """Which Lesson of the group each fixed (day, period) is pinned to, as positions in the group.

    The block is the group's last ``block`` Lessons and a pin never moves to another Lesson, so
    the fixed slots that belong to the block have to be pinned there. A run of fixed slots as long
    as the block is the block (the last run, if there are several). Without one the fixed slots
    stay out of the block, as long as the other Lessons can hold them and the block has a place
    left. Otherwise the block takes the window with the most fixed slots (again the last one)
    that the free Lessons can complete at ``usable`` times. None: there is no such window, so no
    timetable that keeps these fixed slots has the block."""
    block = min(block, periods_per_week)
    if block < 2 or not fixed:
        return list(range(len(fixed)))
    taken = set(fixed)
    windows = [{(day, first + i) for i in range(block)} for day, first in sorted(usable, reverse=True)]
    windows = [w for w in windows if w <= usable and len(w - taken) <= periods_per_week - len(fixed)]
    in_block = max(windows, key=lambda w: len(w & taken), default=None)
    outside = periods_per_week - block
    if in_block is None and len(fixed) > outside:
        return None
    if in_block is None or (len(fixed) <= outside and not in_block <= taken and any(map(taken.isdisjoint, windows))):
        in_block = set()
    others, members = iter(range(outside)), iter(range(outside, periods_per_week))
    return [next(members if slot in in_block else others) for slot in fixed]


def _check_unique_ids(problem: dict) -> None:
    """Both converters key their tables by id: a repeated id would drop the first entry (its
    unavailable times and caps with it), and a repeated course id would merge the two."""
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


def _periods_per_day(problem: dict) -> dict[int, int]:
    return {int(day): int(count) for day, count in problem["calendar"]["periods_per_day"].items()}


def _timeslots(periods_per_day: dict[int, int]) -> list[tuple[int, int]]:
    """The calendar's (day, period) grid, in order."""
    return [(day, period) for day in sorted(periods_per_day) for period in range(1, periods_per_day[day] + 1)]


def _teacher_limits(teachers: list[dict], slot_index: dict[tuple[int, int], int]) -> tuple[list[set[int]], dict]:
    """The slots each teacher is unavailable at, and what the `Timetable` holds per teacher:
    its attributes for teacher_max_periods_cost, teacher_max_consecutive_periods_cost and
    teacher_free_day_cost."""
    blocked: list[set[int]] = []
    max_per_day: list[int] = []
    max_per_week: list[int] = []
    max_consecutive: list[int] = []
    free_day_mask: list[int] = []
    for teacher in teachers:
        blocked.append(_slot_indices(teacher.get("unavailable", []), slot_index))
        max_per_day.append(int(teacher.get("max_periods_per_day") or 6))
        weekly = teacher.get("max_periods_per_week")
        max_per_week.append(-1 if weekly is None else int(weekly))
        max_consecutive.append(int(teacher.get("max_consecutive_periods") or 4))
        free_day_mask.append(sum(1 << int(d) for d in set(teacher.get("preferred_free_days", []))))
    return blocked, {
        "teacher_max_per_day": max_per_day,
        "teacher_max_per_week": max_per_week,
        "teacher_max_consecutive": max_consecutive,
        "teacher_preferred_free_days": free_day_mask,
    }


def _courses_by_group(
    courses: list[dict], class_index: dict[str, int], teacher_index: dict[str, int]
) -> dict[str, list[dict]]:
    """The member courses of each occupancy group: a parallel_group is one, every other course is its own."""
    members_by_key: dict[str, list[dict]] = {}
    # A group is keyed by its parallel_group name, a lone course by its id: one key space.
    group_names = {c["parallel_group"] for c in courses if c.get("parallel_group")}
    for course in courses:
        if not course.get("parallel_group") and course["id"] in group_names:
            raise ValueError(f"[{course['id']}] the course id is also a parallel_group name: rename one")
        if course["class_group_id"] not in class_index:
            raise ValueError(f"[{course['id']}] unknown class: {course['class_group_id']}")
        for teacher_id in course["teacher_ids"]:
            if teacher_id not in teacher_index:
                raise ValueError(f"[{course['id']}] unknown teacher: {teacher_id}")
        key = course.get("parallel_group") or course["id"]
        members_by_key.setdefault(key, []).append(course)
    return members_by_key


def _check_same_shape(group_key: str, members: list[dict]) -> None:
    """Parallel sections are taught at the same times, so they agree on class, weekly periods and block."""
    if len({c["class_group_id"] for c in members}) > 1:
        raise ValueError(f"parallel group {group_key} spans different classes (a parallel group splits one class)")
    if len({int(c["periods_per_week"]) for c in members}) > 1:
        raise ValueError(f"parallel group {group_key} has differing weekly periods")
    if len({int(c.get("block_periods", 0)) for c in members}) > 1:
        raise ValueError(f"parallel group {group_key} has differing block periods")


def _fixed_slots(
    group_key: str, members: list[dict], slot_index: dict[tuple[int, int], int], allowed: list[bool]
) -> list[tuple[int, int]]:
    """The fixed (day, period)s of a group: the union over its members, sorted."""
    fixed = sorted({_slot_key(s) for c in members for s in c.get("fixed_slots", [])})
    for slot in fixed:
        if slot not in slot_index:
            raise ValueError(f"[{group_key}] fixed_slot not in the calendar: {slot}")
        if not allowed[slot_index[slot]]:
            # Same failure as cpsat _add_fixed_slots: a fixed time contradicts a forbidden/unavailable one.
            raise ValueError(f"[{group_key}] fixed time {slot} clashes with a forbidden/unavailable time")
    if len(fixed) > int(members[0]["periods_per_week"]):
        raise ValueError(f"group {group_key} has more fixed times than weekly periods")
    return fixed


def convert_problem(problem) -> ConvertedProblem:
    """Converts a canonical TimetableProblem into the compiled problem: ``converted.table``, a `Timetable`.

    ``problem`` is the dict of API_SPEC.md's shape or a `models.TimetableProblemModel`.
    `solve` solves ``converted.table`` in place and `convert_solution` reads the result
    back into the canonical Timetable JSON."""
    if hasattr(problem, "model_dump"):
        problem = problem.model_dump(mode="json", exclude_none=True)
    periods_per_day = _periods_per_day(problem)
    if max(periods_per_day.values()) > 16 or max(periods_per_day) > 7:
        # st::canon is designed around bitmasks of periods <= 16, weekdays < 8 (prepare rejects more).
        raise ValueError("the calendar exceeds the engine limits (periods <= 16, weekday index < 8)")
    timeslots = _timeslots(periods_per_day)
    slot_index = {slot: i for i, slot in enumerate(timeslots)}

    _check_unique_ids(problem)

    subjects_by_id = {s["id"]: s for s in problem["subjects"]}
    class_groups = list(problem["class_groups"])
    class_index = {cg["id"]: i for i, cg in enumerate(class_groups)}
    teachers = list(problem.get("teachers", []))
    teacher_index = {t["id"]: i for i, t in enumerate(teachers)}
    courses = list(problem["courses"])
    courses_by_id = {c["id"]: c for c in courses}

    # Special-room types -> dense index, room counts (room_capacity_cost).
    needed_types = sorted({rt for c in courses if (rt := _required_room_type(c, subjects_by_id)) is not None})
    room_ids_by_type: dict[str, list[str]] = {}
    for room in problem.get("rooms", []):
        room_ids_by_type.setdefault(room["room_type"], []).append(room["id"])
    for room_type in needed_types:
        if not room_ids_by_type.get(room_type):
            raise ValueError(f"no room of the required type: {room_type}")

    teacher_blocked, teacher_limits = _teacher_limits(teachers, slot_index)
    class_blocked = [_slot_indices(cg.get("unavailable", []), slot_index) for cg in class_groups]

    lessons: list[canon.Lesson] = []
    groups: list[OccupancyGroup] = []
    daily_limits: list[int] = []
    block_group_count = 0
    for group_key, members in _courses_by_group(courses, class_index, teacher_index).items():
        _check_same_shape(group_key, members)
        class_id = members[0]["class_group_id"]
        ppw = int(members[0]["periods_per_week"])
        block = int(members[0].get("block_periods", 0))

        # Teachers: concatenated member teacher_ids (duplicates kept — see the docstring above).
        group_teachers = [teacher_index[t] for c in members for t in c["teacher_ids"]]

        # Special-room demand: the members' sum (room_capacity_cost).
        room_types = [_required_room_type(course, subjects_by_id) for course in members]
        demand = [room_types.count(room_type) for room_type in needed_types]

        # allowed_slot: removes the union of forbidden/unavailable times (disallowed_slot_cost). Same as
        # cpsat's _course_allowed_slots + the intersection over parallel sections.
        blocked: set[int] = set(class_blocked[class_index[class_id]])
        for course in members:
            blocked |= _slot_indices(course.get("forbidden_slots", []), slot_index)
            for teacher_id in course["teacher_ids"]:
                blocked |= teacher_blocked[teacher_index[teacher_id]]
        allowed = [i not in blocked for i in range(len(timeslots))]
        fixed = _fixed_slots(group_key, members, slot_index, allowed)

        # course_max_periods_per_day_cost: minimum over members of the effective daily cap
        # (max(own cap, block size)). A merged group places the same count per day for every member, so
        # the minimum is the whole condition.
        daily_limits.append(min(max(int(c.get("max_periods_per_day", 1)), block) for c in members))

        # avoided/non-preferred periods: one (avoided, preferred) mask unit per member subject.
        units = []
        for course in members:
            subject = subjects_by_id[course["subject_id"]]
            units.append((_period_mask(subject.get("avoided_periods")), _period_mask(subject.get("preferred_periods"))))

        block_group = block_group_count if block >= 2 else -1
        if block >= 2:
            block_group_count += 1

        positions = _pin_positions(fixed, ppw, block, {slot for slot, ok in zip(timeslots, allowed) if ok})
        block_fits = positions is not None
        if positions is None:  # any Lessons do: block_adjacency_cost stays above 0
            positions = list(range(len(fixed)))
        pinned_slot = dict(zip(positions, fixed))

        lesson_indices = []
        for k in range(ppw):
            lesson = canon.Lesson(
                f"{group_key}#{k + 1}",
                class_index[class_id],
                len(groups),
                group_teachers,
                room_type_demand=list(demand),
            )
            lesson.allowed_slot = allowed
            lesson.preference_units = units
            if k in pinned_slot:
                lesson.pinned = True
                lesson.slot = slot_index[pinned_slot[k]]
            if block_group >= 0 and k >= ppw - block:
                lesson.block_group = block_group
            lesson_indices.append(len(lessons))
            lessons.append(lesson)

        groups.append(
            OccupancyGroup(
                key=group_key,
                course_ids=[c["id"] for c in members],
                class_group_id=class_id,
                periods_per_week=ppw,
                block_periods=block,
                fixed=fixed,
                fixed_positions=positions,
                lesson_indices=lesson_indices,
                block_fits=block_fits,
            )
        )

    table = canon.Timetable([day for day, _ in timeslots], [period for _, period in timeslots], lessons)
    table.teacher_count = len(teachers)
    table.class_count = len(class_groups)
    table.room_capacity_by_type = [len(room_ids_by_type[rt]) for rt in needed_types]
    for name, per_teacher in teacher_limits.items():
        setattr(table, name, per_teacher)
    table.course_daily_limit = daily_limits
    table.teacher_ids = [t["id"] for t in teachers]
    table.class_ids = [cg["id"] for cg in class_groups]
    table.course_subject_ids = [[courses_by_id[c]["subject_id"] for c in group.course_ids] for group in groups]
    table.course_ids = [list(group.course_ids) for group in groups]

    return ConvertedProblem(
        table=table,
        timeslots=timeslots,
        slot_index=slot_index,
        groups=groups,
        courses_by_id=courses_by_id,
        subjects_by_id=subjects_by_id,
        room_ids_by_type=room_ids_by_type,
    )


def slots_by_course(
    lessons: list[dict], slot_index: dict[tuple[int, int], int], courses_by_id: dict[str, dict]
) -> dict[str, list[int]]:
    """Reads a canonical `Timetable.lessons` list into course id -> sorted slot indices.

    Raises ValueError on a malformed entry, an unknown course, a slot outside the
    calendar, or a course given twice at the same time.
    """
    by_course: dict[str, list[int]] = {}
    for lesson in lessons:
        try:
            course_id, key = lesson["course_id"], _slot_key(lesson["slot"])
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


def _group_pool(group: OccupancyGroup, by_course: dict[str, list[int]]) -> list[int]:
    """The slots of one occupancy group. Its parallel sections share one set of
    Lessons, so they cannot differ: a section may leave slots out (a partial
    solution), but no section may hold a slot the fullest one lacks."""
    sections = sorted((by_course.get(course_id, []) for course_id in group.course_ids), key=len)
    pool = sections[-1]
    if any(not set(section) <= set(pool) for section in sections):
        raise ValueError(f"parallel group {group.key}: its courses are at different times")
    return list(pool)


def inject_solution(converted: ConvertedProblem, lessons: list[dict]) -> None:
    """Injects a canonical assignment produced by an external backend (cpsat, ...) into the engine lesson slots.

    ``lessons`` is a list of dicts shaped like canonical `Timetable.lessons`
    (course_id + slot; room_id is ignored, `convert_solution` recomputes it).
    Lessons are matched to courses by id. Pinned Lessons get their own fixed
    slot, blockGroup Lessons a consecutive window on one day (guaranteed to
    exist by block_adjacency_cost when the input solution is valid), and the
    rest are assigned in
    (day, period) order. Used both for the parity check and for warm starts.

    A course may hold fewer slots than its weekly periods: the Lessons left
    over stay unassigned (-1) for construction to place. Raises ValueError on
    what `slots_by_course` refuses, on parallel sections at different times,
    and on more slots than a course has free Lessons, which is also what a
    solution moving a fixed lesson comes to. A time the course may not use
    (`allowed_slot`) is accepted: it scores as a hard violation the search can
    still repair, so an INFEASIBLE result can be resumed.
    """
    slot_index = converted.slot_index
    by_course = slots_by_course(lessons, slot_index, converted.courses_by_id)

    assignment = converted.table.assignment()  # already holds the pinned slots
    for group in converted.groups:
        pool = _group_pool(group, by_course)
        n = len(group.lesson_indices)
        placed: dict[int, int] = {}  # position within the group -> slot

        # 1) pinned: their own fixed slot.
        for k, slot in zip(group.fixed_positions, group.fixed):
            placed[k] = slot_index[slot]
            if placed[k] in pool:
                pool.remove(placed[k])
        if len(pool) > n - len(group.fixed):
            raise ValueError(
                f"[{group.key}] {len(pool)} slots besides its fixed ones, for {n - len(group.fixed)} free lessons"
            )

        # 2) blockGroup (the last block_periods): a consecutive window on one day.
        block = group.block_periods if group.block_periods >= 2 else 0
        block_positions = [k for k in range(n) if block and k >= n - block]
        unpinned_block = [k for k in block_positions if k not in placed]
        if unpinned_block:
            pinned_slots = {placed[k] for k in block_positions if k in placed}
            window = _find_block_window(converted, pool, pinned_slots, block)
            if window is not None:
                free_window = sorted(s for s in window if s not in pinned_slots)
                for k, slot in zip(unpinned_block, free_window):
                    placed[k] = slot
                    pool.remove(slot)
            # No window (the input already violates block_adjacency_cost): leave it to the
            # remaining assignment below.

        # 3) the rest: in sorted order. Missing slots (an under-filled solution) stay unassigned (-1).
        rest = [k for k in range(n) if k not in placed]
        for k, slot in zip(rest, pool):
            placed[k] = slot
        for k in range(n):
            assignment[group.lesson_indices[k]] = placed.get(k, -1)

    converted.table.set_assignment(assignment)


def _find_block_window(
    converted: ConvertedProblem, pool: list[int], pinned_slots: set[int], size: int
) -> list[int] | None:
    """Finds a window of consecutive periods on one day (slot indices, of the
    given size) inside pool ∪ pinned_slots that contains every pinned slot."""
    candidates = set(pool) | pinned_slots
    by_day: dict[int, dict[int, int]] = {}
    for slot in candidates:
        day, period = converted.timeslots[slot]
        by_day.setdefault(day, {})[period] = slot
    for day in sorted(by_day):
        periods = by_day[day]
        for start in range(1, max(periods) - size + 2):
            if not all(p in periods for p in range(start, start + size)):
                continue
            window = [periods[p] for p in range(start, start + size)]
            if pinned_slots <= set(window):
                return window
    return None


def selection_weights(constraints) -> tuple[dict[str, float], float | None]:
    """What a selection weighs in a result: (soft weight by constraint name, unassigned-lesson weight).

    Each pick's ``weight=None`` is its component's default weight (the C++
    kDefaultWeight, `constraint_info()`), as in a solve without constraints. A picked soft constraint
    takes its effective weight, the sum of them for one picked several times (exactly
    their linear contribution, ``w1 * c + w2 * c``), and one left out 0. Like a pick's
    exponent, an offset / clip shapes the search score only; ``constraints.score(
    constraint_costs(table, picks), picks)`` is the exact score of the selection.

    The second value is a float only for a selection that demotes every instance of
    `unassigned_lessons_cost` to soft (the sum of their effective weights) or leaves it
    out altogether (0.0), and None while one instance stays hard: it tells
    `convert_solution` whether unassigned lessons may remain in the result and what
    each one costs.
    """
    report = dict.fromkeys(_SOFT_DEFAULTS, 0.0)  # soft terms missing from the selection are 0
    unassigned_weight: float | None = 0.0  # without the constraint, unassigned lessons are free
    # An Enterprise pick this build does not score is refused, as a local solve refuses it.
    constraints = list(constraints)  # read twice below; a generator would be used up
    refuse_enterprise_picks(constraints)
    for spec in constraints:
        default = _DEFAULTS[spec.name] if spec.name in _DEFAULTS else spec.default_weight  # a scored Enterprise pick
        weight = default if spec.weight is None else float(spec.weight)
        if spec.name in report:
            report[spec.name] += weight  # a repeated soft pick: the instances add up
        if spec.name == "unassigned_lessons_cost":
            # Hard means unassigned lessons cannot occur (the engine does not enable the moves
            # either); one hard instance is enough.
            if spec.level != "soft":
                unassigned_weight = None
            elif unassigned_weight is not None:
                unassigned_weight += weight
    return report, unassigned_weight


def _unfold_lessons(
    converted: ConvertedProblem, partial: bool, notes: list[str]
) -> tuple[list[dict], dict[tuple[str, int], list[int]]]:
    """The placed lessons in canonical form, one per member course and still without rooms, and which of
    them (by their place in the list) need a special room: (room_type, slot) -> places."""
    assignment = converted.table.assignment()
    lessons_out: list[dict] = []
    special: dict[tuple[str, int], list[int]] = {}  # (room_type, slot) -> output indices
    for group in converted.groups:
        for lesson_index in group.lesson_indices:
            slot = assignment[lesson_index]
            if slot < 0:
                if not partial:
                    notes.append(f"{group.key}: unassigned lessons left (search failure)")
                continue
            day, period = converted.timeslots[slot]
            for course_id in group.course_ids:
                course = converted.courses_by_id[course_id]
                room_type = converted.subjects_by_id[course["subject_id"]].get("required_room_type")
                if room_type is not None:
                    special.setdefault((room_type, slot), []).append(len(lessons_out))
                lessons_out.append(
                    {
                        "course_id": course_id,
                        "class_group_id": course["class_group_id"],
                        "subject_id": course["subject_id"],
                        "teacher_ids": list(course["teacher_ids"]),
                        "slot": {"day": day, "period": period},
                        "room_id": None,
                    }
                )
    return lessons_out, special


def _assign_rooms(
    converted: ConvertedProblem, lessons_out: list[dict], special: dict[tuple[str, int], list[int]], notes: list[str]
) -> None:
    """Fills in the special rooms, by the same greedy rule as cpsat's rooms.assign_rooms."""
    preferred: dict[str, str] = {}  # the room a course used last
    for (room_type, slot), indices in sorted(special.items(), key=lambda kv: (kv[0][0], kv[0][1])):
        remaining = sorted(indices, key=lambda i: lessons_out[i]["course_id"])
        free = list(converted.room_ids_by_type[room_type])
        for index in list(remaining):  # pass 1: keep the previous room when it is free
            room_id = preferred.get(lessons_out[index]["course_id"])
            if room_id in free:
                free.remove(room_id)
                remaining.remove(index)
                lessons_out[index]["room_id"] = room_id
        for index in remaining:  # pass 2: free rooms in order; short only on a solution violating room capacity
            if free:
                room_id = free.pop(0)
                preferred[lessons_out[index]["course_id"]] = room_id
                lessons_out[index]["room_id"] = room_id
            else:
                day, period = converted.timeslots[slot]
                notes.append(
                    f"{lessons_out[index]['course_id']}: no special room ({room_type}) "
                    f"(day {day} period {period}) — the solution still has hard violations"
                )


def convert_solution(
    converted: ConvertedProblem,
    *,
    wall_time_seconds: float = 0.0,
    weights: "canon.ObjectiveWeights | Mapping[str, float] | None" = None,
    constraints=None,
) -> dict:
    """Turns the engine assignment (the slots of `converted.table`) back into a
    canonical Timetable JSON (dict). Merged groups unfold into one canonical
    lesson per member course, and teacher_ids get each source course's full
    tuple back.

    Special rooms: the same greedy pass as cpsat's rooms.assign_rooms — per
    (type, time) keep the room a course used before, otherwise take free rooms
    in order. room_capacity_cost being hard, it always succeeds on a hard-0
    solution; only a solution with hard violations left (INFEASIBLE) can report
    room_id=null plus a note.

    penalties are the raw soft costs of the canonical rescore
    (`constraint_costs`), keyed by the soft constraint names
    (teacher_gap_cost ... non_preferred_period_cost; the same meaning as
    validate.py's compute_penalties); objective_value is their sum weighted by
    ``weights`` — the same unit as the cpsat backend. ``weights`` is a
    `ObjectiveWeights` (None = the default weights; a soft constraint it
    has no field for counts at its component default weight), or a dict of soft
    weights keyed by constraint name (a name left out counts 0). status follows
    the hard rescore at the components' default weights.

    ``constraints`` is the selection the table was solved with (`solve(constraints=...)`),
    or None for the default constraints. With it, objective_value weighs each soft constraint as the
    selection does (`selection_weights`) and ``weights`` must be None. A selection that
    demotes unassigned_lessons_cost to soft (partial timetabling) makes unassigned periods
    **a result, not a search failure**: they leave the hard total (status is decided by the
    other hard constraints only), the unfilled periods appear in penalties as
    ``unassigned_lessons_cost``, and they add that constraint's weight times to
    objective_value — the same unit as cpsat's relaxed mode. A picked Enterprise constraint
    (only a build that scores it gets this far) counts at the pick's weight: hard in the hard
    total, soft in penalties (its raw cost, rounded) and objective_value."""
    unassigned_weight = None
    enterprise = []
    if constraints is not None:
        if weights is not None:
            raise ValueError("give weights (for the default constraints) or constraints (a selection), not both")
        constraints = list(constraints)  # read twice: a generator would be used up
        weights, unassigned_weight = selection_weights(constraints)
        # Only a build that scores them gets here with one (selection_weights refuses them otherwise).
        enterprise = [spec for spec in constraints if isinstance(spec, EnterpriseConstraint)]
    table = converted.table
    costs = canon.constraint_costs(table)  # the default set: raw costs at the default weights
    raw = {name: sum(entry["costs"]) for name, entry in costs.items()}
    unassigned = int(raw["unassigned_lessons_cost"])
    # The default constraint set registers no medium level (and this domain has
    # no medium fold), so every entry is "hard" or "soft"; a test pins that.
    hard_total = round(sum(entry["weight"] * raw[name] for name, entry in costs.items() if entry["level"] == "hard"))
    partial = unassigned_weight is not None
    # In partial timetabling unassigned_lessons_cost is not hard: unassigned lessons are the
    # model's choice and must not make the status INFEASIBLE (cpsat's relaxed mode reports
    # OPTIMAL/FEASIBLE).
    if partial:
        hard_total -= round(costs["unassigned_lessons_cost"]["weight"] * unassigned)
    # Picked Enterprise constraints: their raw costs as the picks weigh them, hard ones in the
    # hard total, soft ones in penalties and objective_value under their (pick-keyed) names.
    extra = canon.constraint_costs(table, enterprise) if enterprise else {}
    for entry in extra.values():
        if entry["level"] != "soft":
            hard_total += round(entry["weight"] * sum(entry["costs"]))
    notes: list[str] = list(converted.notes)
    lessons_out, special = _unfold_lessons(converted, partial, notes)
    _assign_rooms(converted, lessons_out, special, notes)

    # Hard 0 is FEASIBLE; hard violations left at the time limit are reported as
    # INFEASIBLE (not proven — local search proves neither optimality nor
    # infeasibility). The best assignment is still returned, explained in notes.
    feasible = hard_total == 0
    if not feasible:
        notes += [
            f"{group.key}: its fixed_slots leave no {group.block_periods} consecutive periods for its block"
            for group in converted.groups
            if not group.block_fits
        ]
        notes.append(f"hard violations left: {hard_total}")
    soft_weights = _soft_weights(weights)
    soft_names = [name for name, entry in costs.items() if entry["level"] == "soft"]
    penalties = {name: int(raw[name]) for name in soft_names}
    objective = float(sum(soft_weights[name] * penalties[name] for name in soft_names))
    for key, entry in extra.items():
        if entry["level"] == "soft":
            value = sum(entry["costs"])
            penalties[key] = round(value)
            objective += entry["weight"] * value
    if unassigned_weight is not None:
        # The unfilled periods are the penalty term, in cpsat's relaxed-mode unit.
        penalties["unassigned_lessons_cost"] = unassigned
        objective += unassigned_weight * unassigned
        if unassigned:
            notes.append(
                f"{unassigned} periods unassigned (unassigned_lessons_cost relaxed — the rest is a partial solution)"
            )
    return {
        "status": "FEASIBLE" if feasible else "INFEASIBLE",
        "lessons": lessons_out,
        "objective_value": objective,
        "best_objective_bound": None,
        "wall_time_seconds": wall_time_seconds,
        "penalties": penalties,
        "notes": notes,
    }
