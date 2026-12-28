"""The task-assigning problem as a pydantic model, the JSON contract, with references by id or code.

`to_core()` builds the engine's `TaskAssigningSolution` (references by index), `from_core()` the model back,
with task lists and score::

    from optimaru.task_assigning.models import TaskAssigningSolutionModel

    solution = TaskAssigningSolutionModel.model_validate_json(payload).to_core()
    ta.solve(solution, time_limit_seconds=5)            # in place
    solved = TaskAssigningSolutionModel.from_core(solution)

`employees[i].tasks` is the ordered list of the task ids an employee does. A task has the computed `start_time`
(None = unassigned).
"""

from pydantic import Field, model_validator

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "AFFINITIES",
    "PRIORITIES",
    "CustomerModel",
    "EmployeeModel",
    "TaskAssigningRequest",
    "TaskAssigningSolutionModel",
    "TaskModel",
    "TaskTypeModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]

AFFINITIES = ("NONE", "LOW", "MEDIUM", "HIGH")
PRIORITIES = ("MINOR", "MAJOR", "CRITICAL")


class TaskTypeModel(StrictModel):
    """A task type. base_duration is in minutes, before the affinity multiplier."""

    code: str
    title: str = ""
    base_duration: int = Field(ge=0, le=2**26)
    required_skills: list[str] = Field(default_factory=list)


class CustomerModel(StrictModel):
    """A customer."""

    id: str
    name: str = ""


class TaskModel(StrictModel):
    """A task. The employee who does it is decided by `EmployeeModel.tasks`. `start_time` is a result, in minutes
    (None = unassigned).
    """

    id: str
    task_type_code: str
    index_in_task_type: int = 1
    customer_id: str
    #: Minutes from the start of the plan, at most 2^20 (about two years): a time counted from an epoch gives a
    #: squared makespan too large for an exact score.
    min_start_time: int = Field(default=0, ge=0, le=2**20)
    priority: str = "MINOR"
    start_time: int | None = None

    @model_validator(mode="after")
    def _valid_priority(self):
        if self.priority not in PRIORITIES:
            raise ValueError(f"priority must be one of {PRIORITIES}: {self.priority!r}")
        return self


class EmployeeModel(StrictModel):
    """An employee. `tasks` is the decision: the ids of the tasks they do, in order. A customer missing from
    `customer_to_affinity` has affinity NONE (multiplier 4).
    """

    id: str
    full_name: str = ""
    skills: list[str] = Field(default_factory=list)
    customer_to_affinity: dict[str, str] = Field(default_factory=dict)
    tasks: list[str] = Field(default_factory=list)

    @model_validator(mode="after")
    def _valid_affinities(self):
        for customer_id, affinity in self.customer_to_affinity.items():
            if affinity not in AFFINITIES:
                raise ValueError(f"affinity of customer {customer_id!r} must be one of {AFFINITIES}: {affinity!r}")
        return self


