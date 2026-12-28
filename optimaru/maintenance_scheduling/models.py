"""The pydantic model and its engine conversion.

Dates are `datetime.date`, an assignment is a (crew_id, start_date) pair, and end_date is a result::

    from optimaru.maintenance_scheduling.models import MaintenanceScheduleModel

    model = MaintenanceScheduleModel.from_core(schedule)  # engine -> pydantic
    clone = MaintenanceScheduleModel.model_validate_json(model.model_dump_json())
    schedule2 = clone.to_core()                           # pydantic -> engine
"""

from datetime import date, timedelta

from pydantic import Field, TypeAdapter

from .._constraint import ParameterUse, is_set
from .._models import SolveRequest, StrictModel, entities_by_id, solution_dict, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "CrewModel",
    "JobModel",
    "MaintenanceScheduleModel",
    "MaintenanceScheduleRequest",
    "date_to_epoch",
    "disruption",
    "disruption_reference",
    "epoch_to_date",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]

_EPOCH = date(1970, 1, 1)
_START_DATE = TypeAdapter(date | None)


def date_to_epoch(d: date) -> int:
    """The epoch day of `d` (days since 1970-01-01)."""
    return (d - _EPOCH).days


def epoch_to_date(epoch_day: int) -> date:
    return _EPOCH + timedelta(days=epoch_day)


def _opt_to_epoch(d: date | None) -> int | None:
    return None if d is None else date_to_epoch(d)


def _opt_to_date(epoch_day: int | None) -> date | None:
    return None if epoch_day is None else epoch_to_date(epoch_day)


class CrewModel(StrictModel):
    """A crew. It does at most one job per day."""

    id: str
    name: str


class JobModel(StrictModel):
    """A maintenance job. crew_id and start_date are the assignment (set both or neither). end_date is a result;
    to_core ignores it.
    """

    id: str
    name: str
    duration_in_days: int = Field(ge=0)
    min_start_date: date | None = None  # inclusive
    max_end_date: date | None = None  # exclusive
    ideal_end_date: date | None = None  # exclusive
    tags: list[str] = Field(default_factory=list)
    crew_id: str | None = None
    start_date: date | None = None
    end_date: date | None = None
    pinned: bool = False


