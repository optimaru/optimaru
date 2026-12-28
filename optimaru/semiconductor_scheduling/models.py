from __future__ import annotations

from pydantic import BaseModel, Field, ValidationError, model_validator

from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, solve_model_request
from .._solve import DisruptionReport
from . import _core

__all__ = [
    "AssignmentModel",
    "AuxiliaryResourceModel",
    "LotModel",
    "MachineModel",
    "MachineOptionModel",
    "OperationModel",
    "SemiconductorScheduleModel",
    "SemiconductorScheduleRequest",
    "SetupTimeModel",
    "TimeWindowModel",
    "TransportTimeModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "search_values",
    "solve_request",
    "with_initial_solution",
]


class TimeWindowModel(StrictModel):
    start: int = Field(ge=0)
    end: int = Field(gt=0)

    @model_validator(mode="after")
    def end_after_start(self) -> TimeWindowModel:
        if self.end <= self.start:
            raise ValueError("time-window end must be after start")
        return self


class MachineModel(StrictModel):
    id: str = Field(min_length=1)
    group: str = Field(min_length=1, description="Equipment group, for example LITHO or ETCH.")
    batch_capacity: int = Field(
        default=1,
        ge=1,
        description="Simultaneous compatible-lot capacity; 1 denotes a unary tool.",
    )
    minimum_batch_size: int = Field(
        default=1,
        ge=1,
        description="Preferred minimum number of compatible lots in one batch run.",
    )
    unavailable: list[TimeWindowModel] = Field(
        default_factory=list,
        description="Preventive-maintenance and other machine downtime windows.",
    )

    @model_validator(mode="after")
    def valid_batch_range(self) -> MachineModel:
        if self.minimum_batch_size > self.batch_capacity:
            raise ValueError("minimum_batch_size must not exceed batch_capacity")
        return self


class AuxiliaryResourceModel(StrictModel):
    """A reusable operator, reticle, fixture or transport resource."""

    id: str = Field(min_length=1)
    capacity: int = Field(default=1, ge=1)
    unavailable: list[TimeWindowModel] = Field(default_factory=list)


class MachineOptionModel(StrictModel):
    machine_id: str
    duration: int = Field(gt=0)
    preference_cost: int = Field(default=0, ge=0)


class OperationModel(StrictModel):
    id: str = Field(min_length=1)
    family: str = Field(min_length=1, description="Recipe/family used for batching and setup transitions.")
    eligible_machines: list[MachineOptionModel] = Field(min_length=1)
    required_resources: list[str] = Field(
        default_factory=list,
        description="Operators, reticles, fixtures, or other auxiliary resources required while processing.",
    )
    min_queue_time: int = Field(
        default=0,
        ge=0,
        description="Minimum hold or transport wait after this operation before the next route step.",
    )
    max_queue_time: int | None = Field(
        default=None,
        ge=0,
        description="Maximum waiting time after this operation before the next route step starts.",
    )


class LotModel(StrictModel):
    id: str = Field(min_length=1)
    product: str = Field(min_length=1)
    release_time: int = Field(default=0, ge=0)
    due_time: int = Field(gt=0)
    priority: int = Field(default=1, ge=1)
    max_cycle_time: int | None = Field(
        default=None,
        gt=0,
        description="Maximum elapsed time from lot release to completion.",
    )
    operations: list[OperationModel] = Field(min_length=1)


class SetupTimeModel(StrictModel):
    machine_group: str
    from_family: str
    to_family: str
    duration: int = Field(ge=0)


class TransportTimeModel(StrictModel):
    from_group: str
    to_group: str
    duration: int = Field(ge=0)


class AssignmentModel(StrictModel):
    lot_id: str
    operation_id: str
    machine_id: str
    start: int = Field(ge=0)
    end: int = Field(gt=0)
    batch_id: str | None = None

    @model_validator(mode="after")
    def end_after_start(self) -> AssignmentModel:
        if self.end <= self.start:
            raise ValueError("assignment end must be after start")
        return self


