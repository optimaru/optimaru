"""The packaging schedule as a pydantic model, the JSON contract, with everything by id.

Times are `datetime.datetime` (naive = UTC) and cleaning times a map from the previous product's id to a
timedelta; the engine object has epoch minutes and a matrix. A line's `job_ids`, in order, are the assignment.
The jobs' line_id, start_cleaning_date_time, start_production_date_time and end_date_time are results, ignored
by `to_core`::

    from optimaru.food_packaging.models import PackagingScheduleModel

    model = PackagingScheduleModel.from_core(schedule)  # engine -> pydantic
    clone = PackagingScheduleModel.model_validate_json(model.model_dump_json())
    schedule2 = clone.to_core()                         # pydantic -> engine
"""

from datetime import date, datetime, timedelta, timezone
from itertools import pairwise

from pydantic import Field

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "JobModel",
    "LineModel",
    "OperatorModel",
    "PackagingScheduleModel",
    "PackagingScheduleRequest",
    "ProductModel",
    "datetime_to_minute",
    "disruption",
    "disruption_reference",
    "minute_to_datetime",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]

_EPOCH = datetime(1970, 1, 1)


def datetime_to_minute(value: datetime) -> int:
    """Epoch minutes of a datetime (naive = UTC)."""
    if value.tzinfo is not None:
        value = value.astimezone(timezone.utc).replace(tzinfo=None)
    return int((value - _EPOCH).total_seconds()) // 60


def minute_to_datetime(minute: int) -> datetime:
    """The naive UTC datetime of an epoch minute."""
    return _EPOCH + timedelta(minutes=minute)


def _opt_to_datetime(minute: int | None) -> datetime | None:
    return None if minute is None else minute_to_datetime(minute)


class ProductModel(StrictModel):
    """A product. cleaning_durations maps the id of the product made just before it on the line to the cleaning
    time (>= 0). Two products without an entry may never be neighbours: scoring such a schedule raises
    ValueError, and so does solving a problem whose search could put them side by side (two unpinned jobs, or
    the last pinned job of a line and an unpinned one).
    """

    id: str
    name: str
    cleaning_durations: dict[str, timedelta] = Field(default_factory=dict)


class OperatorModel(StrictModel):
    id: str


class JobModel(StrictModel):
    """A packaging job. line_id and the start and end times are results, ignored by to_core: LineModel.job_ids is
    the assignment. No constraint reads min_start_time and priority.
    """

    id: str
    name: str
    product_id: str
    duration: timedelta
    min_start_time: datetime
    ideal_end_time: datetime
    max_end_time: datetime
    priority: int = 1
    pinned: bool = False

    line_id: str | None = None
    start_cleaning_date_time: datetime | None = None
    start_production_date_time: datetime | None = None
    end_date_time: datetime | None = None


class LineModel(StrictModel):
    """A production line. job_ids is the decision, in production order; operator_id, the line's operator, is the
    second one.
    """

    id: str
    name: str
    start_date_time: datetime
    operator_id: str | None = None
    job_ids: list[str] = Field(default_factory=list)