class TaskAssigningSolutionModel(StrictModel):
    """The task assigning problem and its solution. The score_* fields are results, not read as input."""

    task_types: list[TaskTypeModel]
    customers: list[CustomerModel]
    tasks: list[TaskModel]
    employees: list[EmployeeModel]
    score_hard: int | None = None
    score_soft0: int | None = None
    score_soft1: int | None = None
    score_soft2: int | None = None

    @model_validator(mode="after")
    def _valid_references(self):
        type_codes = {t.code for t in self.task_types}
        customer_ids = {c.id for c in self.customers}
        task_ids = {t.id for t in self.tasks}
        if len(type_codes) != len(self.task_types):
            raise ValueError("duplicate task type code")
        if len(customer_ids) != len(self.customers):
            raise ValueError("duplicate customer id")
        if len(task_ids) != len(self.tasks):
            raise ValueError("duplicate task id")
        if len({e.id for e in self.employees}) != len(self.employees):
            raise ValueError("duplicate employee id")
        for task in self.tasks:
            if task.task_type_code not in type_codes:
                raise ValueError(f"task {task.id!r} has unknown task_type_code {task.task_type_code!r}")
            if task.customer_id not in customer_ids:
                raise ValueError(f"task {task.id!r} has unknown customer_id {task.customer_id!r}")
        assigned: set[str] = set()
        for employee in self.employees:
            for customer_id in employee.customer_to_affinity:
                if customer_id not in customer_ids:
                    raise ValueError(f"employee {employee.id!r} has an affinity for unknown customer {customer_id!r}")
            for task_id in employee.tasks:
                if task_id not in task_ids:
                    raise ValueError(f"employee {employee.id!r} has unknown task {task_id!r}")
                if task_id in assigned:
                    raise ValueError(f"task {task_id!r} is assigned to more than one employee")
                assigned.add(task_id)
        return self

    def to_core(self) -> "_core.TaskAssigningSolution":
        """The engine object of this model. Tasks in no list are placed by the solver. The score is not passed on."""
        type_index = {t.code: i for i, t in enumerate(self.task_types)}
        customer_index = {c.id: i for i, c in enumerate(self.customers)}
        task_index = {t.id: i for i, t in enumerate(self.tasks)}
        return _core.TaskAssigningSolution(
            [_core.TaskType(t.code, t.title, t.base_duration, list(t.required_skills)) for t in self.task_types],
            [_core.Customer(c.id, c.name) for c in self.customers],
            [
                _core.Task(
                    t.id,
                    type_index[t.task_type_code],
                    t.index_in_task_type,
                    customer_index[t.customer_id],
                    t.min_start_time,
                    getattr(_core.Priority, t.priority),
                )
                for t in self.tasks
            ],
            [
                _core.Employee(
                    e.id,
                    e.full_name,
                    list(e.skills),
                    [getattr(_core.Affinity, e.customer_to_affinity.get(c.id, "NONE")) for c in self.customers],
                    [task_index[task_id] for task_id in e.tasks],
                )
                for e in self.employees
            ],
        )

    @classmethod
    def from_core(cls, solution: "_core.TaskAssigningSolution") -> "TaskAssigningSolutionModel":
        """The model of an engine object, with its task lists and score. NONE affinities are left out."""
        # Each read copies the whole list out of the engine.
        task_types, customers, tasks = solution.task_types, solution.customers, solution.tasks
        return cls(
            task_types=[
                TaskTypeModel(
                    code=t.code,
                    title=t.title,
                    base_duration=t.base_duration,
                    required_skills=list(t.required_skills),
                )
                for t in task_types
            ],
            customers=[CustomerModel(id=c.id, name=c.name) for c in customers],
            tasks=[
                TaskModel(
                    id=t.id,
                    task_type_code=task_types[t.task_type].code,
                    index_in_task_type=t.index_in_task_type,
                    customer_id=customers[t.customer].id,
                    min_start_time=t.min_start_time,
                    priority=t.priority.name,
                    start_time=None if t.start_time < 0 else t.start_time,
                )
                for t in tasks
            ],
            employees=[
                EmployeeModel(
                    id=e.id,
                    full_name=e.full_name,
                    skills=list(e.skills),
                    customer_to_affinity={
                        customers[c].id: affinity.name
                        for c, affinity in enumerate(e.affinity_by_customer)
                        if affinity != _core.Affinity.NONE
                    },
                    tasks=[tasks[i].id for i in e.tasks],
                )
                for e in solution.employees
            ],
            score_hard=solution.score.hard,
            score_soft0=solution.score.soft0,
            score_soft1=solution.score.soft1,
            score_soft2=solution.score.soft2,
        )


def with_initial_solution(
    problem: TaskAssigningSolutionModel, solution: TaskAssigningSolutionModel | dict
) -> TaskAssigningSolutionModel:
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Employees and tasks are matched by id. The task lists replace those of `problem`; an employee left out
    starts empty. A task in no list is unassigned and placed by the construction; a complete solution is the
    start as it is. Raises ValueError for an unknown employee or task, or a task assigned twice.
    """
    solved = {employee.id: employee for employee in TaskAssigningSolutionModel.model_validate(solution).employees}
    if unknown := solved.keys() - {employee.id for employee in problem.employees}:
        raise ValueError(f"unknown employee {sorted(unknown)}")
    data = problem.model_dump()
    for employee in data["employees"]:
        employee["tasks"] = list(solved[employee["id"]].tasks) if employee["id"] in solved else []
    return TaskAssigningSolutionModel.model_validate(data)


def disruption(solved: TaskAssigningSolutionModel, reference: TaskAssigningSolutionModel | dict) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by employee and task id.

    ``changed``: the tasks on another employee, or now unassigned (what `DisruptionCost` counts). ``by_unit``:
    the same by the employee id they left. ``reordered``: the tasks whose predecessor in the queue changed.
    Tasks the reference does not assign are new and never count.
    """
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [employee.id for employee in solved.employees]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


# The cost that reads a task's priority, for the priorities other than the default.
_PRIORITY_COSTS = {
    "MAJOR": "major_priority_task_end_time_cost",
    "CRITICAL": "critical_priority_task_end_time_cost",
}


def parameter_uses(solution: TaskAssigningSolutionModel) -> list[ParameterUse]:
    """The parameters `solution` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.
    """
    uses = []
    for task_type in solution.task_types:
        if task_type.required_skills:
            uses.append(ParameterUse(f"task type {task_type.code}", "required_skills", [], ("required_skill_cost",)))
    for task in solution.tasks:
        if task.priority in _PRIORITY_COSTS:
            uses.append(ParameterUse(f"task {task.id}", "priority", "MINOR", (_PRIORITY_COSTS[task.priority],)))
    return uses


class TaskAssigningRequest(SolveRequest):
    """The task assigning problem with the settings of one solve (see `SolveRequest`)."""

    model_input: TaskAssigningSolutionModel


def solve_request(request: TaskAssigningRequest, *, constraints=None) -> TaskAssigningSolutionModel:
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