class SemiconductorScheduleModel(StrictModel):
    """The problem and its solution: lots, their routes and the equipment of a semiconductor fab."""

    machines: list[MachineModel] = Field(min_length=1)
    auxiliary_resources: list[AuxiliaryResourceModel] = Field(default_factory=list)
    setup_times: list[SetupTimeModel] = Field(default_factory=list)
    transport_times: list[TransportTimeModel] = Field(
        default_factory=list,
        description="Minimum inter-operation transport time between equipment groups.",
    )
    lots: list[LotModel] = Field(min_length=1)
    pinned_assignments: list[AssignmentModel] = Field(
        default_factory=list,
        description="Frozen operation assignments retained during real-time replanning.",
    )
    assignments: list[AssignmentModel] = Field(default_factory=list)
    makespan: int | None = None
    total_weighted_tardiness: int | None = None
    total_cycle_time: int | None = None
    score_hard: int | None = None
    score_soft: float | None = None
    warm_start: bool = Field(
        default=False,
        description="Start the search from `assignments`; a complete seed is scored as supplied, not decoded.",
    )

    @model_validator(mode="after")
    def valid_references(self) -> SemiconductorScheduleModel:
        machine_by_id = {machine.id: machine for machine in self.machines}
        if len(machine_by_id) != len(self.machines):
            raise ValueError("machine ids must be unique")
        resource_ids = {resource.id for resource in self.auxiliary_resources}
        if len(resource_ids) != len(self.auxiliary_resources):
            raise ValueError("auxiliary resource ids must be unique")
        lot_ids = {lot.id for lot in self.lots}
        if len(lot_ids) != len(self.lots):
            raise ValueError("lot ids must be unique")
        operation_keys: set[tuple[str, str]] = set()
        operation_by_key: dict[tuple[str, str], OperationModel] = {}
        batch_durations: dict[tuple[str, str], int] = {}
        for lot in self.lots:
            ids = {operation.id for operation in lot.operations}
            if len(ids) != len(lot.operations):
                raise ValueError(f"operation ids must be unique inside lot {lot.id!r}")
            for operation in lot.operations:
                operation_keys.add((lot.id, operation.id))
                operation_by_key[(lot.id, operation.id)] = operation
                if unknown := set(operation.required_resources) - resource_ids:
                    raise ValueError(f"unknown required resources: {sorted(unknown)}")
                for option in operation.eligible_machines:
                    machine = machine_by_id.get(option.machine_id)
                    if machine is None:
                        raise ValueError(f"unknown eligible machine: {option.machine_id}")
                    if machine.batch_capacity > 1:
                        key = (machine.id, operation.family)
                        previous_duration = batch_durations.setdefault(key, option.duration)
                        if previous_duration != option.duration:
                            raise ValueError("operations in the same machine/family batch must have equal duration")
        assigned_keys: set[tuple[str, str]] = set()
        for assignment in self.assignments:
            key = (assignment.lot_id, assignment.operation_id)
            if key not in operation_keys:
                raise ValueError(f"assignment references unknown operation: {key}")
            if assignment.machine_id not in machine_by_id:
                raise ValueError(f"assignment references unknown machine: {assignment.machine_id}")
            if key in assigned_keys:
                raise ValueError(f"operation is assigned more than once: {key}")
            assigned_keys.add(key)
        pinned_keys = []
        for assignment in self.pinned_assignments:
            key = (assignment.lot_id, assignment.operation_id)
            if key not in operation_keys:
                raise ValueError(f"pinned assignment references unknown operation: {key}")
            if assignment.machine_id not in machine_by_id:
                raise ValueError(f"pinned assignment references unknown machine: {assignment.machine_id}")
            options = {option.machine_id: option for option in operation_by_key[key].eligible_machines}
            option = options.get(assignment.machine_id)
            if option is None or assignment.end - assignment.start != option.duration:
                raise ValueError("pinned assignments must use an eligible machine and duration")
            pinned_keys.append(key)
        if len(set(pinned_keys)) != len(pinned_keys):
            raise ValueError("an operation may only be pinned once")
        return self

    def to_core(self):
        """The engine object of this model, with its assignments and `warm_start`. The totals and scores are not
        passed on: the engine recomputes them. Raises ValueError for a time outside int64; a derived time or
        cost that leaves it later raises OverflowError.
        """
        machine_index = {machine.id: index for index, machine in enumerate(self.machines)}
        resource_index = {resource.id: index for index, resource in enumerate(self.auxiliary_resources)}
        operation_index = {
            (lot.id, operation.id): (lot_position, position)
            for lot_position, lot in enumerate(self.lots)
            for position, operation in enumerate(lot.operations)
        }

        def windows(items: list[TimeWindowModel]):
            return [_core.TimeWindow(_time(item.start), _time(item.end)) for item in items]

        def assignment(item: AssignmentModel):
            lot, operation = operation_index[(item.lot_id, item.operation_id)]
            return _core.Assignment(
                lot, operation, machine_index[item.machine_id], _time(item.start), _time(item.end), item.batch_id
            )

        return _core.SemiconductorSchedule(
            machines=[
                _core.Machine(
                    machine.id,
                    machine.group,
                    _count(machine.batch_capacity),
                    _count(machine.minimum_batch_size),
                    windows(machine.unavailable),
                )
                for machine in self.machines
            ],
            auxiliary_resources=[
                _core.AuxiliaryResource(resource.id, _count(resource.capacity), windows(resource.unavailable))
                for resource in self.auxiliary_resources
            ],
            setup_times=[
                _core.SetupTime(item.machine_group, item.from_family, item.to_family, _time(item.duration))
                for item in self.setup_times
            ],
            transport_times=[
                _core.TransportTime(item.from_group, item.to_group, _time(item.duration))
                for item in self.transport_times
            ],
            lots=[
                _core.Lot(
                    lot.id,
                    lot.product,
                    _time(lot.release_time),
                    _time(lot.due_time),
                    _time(lot.priority),
                    None if lot.max_cycle_time is None else _time(lot.max_cycle_time),
                    [
                        _core.Operation(
                            operation.id,
                            operation.family,
                            [
                                _core.MachineOption(
                                    machine_index[option.machine_id],
                                    _time(option.duration),
                                    _time(option.preference_cost),
                                )
                                for option in operation.eligible_machines
                            ],
                            [resource_index[resource] for resource in operation.required_resources],
                            _time(operation.min_queue_time),
                            None if operation.max_queue_time is None else _time(operation.max_queue_time),
                        )
                        for operation in lot.operations
                    ],
                )
                for lot in self.lots
            ],
            pinned_assignments=[assignment(item) for item in self.pinned_assignments],
            assignments=[assignment(item) for item in self.assignments],
            warm_start=self.warm_start,
        )

    @classmethod
    def from_core(cls, schedule) -> SemiconductorScheduleModel:
        """The model of an engine object, with its assignments, makespan, totals, `warm_start` and scores (None if
        it was never scored).
        """
        machines = schedule.machines
        resources = schedule.auxiliary_resources
        lots = schedule.lots

        def windows(items):
            return [TimeWindowModel(start=item.start, end=item.end) for item in items]

        def assignment(item) -> AssignmentModel:
            lot = lots[item.lot]
            return AssignmentModel(
                lot_id=lot.id,
                operation_id=lot.operations[item.operation].id,
                machine_id=machines[item.machine].id,
                start=item.start,
                end=item.end,
                batch_id=item.batch_id,
            )

        scored = schedule.scored
        return cls(
            machines=[
                MachineModel(
                    id=machine.id,
                    group=machine.group,
                    batch_capacity=machine.batch_capacity,
                    minimum_batch_size=machine.minimum_batch_size,
                    unavailable=windows(machine.unavailable),
                )
                for machine in machines
            ],
            auxiliary_resources=[
                AuxiliaryResourceModel(
                    id=resource.id, capacity=resource.capacity, unavailable=windows(resource.unavailable)
                )
                for resource in resources
            ],
            setup_times=[
                SetupTimeModel(
                    machine_group=item.machine_group,
                    from_family=item.from_family,
                    to_family=item.to_family,
                    duration=item.duration,
                )
                for item in schedule.setup_times
            ],
            transport_times=[
                TransportTimeModel(from_group=item.from_group, to_group=item.to_group, duration=item.duration)
                for item in schedule.transport_times
            ],
            lots=[
                LotModel(
                    id=lot.id,
                    product=lot.product,
                    release_time=lot.release_time,
                    due_time=lot.due_time,
                    priority=lot.priority,
                    max_cycle_time=lot.max_cycle_time,
                    operations=[
                        OperationModel(
                            id=operation.id,
                            family=operation.family,
                            eligible_machines=[
                                MachineOptionModel(
                                    machine_id=machines[option.machine].id,
                                    duration=option.duration,
                                    preference_cost=option.preference_cost,
                                )
                                for option in operation.eligible_machines
                            ],
                            required_resources=[resources[index].id for index in operation.required_resources],
                            min_queue_time=operation.min_queue_time,
                            max_queue_time=operation.max_queue_time,
                        )
                        for operation in lot.operations
                    ],
                )
                for lot in lots
            ],
            pinned_assignments=[assignment(item) for item in schedule.pinned_assignments],
            assignments=[assignment(item) for item in schedule.assignments],
            makespan=schedule.makespan if scored else None,
            total_weighted_tardiness=schedule.total_weighted_tardiness if scored else None,
            total_cycle_time=schedule.total_cycle_time if scored else None,
            score_hard=schedule.score.hard if scored else None,
            score_soft=schedule.score.soft if scored else None,
            warm_start=schedule.warm_start,
        )