class PackagingScheduleModel(StrictModel):
    """The whole schedule. The score fields are results. A job in no line's job_ids is unassigned: the solver may
    place it, unless it is pinned.
    """

    from_date: date  # inclusive
    to_date: date  # exclusive
    products: list[ProductModel]
    operators: list[OperatorModel]
    lines: list[LineModel]
    jobs: list[JobModel]
    score_hard: int | None = None
    score_medium: int | None = None
    score_soft: int | None = None

    def to_core(self) -> "_core.PackagingSchedule":
        """The engine object of this model."""
        product_index = {p.id: i for i, p in enumerate(self.products)}
        operator_index = {o.id: i for i, o in enumerate(self.operators)}
        job_index = {j.id: i for i, j in enumerate(self.jobs)}
        if len(product_index) != len(self.products):
            raise ValueError("duplicate product id")
        if len(job_index) != len(self.jobs):
            raise ValueError("duplicate job id")

        count = len(self.products)
        cleanup = [-1] * (count * count)  # -1 == no entry for the pair
        for cur, product in enumerate(self.products):
            for prev_id, duration in product.cleaning_durations.items():
                if prev_id not in product_index:
                    raise ValueError(f"product {product.id}: unknown previous product {prev_id!r}")
                if duration < timedelta(0):
                    raise ValueError(f"product {product.id}: cleaning duration after {prev_id!r} must not be negative")
                cleanup[product_index[prev_id] * count + cur] = int(duration.total_seconds()) // 60

        lines = []
        for line in self.lines:
            if line.operator_id is not None and line.operator_id not in operator_index:
                raise ValueError(f"line {line.id}: unknown operator_id {line.operator_id!r}")
            for job_id in line.job_ids:
                if job_id not in job_index:
                    raise ValueError(f"line {line.id}: unknown job id {job_id!r}")
            lines.append(
                _core.Line(
                    line.id,
                    line.name,
                    datetime_to_minute(line.start_date_time),
                    operator_index[line.operator_id] if line.operator_id is not None else -1,
                    [job_index[job_id] for job_id in line.job_ids],
                )
            )

        jobs = []
        for job in self.jobs:
            if job.product_id not in product_index:
                raise ValueError(f"job {job.id}: unknown product_id {job.product_id!r}")
            jobs.append(
                _core.Job(
                    job.id,
                    job.name,
                    product_index[job.product_id],
                    int(job.duration.total_seconds()) // 60,
                    datetime_to_minute(job.min_start_time),
                    datetime_to_minute(job.ideal_end_time),
                    datetime_to_minute(job.max_end_time),
                    job.priority,
                    job.pinned,
                )
            )

        return _core.PackagingSchedule(
            datetime_to_minute(datetime(self.from_date.year, self.from_date.month, self.from_date.day)),
            datetime_to_minute(datetime(self.to_date.year, self.to_date.month, self.to_date.day)),
            [_core.Product(p.id, p.name) for p in self.products],
            cleanup,
            [_core.Operator(o.id) for o in self.operators],
            lines,
            jobs,
        )

    @classmethod
    def from_core(cls, schedule: "_core.PackagingSchedule") -> "PackagingScheduleModel":
        """The model of an engine object, with its assignment, derived times and score."""
        schedule.update_shadow_variables()
        # Reading a field of the engine object copies the whole list: read it once.
        core_products = schedule.products
        core_operators = schedule.operators
        core_lines = schedule.lines
        core_jobs = schedule.jobs

        count = len(core_products)
        products = []
        for cur, product in enumerate(core_products):
            durations = {}
            for prev in range(count):
                minutes = schedule.cleanup_of(prev, cur)
                if minutes >= 0:
                    durations[core_products[prev].id] = timedelta(minutes=minutes)
            products.append(ProductModel(id=product.id, name=product.name, cleaning_durations=durations))

        operators = [OperatorModel(id=o.id) for o in core_operators]
        lines = [
            LineModel(
                id=line.id,
                name=line.name,
                start_date_time=minute_to_datetime(line.start_minute),
                operator_id=(core_operators[line.operator_index].id if line.operator_index >= 0 else None),
                job_ids=[core_jobs[j].id for j in line.jobs],
            )
            for line in core_lines
        ]
        jobs = [
            JobModel(
                id=job.id,
                name=job.name,
                product_id=core_products[job.product_index].id,
                duration=timedelta(minutes=job.duration_minutes),
                min_start_time=minute_to_datetime(job.min_start_minute),
                ideal_end_time=minute_to_datetime(job.ideal_end_minute),
                max_end_time=minute_to_datetime(job.max_end_minute),
                priority=job.priority,
                pinned=job.pinned,
                line_id=(core_lines[job.line_index].id if job.line_index >= 0 else None),
                start_cleaning_date_time=_opt_to_datetime(job.start_cleaning_minute),
                start_production_date_time=_opt_to_datetime(job.start_production_minute),
                end_date_time=_opt_to_datetime(job.end_minute),
            )
            for job in core_jobs
        ]
        return cls(
            from_date=minute_to_datetime(schedule.from_minute).date(),
            to_date=minute_to_datetime(schedule.to_minute).date(),
            products=products,
            operators=operators,
            lines=lines,
            jobs=jobs,
            score_hard=schedule.score.hard,
            score_medium=schedule.score.medium,
            score_soft=schedule.score.soft,
        )


