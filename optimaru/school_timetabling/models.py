"""School timetabling in pydantic: the request, its problem and its result, as JSON.

A `TimetableRequest` is the problem (`TimetableProblemModel`) with the settings of one solve; `solve_request`
turns it into a `TimetableResultModel`::

    from optimaru.school_timetabling.models import TimetableRequest, solve_request

    request = TimetableRequest(model_input=problem, time_limit_seconds=10)
    result = solve_request(request)
    again = solve_request(with_initial_solution(request, result))   # resume from it

`SolveConfig` is `SolverConfig` as JSON. The model of a quickstart `Timetable` is `quickstart.TimetableModel`.
"""

import time
from typing import Any, Literal

from pydantic import BaseModel, ConfigDict, Field, create_model

from .. import _api
from .._constraint import ParameterUse, is_set
from .._models import SolveConfigBase, SolveRequest, StrictModel, apply_solver_parameters, move_libraries_of
from .._solve import DisruptionReport, check_parameters, disruption_report
from . import _core, convert, quickstart
from ._selection import check_selection_weights, default_solve_weights, picks_only
from .constraints import DisruptionCost, default_weights, get_constraints, soft_specs

__all__ = [
    "CalendarModel",
    "ClassGroupModel",
    "ClassroomModel",
    "CourseModel",
    "ObjectiveWeightsModel",
    "ScheduledLessonModel",
    "SlotModel",
    "SolveConfig",
    "SubjectModel",
    "TeacherModel",
    "TimetableProblemModel",
    "TimetableRequest",
    "TimetableResultModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class _ObjectiveWeightsBase(StrictModel):
    """The base of `ObjectiveWeightsModel`, whose fields come from the constraint catalog."""

    def to_core(self) -> "_core.canon.ObjectiveWeights":
        # A soft constraint in the catalog without a field in ObjectiveWeights is dropped at its default weight
        # and refused at any other, as in a request's ``weights``.
        return default_solve_weights(self.model_dump())


#: The fields of `ObjectiveWeightsModel`: names and defaults from the soft rows of `constraint_info()`,
#: descriptions from the specs. A new soft component gets its field here by itself.
_objective_weight_fields: dict[str, Any | tuple[Any, Any]] = {
    spec.name: (
        float,
        Field(default=default_weights()[spec.name], ge=0, allow_inf_nan=False, description=spec.label_en),
    )
    for spec in soft_specs()
}

_create_model: Any = create_model
ObjectiveWeightsModel = _create_model(
    "ObjectiveWeightsModel",
    __base__=_ObjectiveWeightsBase,
    __doc__=(
        "Soft weights of a solve without constraints= (`ObjectiveWeights`, `SolverConfig.cost.weights`), keyed by the "
        "soft constraint names. The fields are generated from the soft rows of `constraint_info()`."
    ),
    **_objective_weight_fields,
)


class CostGroup(StrictModel):
    """``config.cost`` of canonical mode: the soft weights of a solve without constraints=."""

    weights: ObjectiveWeightsModel = Field(default_factory=ObjectiveWeightsModel)


class SolveConfig(SolveConfigBase):
    """`SolverConfig` as JSON (`to_core()`), and `quickstart.SolverConfig` (`to_quickstart()`).

    ``cost.weights`` are the soft weights of a solve without constraints=, by constraint name; the quickstart
    config has none. ``acceptance.late_acceptance_size`` 0 is ``clamp(4 * lesson count, 400, 3200)`` on the
    canonical model and ``clamp(8 * lesson count, 400, 3200)`` on the quickstart one.
    """

    cost: CostGroup = Field(default_factory=lambda: CostGroup())

    def to_core(self) -> "_core.canon.SolverConfig":
        """The `SolverConfig` with its soft weights."""
        cfg = self._apply_to(_core.canon.SolverConfig())
        cfg.cost.weights = self.cost.weights.to_core()
        return cfg

    def to_quickstart(self) -> "_core.SolverConfig":
        """The `quickstart.SolverConfig`; the soft weights are ignored."""
        return self._apply_to(_core.SolverConfig())


# The canonical problem and its result, the dicts of `convert_problem` and `convert_solution` as models. They
# check field bounds only; `convert_problem` checks references and the calendar limits.


class SlotModel(StrictModel):
    """One cell of the week: a weekday (0 = Monday) and a period from 1."""

    day: int = Field(ge=0, le=7, description="The weekday, 0 for Monday.")
    period: int = Field(ge=1, description="The period of the day, 1 for the first.")


class CalendarModel(StrictModel):
    """Periods per weekday (0 = Monday); days may differ in length."""

    periods_per_day: dict[int, int] = Field(
        min_length=1, description="How many periods each weekday has, by weekday (0 for Monday)."
    )


class SubjectModel(StrictModel):
    id: str = Field(description="Id of the subject.")
    name: str = Field(description="A name for people to read; no solve reads it.")
    required_room_type: str | None = Field(
        default=None, description="The special room type it needs; None is the class's own room."
    )
    preferred_periods: list[int] = Field(
        default_factory=list, description="Periods it prefers; empty is no preference."
    )
    avoided_periods: list[int] = Field(default_factory=list, description="Periods it avoids.")


class TeacherModel(StrictModel):
    id: str = Field(description="Id of the teacher.")
    name: str = Field(description="A name for people to read; no solve reads it.")
    subject_ids: list[str] = Field(default_factory=list, description="Subjects the teacher may teach; empty is any.")
    unavailable: list[SlotModel] = Field(default_factory=list, description="Slots the teacher cannot teach in.")
    max_periods_per_week: int | None = Field(
        default=None, ge=0, description="Most periods the teacher teaches in the week; None is no limit."
    )
    max_periods_per_day: int = Field(default=6, ge=1, description="Most periods the teacher teaches on one day.")
    max_consecutive_periods: int = Field(default=4, ge=1, description="Most periods in a row without a break.")
    preferred_free_days: list[int] = Field(default_factory=list, description="Weekdays the teacher would like free.")
    homeroom_class_id: str | None = Field(
        default=None, description="The class group the teacher is homeroom teacher of."
    )


class ClassGroupModel(StrictModel):
    id: str = Field(description="Id of the class group.")
    name: str = Field(description="A name for people to read; no solve reads it.")
    grade: int = Field(ge=1, description="The grade the class is in. Information only: no solve reads it.")
    unavailable: list[SlotModel] = Field(default_factory=list, description="Slots the class cannot have lessons in.")


class ClassroomModel(StrictModel):
    """A special room. `room_type` is what a subject's `required_room_type` names."""

    id: str = Field(description="Id of the room.")
    name: str = Field(description="A name for people to read; no solve reads it.")
    room_type: str = Field(
        description="What kind of room it is, such as `gym`: a subject asks for it by `required_room_type`."
    )


class CourseModel(StrictModel):
    """What is placed: a class group, a subject, its teachers and the periods per week."""

    id: str = Field(description="Id of the course.")
    class_group_id: str = Field(description="Id of the class group that is taught.")
    subject_id: str = Field(description="Id of the subject.")
    teacher_ids: list[str] = Field(min_length=1, description="Two or more teach together.")
    periods_per_week: int = Field(ge=1, description="How many lessons the course has in the week.")
    block_periods: int = Field(default=0, ge=0, description="Periods to place in a row; 0 or 1 is no block.")
    max_periods_per_day: int = Field(default=1, ge=1, description="Most periods of this course on one day.")
    fixed_slots: list[SlotModel] = Field(default_factory=list, description="Slots the course must be in.")
    forbidden_slots: list[SlotModel] = Field(default_factory=list, description="Slots the course may not be in.")
    parallel_group: str | None = Field(
        default=None, description="Courses that share this value run at the same times (a class split into sections)."
    )


class TimetableProblemModel(StrictModel):
    """The problem of a `TimetableRequest`: the `TimetableProblem` dict as a model."""

    calendar: CalendarModel = Field(description="The slots of the week.")
    subjects: list[SubjectModel] = Field(description="The subjects.")
    teachers: list[TeacherModel] = Field(description="The teachers.")
    class_groups: list[ClassGroupModel] = Field(description="The class groups.")
    rooms: list[ClassroomModel] = Field(
        default_factory=list,
        description="The special rooms only. A lesson whose subject asks for none is in the class's own room.",
    )
    courses: list[CourseModel] = Field(
        description="What is taught to whom, by whom and how often. The solve finds the slots."
    )


# The parameters that act only through a cost: (field, default, the costs that read it), per part of the
# problem. fixed_slots and parallel_group are not here: the engine pins and merges them, whatever the
# constraints.
_TEACHER_COSTS = (
    ("unavailable", [], ("disallowed_slot_cost",)),
    ("max_periods_per_week", None, ("teacher_max_periods_cost",)),
    ("max_periods_per_day", 6, ("teacher_max_periods_cost",)),
    ("max_consecutive_periods", 4, ("teacher_max_consecutive_periods_cost",)),
    ("preferred_free_days", [], ("teacher_free_day_cost",)),
)
_CLASS_COSTS = (("unavailable", [], ("disallowed_slot_cost",)),)
# required_room_type is not here: the room assignment after the solve reads it too.
_SUBJECT_COSTS = (
    ("avoided_periods", [], ("avoided_period_cost",)),
    ("preferred_periods", [], ("non_preferred_period_cost",)),
)
_COURSE_COSTS = (
    ("forbidden_slots", [], ("disallowed_slot_cost",)),
    ("max_periods_per_day", 1, ("course_max_periods_per_day_cost",)),
)


def parameter_uses(problem: "TimetableProblemModel | dict") -> list[ParameterUse]:
    """The parameters `problem` (a model or its dict) sets that act only through a cost (docs/input-fields.md). A
    selection without any of their costs is refused.
    """
    if isinstance(problem, BaseModel):
        problem = problem.model_dump(mode="json")
    uses = []
    parts = (
        ("teacher", problem.get("teachers", []), _TEACHER_COSTS),
        ("class group", problem.get("class_groups", []), _CLASS_COSTS),
        ("subject", problem.get("subjects", []), _SUBJECT_COSTS),
        ("course", problem.get("courses", []), _COURSE_COSTS),
    )
    for kind, items, table in parts:
        for item in items:
            for field, default, costs in table:
                value = item.get(field)
                # Missing, None, or 0 where the default is a number means the default, as convert.py reads them
                # (`or 6`, `or 4`, `or 1`). Keep the two in step.
                if value is None or (not value and isinstance(default, int)):
                    value = default
                if is_set(value, default):
                    uses.append(ParameterUse(f"{kind} {item.get('id')}", field, default, costs))
    for course in problem.get("courses", []):
        if int(course.get("block_periods") or 0) > 1:
            uses.append(ParameterUse(f"course {course.get('id')}", "block_periods", 0, ("block_adjacency_cost",)))
    return uses


class ScheduledLessonModel(StrictModel):
    """One placed period of a course."""

    course_id: str = Field(description="Id of the course.")
    class_group_id: str = Field(description="Id of the class group.")
    subject_id: str = Field(description="Id of the subject.")
    teacher_ids: list[str] = Field(description="Ids of the teachers.")
    slot: SlotModel = Field(description="When the lesson is.")
    room_id: str | None = Field(
        default=None,
        description=(
            "Id of the special room; None is the class's own room, or that no special room was free (`notes` says so)."
        ),
    )


class TimetableResultModel(StrictModel):
    """What `solve_request` returns: the `Timetable` dict of `convert_solution` as a model."""

    status: str = Field(description="FEASIBLE or INFEASIBLE from the engine.")
    lessons: list[ScheduledLessonModel] = Field(default_factory=list, description="Every placed lesson.")
    objective_value: float | None = Field(
        default=None, description="The soft constraints' penalties times their weights, summed; the lower the better."
    )
    best_objective_bound: float | None = Field(
        default=None, description="Always None from this engine, which proves no bound."
    )
    wall_time_seconds: float = Field(default=0.0, description="How long the solve took.")
    penalties: dict[str, int] = Field(default_factory=dict, description="Raw violation per soft constraint.")
    notes: list[str] = Field(
        default_factory=list,
        description=(
            "What a reader of the timetable should know, such as lessons that were not placed or hard violations left."
        ),
    )


class StartingSlotModel(BaseModel):
    """The slot of a starting lesson: a weekday (0 = Monday) and a period from 1. Other keys are ignored."""

    model_config = ConfigDict(extra="ignore")

    day: int = Field(ge=0, le=7, description="The weekday, 0 for Monday.")
    period: int = Field(ge=1, description="The period of the day, 1 for the first.")


class StartingLessonModel(BaseModel):
    """One placed period of a starting solution. Only the course and the slot are read; other keys are ignored, so
    a result of another backend can start a solve as it is.
    """

    model_config = ConfigDict(extra="ignore")

    course_id: str = Field(description="Id of the course.")
    slot: StartingSlotModel = Field(description="When the lesson is.")
    class_group_id: str | None = Field(
        default=None, description="Not read; accepted so that the lessons of a result can be given as they are."
    )
    subject_id: str | None = Field(
        default=None, description="Not read; accepted so that the lessons of a result can be given as they are."
    )
    teacher_ids: list[str] | None = Field(
        default=None, description="Not read; accepted so that the lessons of a result can be given as they are."
    )
    room_id: str | None = Field(default=None, description="Not read: rooms are assigned anew.")


class StartingSolutionModel(BaseModel):
    """A starting solution that is not a whole `TimetableResultModel`: ``{"lessons": [...]}`` is enough."""

    model_config = ConfigDict(extra="ignore")

    lessons: list[StartingLessonModel] = Field(description="The placed lessons.")


class TimetableRequest(SolveRequest):
    """The timetabling problem with the settings of one solve (see `SolveRequest`).

    ``mode`` is ``"canonical"`` (every constraint) or ``"quickstart"`` (the approximate `quickstart` domain).
    ``weights`` are the soft weights by constraint name, for a canonical solve without ``constraints=``.
    ``initial_solution`` is where the search starts (`with_initial_solution`).
    """

    model_input: TimetableProblemModel = Field(description="The problem to solve.")
    mode: Literal["canonical", "quickstart"] = Field(
        default="canonical", description="canonical: every constraint; quickstart: the approximate domain."
    )
    weights: dict[str, float] | None = Field(
        default=None, description="Soft weights by constraint name, for a solve without constraints= (canonical mode)."
    )
    initial_solution: TimetableResultModel | StartingSolutionModel | None = Field(
        default=None,
        description=(
            "An earlier result to start from; its lessons are matched by course id. A lesson needs its "
            "course_id and slot only."
        ),
    )

    def to_core(self) -> "_core.canon.Timetable":
        """The table of `convert_problem`, with ``initial_solution`` on it. Canonical mode only."""
        if self.mode != "canonical":
            raise ValueError(
                f"this request has mode={self.mode!r}, and to_core() makes the canonical timetable only: "
                "quickstart.convert_problem(request.model_input) makes the other"
            )
        return _converted(self).table

    def own_constraints(self) -> None:
        """None, or ValueError with ``weights``: only `solve_request` can apply those."""
        if self.weights is not None:
            raise ValueError("this request sets weights: pass the same costs as constraints")


def with_initial_solution(
    problem: TimetableRequest, solution: "TimetableResultModel | StartingSolutionModel | dict[str, Any]"
) -> TimetableRequest:
    """A copy of `problem` whose search starts from `solution`: what `solve_request` returned (or its dict), or any
    ``{"lessons": [...]}`` whose lessons have a ``course_id`` and a ``slot``.

    Lessons are matched by course id. Periods left out are placed by the construction. `fixed_slots` keep their
    place, and a course's other slots must fit its free periods. room_id is ignored: rooms are assigned anew. A
    time a course may not use is accepted and costs a hard violation, so an INFEASIBLE result can be resumed.

    `solve_request` raises ValueError for an unknown course, a slot outside the calendar, a course given twice
    at one time, more slots than a course has free periods, or parallel sections at different times.
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or "lessons" not in solution:
        raise ValueError("solution has no lessons")
    data = problem.model_dump()
    data["initial_solution"] = solution
    return TimetableRequest.model_validate(data)


@_api.request_solve("school-timetabling", "TimetableResultModel")
def solve_request(request: TimetableRequest, *, constraints=None) -> TimetableResultModel:
    """Solve a pydantic request and return the timetable. The request is not changed.

    ``constraints`` is the selection `solve` takes (canonical mode only); None = the defaults. With a selection
    the request's ``weights`` must stay at their defaults. A parameter whose costs the selection leaves out is
    refused with ValueError (`parameter_uses`).

    In the result, ``penalties`` are the raw soft costs by constraint name, ``objective_value`` is their
    weighted sum, and ``status`` is FEASIBLE when hard is 0, else INFEASIBLE (not proven).
    """
    settings = {
        "time_limit_seconds": request.time_limit_seconds,
        "random_seed": request.random_seed,
        "parallel_solver_count": request.parallel_solver_count,
        "stop_at_first_feasible": request.stop_at_first_feasible,
        "full_assert": request.full_assert,
    }
    if request.mode == "quickstart":
        if request.weights is not None:
            raise ValueError("weights are supported in canonical mode only")
        if constraints is not None:
            raise ValueError("constraints are supported in canonical mode only")
        config = quickstart.SolverConfig()
        apply_solver_parameters(config, request.solver_parameters)
        config.custom_moves = move_libraries_of(request)
        initial = request.initial_solution
        lessons = None if initial is None else initial.model_dump(mode="json")["lessons"]
        return TimetableResultModel.model_validate(
            quickstart.solve_converted(
                quickstart.convert_problem(request.model_input), lessons, config=config, **settings
            )
        )

    from . import SolverConfig, constraint_costs, solve

    config = SolverConfig()
    apply_solver_parameters(config, request.solver_parameters)
    config.custom_moves = move_libraries_of(request)
    if request.weights is not None:
        config.cost.weights = default_solve_weights(request.weights)
    converted = _converted(request)  # a bad starting timetable is reported first
    if constraints is not None:
        constraints = picks_only(constraints)
        # Refused before the parameter check, because a selection has its own weights.
        check_selection_weights(constraints, config.cost.weights)
    constraints = check_parameters(
        parameter_uses(request.model_input),
        constraints,
        get_constraints,
        lambda picks: constraint_costs(converted.table, picks),
        reference=lambda plan: disruption_reference(request, plan),
    )
    start = time.perf_counter()
    # The function that solves here: this code also runs on the API's side, which must not send.
    solve.__wrapped__(converted.table, config=config, constraints=constraints, **settings)
    wall = time.perf_counter() - start
    result = convert.convert_solution(
        converted,
        wall_time_seconds=wall,
        weights=config.cost.weights if constraints is None else None,
        constraints=constraints,
    )
    return TimetableResultModel.model_validate(result)


def _converted(request: TimetableRequest) -> convert.ConvertedProblem:
    """The compiled problem of `request` with its ``initial_solution`` on it. Periods that leaves out stay
    unassigned.
    """
    converted = convert.convert_problem(request.model_input)
    if request.initial_solution is not None:
        convert.inject_solution(converted, request.initial_solution.model_dump(mode="json")["lessons"])
    return converted


def disruption_reference(request: TimetableRequest, reference: Any) -> "_core.canon.Timetable":
    """`reference` (a timetable or its JSON) as the ``DisruptionCost`` reference on `request`. ``solve_request``
    converts its reference itself.

    The engine compares lesson by lesson, and a course's lessons take its slots in order. Start the solve from
    the reference too (`with_initial_solution`), so that the lessons line up and periods that stay put cost
    nothing. `disruption()` compares course by course.
    """
    return _converted(with_initial_solution(request, reference)).table


def _keep_reference_lessons(plan: convert.ConvertedProblem, reference: convert.ConvertedProblem) -> None:
    """Renumber the lessons of `plan` within each course (or parallel group) to match `reference`.

    A course's periods are interchangeable, and `inject_solution` hands out its slots in order, so one moved
    period can shift the lessons after it. Here a lesson keeps its reference slot where `plan` has it, and only
    the periods that moved differ.
    """
    slots, earlier = plan.table.assignment(), reference.table.assignment()
    for group in plan.groups:
        left = [slots[i] for i in group.lesson_indices]
        kept = {}
        for i in group.lesson_indices:
            if earlier[i] != -1 and earlier[i] in left:
                kept[i] = earlier[i]
                left.remove(earlier[i])
        rest = iter(left)
        for i in group.lesson_indices:
            slots[i] = kept[i] if i in kept else next(rest)
    plan.table.set_assignment(slots)


def disruption(
    request: TimetableRequest,
    solution: "TimetableResultModel | StartingSolutionModel | dict[str, Any]",
    reference: "TimetableResultModel | StartingSolutionModel | dict[str, Any]",
) -> DisruptionReport:
    """How far `solution` moved from `reference`, two timetables of `request` matched by course id and slot
    (canonical mode only).

    ``changed``: weekly periods at another time, or now unassigned (what `DisruptionCost` counts). ``by_unit``:
    the same by the ``(day, period)`` they left. The periods of a course are interchangeable: one moved from
    Monday 1 to Friday 3 counts 1. Courses and periods the reference leaves out are new and never count.
    """
    earlier = _converted(with_initial_solution(request, reference))
    plan = _converted(with_initial_solution(request, solution))
    _keep_reference_lessons(plan, earlier)
    return disruption_report(
        _core.canon.constraint_costs, DisruptionCost, plan.table, earlier.table, list(earlier.timeslots)
    )