# The engine has int64 times and int counts: refuse here what does not fit. Derived times and costs are checked
# in C++, which raises OverflowError.
_TIME_LIMIT = 2**62
_COUNT_LIMIT = 2**31 - 1


def _time(value: int) -> int:
    if not -_TIME_LIMIT <= value <= _TIME_LIMIT:
        raise ValueError(f"time value {value} is outside the engine's range (|value| <= 2**62)")
    return value


def _count(value: int) -> int:
    if not 0 <= value <= _COUNT_LIMIT:
        raise ValueError(f"count {value} is outside the engine's range (0..2**31-1)")
    return value


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Assignments are matched by lot and operation id. The machine and the duration must fit an option of the
    operation; overlaps, route order and the rest stay costs that the solution may break. Anything `solve`
    returns is accepted.

    A complete solution, with every operation assigned, is scored as given and comes back unchanged, batch ids
    included, unless the search finds a strictly better schedule. The result is never worse.

    The search itself works on a machine option and a priority rank (the order of the start times) per
    operation, which the decoder turns into a schedule. It starts operations as early as it can and forms the
    batches again, so its schedule can differ from the solution, and a solution it cannot reproduce may have no
    neighbour the search accepts. A partial solution is decoded from the start: it keeps its machines and order,
    the other operations rank last on their default machine, and all start times are computed again.
    """
    if isinstance(solution, BaseModel):
        solution = solution.model_dump(mode="json")
    if not isinstance(solution, dict) or not isinstance(solution.get("assignments"), list):
        raise ValueError("solution must be a problem model or a dict with an 'assignments' list")
    operations = {(lot.id, operation.id): operation for lot in problem.lots for operation in lot.operations}
    seeded_by_key: dict[tuple[str, str], AssignmentModel] = {}
    for entry in solution["assignments"]:
        try:
            assignment = AssignmentModel.model_validate(entry)
        except ValidationError as error:
            raise ValueError(f"invalid assignment {entry!r}: {error}") from error
        key = (assignment.lot_id, assignment.operation_id)
        if key not in operations:
            raise ValueError(f"solution references unknown operation: {key}")
        if key in seeded_by_key:
            raise ValueError(f"solution assigns operation {key} more than once")
        durations = [
            option.duration
            for option in operations[key].eligible_machines
            if option.machine_id == assignment.machine_id
        ]
        if not durations:
            raise ValueError(f"operation {key} cannot run on machine {assignment.machine_id!r}")
        if assignment.end - assignment.start not in durations:
            raise ValueError(
                f"operation {key} takes {' or '.join(map(str, durations))} on machine {assignment.machine_id!r}, "
                f"not {assignment.end - assignment.start}"
            )
        seeded_by_key[key] = assignment
    seeded = problem.model_copy(deep=True)
    seeded.assignments = list(seeded_by_key.values())
    seeded.makespan = seeded.total_weighted_tardiness = seeded.total_cycle_time = None
    seeded.score_hard = seeded.score_soft = None
    seeded.warm_start = True
    return seeded


def search_values(problem: SemiconductorScheduleModel, solution, among=None) -> list[int]:
    """The search value (``rank * K + slot``) of every operation row of `problem` that `solution` schedules.

    As a warm start reads them (`_core.seed_state`): the machine option and the rank of the start time among the
    scheduled operations; ``-1`` for one that `solution` leaves out. With `among`, a set of (lot id, operation
    id), only those are read. A `DisruptionCost` reference is made of these values.
    """
    seeded = with_initial_solution(problem, solution)
    if among is not None:
        seeded.assignments = [a for a in seeded.assignments if (a.lot_id, a.operation_id) in among]
    core = seeded.to_core()
    slots, ranks = _core.seed_state(core, _core.default_choices(core))
    width = core.max_option_count
    held = {(a.lot_id, a.operation_id) for a in seeded.assignments}
    rows = [(lot.id, operation.id) for lot in problem.lots for operation in lot.operations]
    return [rank * width + slot if row in held else -1 for row, rank, slot in zip(rows, ranks, slots, strict=True)]


def disruption(solved: SemiconductorScheduleModel, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, a solved model or its dict, matched by lot and
    operation id.

    ``changed``: the operations with another search value (`search_values`), so another machine option or
    another rank of the start time among the operations of `reference` (what `DisruptionCost` counts).
    ``by_unit``: the same by the value they left. Operations the reference leaves out are new and never count.
    The values are read from the schedules, so operations that only the decoder re-timed can count too.
    """
    earlier = search_values(solved, reference)
    rows = [(lot.id, operation.id) for lot in solved.lots for operation in lot.operations]
    among = {row for row, value in zip(rows, earlier, strict=True) if value >= 0}
    plan = search_values(solved, solved, among)
    by_unit: dict[int, int] = {}
    for now, before in zip(plan, earlier, strict=True):
        if before >= 0 and now != before:
            by_unit[before] = by_unit.get(before, 0) + 1
    return DisruptionReport(sum(by_unit.values()), dict(sorted(by_unit.items())))