def with_initial_solution(
    problem: PackagingScheduleModel, solution: PackagingScheduleModel | dict
) -> PackagingScheduleModel:
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Lines and jobs are matched by id. Each line takes its `job_ids` and `operator_id` from `solution`; a line
    left out starts empty, with no operator. Jobs on no line are placed by the construction, which may leave
    them unassigned when that scores best. Everything else stays as on `problem`.

    The operators are not fixed: after the search, even one with a time limit of 0, a line moves to another
    operator when that lowers the cleaning conflicts (with `constraints=`, when it improves the score).

    Raises ValueError for an unknown line, job or operator, a line or job given twice, two neighbours without a
    cleaning time between their products, and pinned jobs that differ: each line must start with the pinned jobs
    it has in `problem`, with no other pinned job anywhere.
    """
    solved: dict[str, LineModel] = {}
    for line in PackagingScheduleModel.model_validate(solution).lines:
        if line.id in solved:
            raise ValueError(f"line {line.id} appears twice in the solution")
        solved[line.id] = line
    if unknown := solved.keys() - {line.id for line in problem.lines}:
        raise ValueError(f"unknown line {sorted(unknown)}")
    jobs = {job.id: job for job in problem.jobs}
    products = {product.id: product for product in problem.products}
    operators = {operator.id for operator in problem.operators}
    pinned = {job.id for job in problem.jobs if job.pinned}

    result = problem.model_copy(deep=True)
    seen: set[str] = set()
    for line in result.lines:
        seed = solved.get(line.id)
        job_ids = list(seed.job_ids) if seed else []
        operator_id = seed.operator_id if seed else None
        if operator_id is not None and operator_id not in operators:
            raise ValueError(f"line {line.id}: unknown operator {operator_id!r}")
        for job_id in job_ids:
            if job_id not in jobs:
                raise ValueError(f"line {line.id}: unknown job {job_id!r}")
            if job_id in seen:
                raise ValueError(f"line {line.id}: job {job_id!r} appears twice in the solution")
            seen.add(job_id)
        prefix = [job_id for job_id in line.job_ids if job_id in pinned]
        if job_ids[: len(prefix)] != prefix:
            raise ValueError(f"line {line.id}: the jobs do not start with its pinned jobs {prefix}")
        if moved := pinned.intersection(job_ids[len(prefix) :]):
            raise ValueError(f"line {line.id}: pinned job {sorted(moved)} cannot move here")
        for previous, job_id in pairwise(job_ids):
            before, after = jobs[previous].product_id, jobs[job_id].product_id
            if before not in products[after].cleaning_durations:
                raise ValueError(
                    f"line {line.id}: no cleaning time from {before!r} to {after!r} between {previous!r} and {job_id!r}"
                )
        line.job_ids = job_ids
        line.operator_id = operator_id
    return result


def disruption_reference(problem: PackagingScheduleModel, plan) -> "_core.PackagingSchedule":
    """The compiled `problem` holding `plan` (a solved model or its dict): a ``DisruptionCost`` reference.

    ``calculate_score`` prepares it: the engine reads the lists through the translation of the pinned jobs that
    only a prepared schedule has.
    """
    core = with_initial_solution(problem, plan).to_core()
    _core.calculate_score(core)
    return core


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by line and job id.

    ``changed``: the jobs on another line, or now unassigned (what `DisruptionCost` counts). ``by_unit``: the
    same by the line id they left. ``reordered``: the jobs whose predecessor on their line changed. Pinned jobs
    never count. Jobs the reference leaves out are new and never count.
    """
    from .constraints import DisruptionCost

    solved = solved if isinstance(solved, PackagingScheduleModel) else PackagingScheduleModel.model_validate(solved)
    plan = disruption_reference(solved, solved)
    units = [line.id for line in solved.lines] + ["(unassigned)"]
    return disruption_report(
        _core.constraint_costs, DisruptionCost, plan, disruption_reference(solved, reference), units
    )


class PackagingScheduleRequest(SolveRequest):
    """The packaging schedule with the settings of one solve (see `SolveRequest`)."""

    model_input: PackagingScheduleModel


def solve_request(request: PackagingScheduleRequest, *, constraints=None) -> PackagingScheduleModel:
    """Solve a pydantic request and return the solved problem model. The request is not changed.

    The same as ``solve(request.model_input, ...)`` with the request's settings as keywords (see
    `SolveRequest`); ``constraints`` is the selection ``solve`` takes.
    """
    from . import SolverConfig, solve

    return solve_model_request(solve, SolverConfig, request, constraints=constraints)


def parameter_uses(schedule: PackagingScheduleModel) -> list[ParameterUse]:
    """The parameters `schedule` sets away from their defaults that act only through a cost.

    None in this use case: the time window and ideal end of a job are required fields and the operator is a
    decision. The table of all use cases is in docs/input-fields.md.
    """
    del schedule
    return []