class MaintenanceScheduleModel(StrictModel):
    """The problem and its solution. `score` is a read-only result."""

    from_date: date  # inclusive
    to_date: date  # exclusive
    crews: list[CrewModel]
    jobs: list[JobModel]
    score_hard: int | None = None
    score_soft: float | None = None

    def to_core(self) -> "_core.MaintenanceSchedule":
        """The engine object. Raises ValueError for an unknown crew_id and for a start_date that is not a weekday
        inside the calendar.
        """
        schedule = _core.MaintenanceSchedule(
            date_to_epoch(self.from_date),
            date_to_epoch(self.to_date),
            [_core.Crew(c.id, c.name) for c in self.crews],
            [
                _core.Job(
                    j.id,
                    j.name,
                    j.duration_in_days,
                    _opt_to_epoch(j.min_start_date),
                    _opt_to_epoch(j.max_end_date),
                    _opt_to_epoch(j.ideal_end_date),
                    list(j.tags),
                )
                for j in self.jobs
            ],
        )
        crew_index = {c.id: i for i, c in enumerate(self.crews)}
        date_index = {epoch: i for i, epoch in enumerate(schedule.start_dates())}
        assignment = []
        pinned_flags = []
        for j in self.jobs:
            pinned_flags.append(j.pinned)
            if j.crew_id is None or j.start_date is None:
                assignment.append(-1)
                continue
            if j.crew_id not in crew_index:
                raise ValueError(f"job {j.id}: unknown crew_id {j.crew_id!r}")
            epoch = date_to_epoch(j.start_date)
            if epoch not in date_index:
                raise ValueError(f"job {j.id}: start_date {j.start_date} is not a weekday inside the work calendar")
            assignment.append(schedule.crew_date_of(date_index[epoch], crew_index[j.crew_id]))
        schedule.set_assignment(assignment)
        # `.jobs` returns a copy: write it back at once.
        jobs = schedule.jobs
        for job, pinned in zip(jobs, pinned_flags):
            job.pinned = pinned
        schedule.jobs = jobs
        return schedule

    @classmethod
    def from_core(cls, schedule: "_core.MaintenanceSchedule") -> "MaintenanceScheduleModel":
        """The model of an engine object, with its assignment, end dates and score."""
        crews = [CrewModel(id=c.id, name=c.name) for c in schedule.crews]
        jobs = []
        for i, job in enumerate(schedule.jobs):
            crew_id = None
            if job.crew_date >= 0:
                crew_id = crews[schedule.crew_index_of(job.crew_date)].id
            jobs.append(
                JobModel(
                    id=job.id,
                    name=job.name,
                    duration_in_days=job.duration_in_days,
                    min_start_date=_opt_to_date(job.min_start_date),
                    max_end_date=_opt_to_date(job.max_end_date),
                    ideal_end_date=_opt_to_date(job.ideal_end_date),
                    tags=list(job.tags),
                    crew_id=crew_id,
                    start_date=_opt_to_date(schedule.job_start_date(i)),
                    end_date=_opt_to_date(schedule.job_end_date(i)),
                    pinned=job.pinned,
                )
            )
        return cls(
            from_date=epoch_to_date(schedule.from_date),
            to_date=epoch_to_date(schedule.to_date),
            crews=crews,
            jobs=jobs,
            score_hard=schedule.score.hard,
            score_soft=schedule.score.soft,
        )


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Jobs are matched by id. One left out is unassigned and placed by the construction. Pinned jobs keep their
    crew and start date on `problem`.

    Raises ValueError for an unknown or repeated id, for a crew_id or start_date without the other, for an
    unknown crew and for a start_date that is not a weekday inside the calendar. `end_date` is cleared; the
    solve fills it in.
    """
    if not isinstance(problem, MaintenanceScheduleModel):
        raise TypeError(f"problem must be a MaintenanceScheduleModel: {type(problem)!r}")
    jobs = entities_by_id(solution_dict(solution), "jobs", [j.id for j in problem.jobs])
    crew_ids = {c.id for c in problem.crews}
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_soft = None
    for job in seeded.jobs:
        if not job.pinned:
            entity = jobs.get(job.id, {})
            job.crew_id = entity.get("crew_id")
            try:
                job.start_date = _START_DATE.validate_python(entity.get("start_date"))
            except ValueError as error:
                raise ValueError(f"job {job.id}: invalid start_date {entity.get('start_date')!r}") from error
            job.end_date = None
        if (job.crew_id is None) != (job.start_date is None):
            raise ValueError(f"job {job.id}: crew_id and start_date must be set together")
        if job.crew_id is not None and (not isinstance(job.crew_id, str) or job.crew_id not in crew_ids):
            raise ValueError(f"job {job.id}: unknown crew_id {job.crew_id!r}")
    seeded.to_core()  # rejects a start_date that is not a weekday inside the work calendar
    return seeded


def disruption_reference(problem: MaintenanceScheduleModel, plan) -> "_core.MaintenanceSchedule":
    """The compiled `problem` with the assignment of `plan`: a ``DisruptionCost`` reference."""
    return with_initial_solution(problem, plan).to_core()


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by job id.

    ``changed``: the jobs with another crew or start date, or now unassigned (what `DisruptionCost` counts).
    ``by_unit``: the same by the ``(start_date, crew_id)`` they left. Jobs the reference leaves out are new and
    never count.
    """
    from .constraints import DisruptionCost

    solved = solved if isinstance(solved, MaintenanceScheduleModel) else MaintenanceScheduleModel.model_validate(solved)
    plan = disruption_reference(solved, solved)
    units = [(epoch_to_date(day), crew.id) for day in plan.start_dates() for crew in solved.crews]
    return disruption_report(
        _core.constraint_costs, DisruptionCost, plan, disruption_reference(solved, reference), units
    )


# The parameters that act only through a cost: (job field, default, the costs that read it).
_JOB_COSTS = (
    ("min_start_date", None, ("min_start_date_cost",)),
    ("max_end_date", None, ("max_end_date_cost",)),
    ("ideal_end_date", None, ("before_ideal_end_date_cost", "after_ideal_end_date_cost")),
    ("tags", [], ("tag_conflict_cost",)),
)


def parameter_uses(model: MaintenanceScheduleModel) -> list[ParameterUse]:
    """The parameters `model` sets that act only through a cost (docs/input-fields.md). A selection without any of
    their costs is refused.
    """
    return [
        ParameterUse(f"job {job.id}", field, default, costs)
        for job in model.jobs
        for field, default, costs in _JOB_COSTS
        if is_set(getattr(job, field), default)
    ]


class MaintenanceScheduleRequest(SolveRequest):
    """The maintenance schedule with the settings of one solve (see `SolveRequest`)."""

    model_input: MaintenanceScheduleModel


def solve_request(request: MaintenanceScheduleRequest, *, constraints=None) -> MaintenanceScheduleModel:
    """Solve a pydantic request and return the solved problem model. The request is not changed.

    The same as ``solve(request.model_input, ...)`` with the request's settings as keywords (see
    `SolveRequest`); ``constraints`` is the selection ``solve`` takes.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)