def parameter_uses(problem: SemiconductorScheduleModel) -> list[ParameterUse]:
    """The parameters `problem` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.

    Not listed is what the decoder respects whatever the constraints are: release times, downtime, capacities,
    batch families, setups, transport, minimum queue times and pins, and `priority` and `preference_cost`, which
    it reads for its order and default machines.
    """
    uses = []
    for machine in problem.machines:
        if machine.minimum_batch_size != 1:
            uses.append(ParameterUse(f"machine {machine.id}", "minimum_batch_size", 1, ("min_batch_size_cost",)))
    for lot in problem.lots:
        if lot.max_cycle_time is not None:
            uses.append(ParameterUse(f"lot {lot.id}", "max_cycle_time", None, ("max_cycle_time_cost",)))
        for operation in lot.operations:
            where = f"operation {lot.id}/{operation.id}"
            if operation.max_queue_time is not None:
                uses.append(ParameterUse(where, "max_queue_time", None, ("max_queue_time_cost",)))
    return uses


class SemiconductorScheduleRequest(SolveRequest):
    """The semiconductor schedule with the settings of one solve (see `SolveRequest`)."""

    model_input: SemiconductorScheduleModel


def solve_request(request: SemiconductorScheduleRequest, *, constraints=None) -> SemiconductorScheduleModel:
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
    return search_values(problem, plan)
