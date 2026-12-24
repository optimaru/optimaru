"""Pydantic request/response models — JSON-friendly in/out for the solver.

Defines a request carrying workers, shifts, and a discriminated list of constraints,
plus a response with a per-worker schedule and violation report:

    from optimaru.employee_scheduling.constraints import MaxConsecutiveDaysCost, RequiredSkillCost
    from optimaru.employee_scheduling.models import (
        ScheduleRequest, SchedulingInput, WorkerModel, ShiftModel, solve_request,
    )

    request = ScheduleRequest(
        time_limit_seconds=2,
        model_input=SchedulingInput(
            workers=[WorkerModel(id="Worker 01", skills=["Skill A"])],
            shifts=[ShiftModel(id="Shift 1", start=540, end=1020, required_skill="Skill A")],
            constraints=[RequiredSkillCost(), MaxConsecutiveDaysCost(value=6, weight=2)],
        ),
    )
    solution = solve_request(request)      # -> ScheduleSolution
    print(solution.schedule)               # {"Worker 01": [ShiftAssignmentModel(...)]}
    print(solution.model_dump_json(indent=2))

Everything round-trips through JSON (`ScheduleRequest.model_validate_json`,
`solution.model_dump_json`), so this doubles as a service API contract. A constraint
in JSON is ``{"name": "max_consecutive_days_cost", "weight": 2, "value": 6}``:
the spec's ``name``, its knobs (``weight`` / ``level`` / ``exponent`` /
``offset`` / ``clip``) and its domain parameters.

There is ONE class per constraint: the spec in `optimaru.employee_scheduling.constraints`.
The JSON constraint models (`CONSTRAINT_MODELS`, the `ConstraintModel` union; one generated pydantic
model per spec, named ``<Spec>Model``, e.g. ``MaxConsecutiveDaysCostModel``)
are generated from the specs' fields and bounds, so they cannot drift from
them; `SchedulingInput.constraints` accepts spec instances and JSON dicts alike (on
construction and on assignment), and `constraint.to_spec()` turns a validated constraint
back into its spec. A constraint may appear several times (each entry is its own
instance with its own knobs, and the instances add up); an empty constraint list is
refused, as `get_constraints()` refuses it.

Times are integer minutes from day 0, 00:00 (see `optimaru.employee_scheduling.minutes`);
dates are day indices.

A solve can start from an earlier result: `with_initial_solution(request,
solution)` returns a new request whose `ShiftModel.worker` fields carry that
result, and construction then fills only the shifts it left out.
"""

import dataclasses
import os
import typing
from collections.abc import Callable, Mapping
from typing import Annotated, Any, ClassVar, Literal, Union

from pydantic import (
    AliasChoices,
    BaseModel,
    BeforeValidator,
    ConfigDict,
    Field,
    StrictBool,
    TypeAdapter,
    create_model,
    field_validator,
    model_serializer,
    model_validator,
)

from .. import _api, _placements
from .._config import set_nested
from .._constraint import ParameterUse, _check_literal_offset, require_costs
from .._models import (
    MovesGroup,
    PerturbationGroup,
    RuinRecreateGroup,
    SolveRequest,
    StopGroup,
    StrictModel,
    apply_solver_parameters,
    move_libraries_of,
    write_groups,
)
from .._solve import FIRST_FEASIBLE_LIMIT, DisruptionReport, compile_references, disruption_report
from . import _core
from . import constraints as _specs

__all__ = [
    "CONSTRAINT_MODELS",
    "RULE_MODELS",
    "ConstraintModel",
    "ConstraintModelBase",
    "ConstraintTotal",
    "Rule",
    "RuleBase",
    "RuleTotal",
    "ScheduleRequest",
    "ScheduleSolution",
    "SchedulingInput",
    "ShiftAssignmentModel",
    "ShiftModel",
    "SolverSettings",
    "WorkerModel",
    "constraint_model",
    "default_constraints",
    "default_rules",
    "disruption",
    "disruption_reference",
    "explain_request",
    "parameter_uses",
    "recommend_request",
    "rule_model",
    "solve_request",
    "to_schedule",
    "with_initial_solution",
]


# ---------------------------------------------------------------------------
# Problem facts
# ---------------------------------------------------------------------------


class WorkerModel(StrictModel):
    """One person who can be assigned to shifts."""

    id: str = Field(description="Id of the worker, unique in the problem.")
    skills: list[str] = Field(
        default_factory=list, description="The skills the worker has; a shift's `required_skill` is one of them."
    )
    unavailable_dates: list[int] = Field(default_factory=list, description="day indices")
    undesired_dates: list[int] = Field(default_factory=list, description="day indices")
    desired_dates: list[int] = Field(default_factory=list, description="day indices")
    desired_shifts: list[tuple[int, str]] = Field(
        default_factory=list,
        description="(day, location) location-specific work preferences (see the desired_shift_cost constraint)",
    )


class ShiftModel(StrictModel):
    """One shift to be covered by exactly one worker."""

    id: str = Field(description="Id of the shift, unique in the problem.")
    start: int = Field(ge=0, description="minutes from day 0 00:00; day 0 is the first day, history included")
    end: int = Field(description="minutes from day 0 00:00, after `start`")
    location: str = Field(
        default="", description="Where the shift is, or any other label: the constraints about locations compare it."
    )
    required_skill: str = Field(default="", description="The skill the worker needs; empty is none.")
    worker: str | None = Field(
        default=None,
        description=(
            "Pre-assigned worker id. The solve starts from it instead of constructing this "
            "shift; local search may still move it. A starting point, not a pin."
        ),
    )
    pinned: bool = Field(
        default=False,
        description=(
            "Fix the assignment to `worker` (never moved; the per-shift constraints skip it, the "
            "constraints between shifts count it) — for history carried in from the previous "
            "planning period and for settled assignments; requires `worker`"
        ),
    )

    @model_validator(mode="after")
    def _ends_after_it_starts(self):
        if self.end <= self.start:
            raise ValueError(f"shift {self.id!r}: end must be after start, got {self.start} to {self.end}")
        return self

    @model_validator(mode="after")
    def _pinned_to_a_worker(self):
        if self.pinned and self.worker is None:
            raise ValueError(f"shift {self.id!r} is pinned but has no worker")
        return self


# ---------------------------------------------------------------------------
# Constraints: a discriminated union GENERATED from the constraint specs
# ---------------------------------------------------------------------------
# One JSON model per spec class (optimaru.employee_scheduling.constraints), with the spec's
# own fields: the five knobs from ConstraintModelBase, the domain parameters (their
# bounds from the spec's `bounds`), and `name` as the discriminator. No second
# field list to drift.

_KNOBS = ("weight", "level", "exponent", "offset", "clip")


_CATALOG: dict[str, Any] | None = None


def _catalog() -> dict[str, Any]:
    """{name: constraint_info() row}: the C++ defaults, reward and flippability."""
    global _CATALOG
    if _CATALOG is None:
        _CATALOG = {row.name: row for row in _core.constraint_info()}
    return _CATALOG


def _a_real_number(value: Any) -> Any:
    """weight / exponent / offset take numbers only, as the spec does: not a bool, not a numeric string."""
    if isinstance(value, (bool, str, bytes)):
        raise ValueError(f"must be a number, not {value!r}")
    return value


_Weight = Annotated[float, Field(ge=0), BeforeValidator(_a_real_number)]
_Exponent = Annotated[float, Field(gt=0), BeforeValidator(_a_real_number)]
_Offset = Annotated[float, Field(allow_inf_nan=False), BeforeValidator(_a_real_number)]


class ConstraintModelBase(BaseModel):
    """One constraint as JSON: the spec's knobs and parameters; `to_spec()` is the spec.

    ``weight`` None = the component's default weight; ``level`` None = its
    default level, otherwise "hard" or "soft"; ``exponent`` > 0 shapes the cost;
    ``offset`` (finite, any sign) shifts that shaping and ``clip`` says what
    happens below the offset (True: only what lies beyond it counts; False:
    the literal ``(cost - offset) ** exponent``). A constraint is also a valid pick
    for ``DecomposedCalculator`` (it carries ``name`` / ``weight`` / ``level`` /
    ``exponent`` / ``offset`` / ``clip`` and ``params()``). The knobs take the
    values the spec takes: ``weight: true`` or ``"2"`` is refused here as the
    spec refuses it. ``clip: false`` with a non-zero ``offset`` is refused on
    hard (the constraint's ``level``, or its default level), in the engine's words,
    because hard 0 must mean no violation. Unknown keys are refused.
    """

    model_config = ConfigDict(extra="forbid", frozen=True)

    weight: _Weight | None = Field(default=None, description="None = the constraint's default weight")
    level: Literal["hard", "soft"] | None = Field(
        default=None, description='None = the default level; "hard" or "soft" (rewards refuse "hard")'
    )
    exponent: _Exponent = Field(default=1.0, description="sign-preserving power shaping of the cost")
    offset: _Offset = Field(
        default=0.0,
        description=(
            "shift of the shaping, per employee (a global constraint: its total); 0 = none. "
            "clip=true counts only what lies beyond it, clip=false shapes cost - offset as it is"
        ),
    )
    clip: StrictBool = Field(
        default=True,
        description=(
            "true = the threshold sign(c) * max(0, |c| - offset) ** exponent; false = the literal "
            "(c - offset) ** exponent, which charges every evaluated employee and rewards below the offset "
            "(refused on hard with a non-zero offset, because hard 0 must mean no violation)"
        ),
    )

    spec_class: ClassVar[type]

    def to_spec(self) -> _specs.Constraint:
        """The constraint spec this constraint states."""
        return self.spec_class(**{key: getattr(self, key) for key in type(self).model_fields if key != "name"})

    def params(self) -> dict[str, Any]:
        """The domain parameters (every field but name and the knobs), as the spec has them."""
        return self.to_spec().params()

    @model_validator(mode="after")
    def _spec_checks(self):
        # The spec's own checks (bounds) surface as a ValidationError, and so do
        # the level settings the C++ component declares (constraint_info()).
        spec = self.to_spec()
        row = _catalog().get(spec.name)
        if row is None:  # an Enterprise constraint: checked by its spec, scored on the API only
            level = spec.default_level if spec.level is None else str(spec.level)
            _check_literal_offset(spec.name, level, spec.offset, spec.clip, None)
            return self
        if spec.level == "hard" and row.reward:
            raise ValueError(f"constraint {spec.name!r} is a reward (raw cost <= 0) and cannot be hard")
        if spec.level is not None and spec.level != row.default_level and not row.level_flippable:
            raise ValueError(
                f"constraint {spec.name!r} is always {row.default_level}; level={str(spec.level)!r} is not allowed"
            )
        # The literal formula with an offset stays off hard (the engine's and
        # score()'s message); this use case has no medium level.
        level = row.default_level if spec.level is None else str(spec.level)
        _check_literal_offset(spec.name, level, spec.offset, spec.clip, None)
        return self


def _constraint_model(spec_class: type) -> type[ConstraintModelBase]:
    hints = typing.get_type_hints(spec_class)
    params: dict[str, Any] = {}
    for spec_field in dataclasses.fields(spec_class):
        if spec_field.name in _KNOBS:
            continue
        annotation = hints[spec_field.name]
        # A parameter that takes one of a few words (an Enterprise spec's kind is the tuple of
        # them) says so in the schema, so the API reference lists the words.
        allowed = getattr(spec_class, "kinds", {}).get(spec_field.name)
        if isinstance(allowed, tuple):
            annotation = Literal[allowed]
        if spec_field.name in spec_class.bounds:
            annotation = Annotated[annotation, Field(**spec_class.bounds[spec_field.name])]
        if spec_field.default_factory is not dataclasses.MISSING:
            params[spec_field.name] = (annotation, Field(default_factory=spec_field.default_factory))
        else:
            params[spec_field.name] = (annotation, spec_field.default)
    model = create_model(
        f"{spec_class.__name__}Model",
        __base__=ConstraintModelBase,
        __module__=__name__,
        name=(Literal[spec_class.name], spec_class.name),
        **params,
    )
    model.spec_class = spec_class
    model.__doc__ = spec_class.__doc__
    return model


#: {constraint name: its JSON constraint model}, in factory order (= CONSTRAINT_NAMES), then
#: ``disruption_cost`` (built from its pick's reference plan, not by the factory), then the
#: Enterprise ones (`constraints.ENTERPRISE_SPEC_CLASSES`): a request may name them and is sent to
#: the optimaru API as it is; a local solve raises optimaru.EnterpriseOnlyError.
CONSTRAINT_MODELS: dict[str, type[ConstraintModelBase]] = {
    spec.name: _constraint_model(spec)
    for spec in (*_specs.SPEC_CLASSES, _specs.DisruptionCost, *_specs.ENTERPRISE_SPEC_CLASSES)
}
# Each model is also a module attribute under its own name (<SpecClass>Model,
# e.g. MaxConsecutiveDaysCostModel), so constraints pickle (multi-start processes).
# Build constraints from the specs (or JSON) rather than naming these classes.
globals().update({model.__name__: model for model in CONSTRAINT_MODELS.values()})

#: A constraint as JSON: the union of every constraint model, discriminated by ``name``.
ConstraintModel = Annotated[Union[tuple(CONSTRAINT_MODELS.values())], Field(discriminator="name")]
_CONSTRAINT_ADAPTER: TypeAdapter = TypeAdapter(ConstraintModel)


def constraint_model(constraint: "str | type[_specs.Constraint]") -> type[ConstraintModelBase]:
    """The JSON constraint model of a constraint, by name or spec class."""
    name = constraint if isinstance(constraint, str) else constraint.name
    try:
        return CONSTRAINT_MODELS[name]
    except KeyError:
        raise ValueError(f"unknown constraint {name!r}; available: {', '.join(CONSTRAINT_MODELS)}") from None


def _as_constraint_data(constraint: Any) -> Any:
    """A spec instance -> its JSON form; anything else is left to pydantic."""
    if isinstance(constraint, _specs.Constraint):
        return {"name": constraint.name, **{knob: getattr(constraint, knob) for knob in _KNOBS}, **constraint.params()}
    return constraint


def default_constraints() -> list[ConstraintModelBase]:
    """The eight default constraints at their default weights (equal to the built-in score)."""
    return [CONSTRAINT_MODELS[spec.name]() for spec in _specs.get_constraints()]


# ---------------------------------------------------------------------------
# Request / response envelopes
# ---------------------------------------------------------------------------


class _Construction(StrictModel):
    employee_greedy: bool = True
    # Share of the time budget reserved for the post-local-search greedy hard-repair (local
    # search gets the rest); total wall time still honors the limit. Default 0 (off): local
    # search already returns its best-so-far near-feasible solution, and the extra pass does
    # not improve on it here.
    greedy_repair_budget_fraction: float = Field(default=0.0, ge=0.0, lt=0.9)


class _Acceptance(StrictModel):
    late_acceptance_size: int = Field(default=400, ge=1)


class _Strategies(StrictModel):
    ruin_recreate_weight: float = Field(default=0.0, ge=0)
    ruin_recreate_max_ruin: int = Field(default=12, ge=1)
    descent_weight: float = Field(default=0.02, ge=0)
    descent_max_sweeps: int = Field(default=4, ge=1)


class _CustomMoves(StrictModel):
    share: float = Field(default=0.30, ge=0, le=1)
    guided: bool = True
    smart_change: bool = False
    smart_change_candidate_count: int = Field(default=6, ge=1)
    employee_day_repair: bool = True
    employee_run_repair: bool = True
    employee_run_repair_max_days: int = Field(default=3, ge=1)
    employee_window: bool = True
    employee_window_max_days: int = Field(default=3, ge=1)
    employee_window_partners: int = Field(default=1, ge=1)
    employee_window_eligible_partners: bool = False
    employee_unassign: bool = False


class _Moves(MovesGroup):
    relocate_weight: float = Field(default=0.5, ge=0)
    list_swap_weight: float = Field(default=0.3, ge=0)
    two_opt_weight: float = Field(default=0.2, ge=0)
    or_opt_weight: float = Field(default=0.0, ge=0)
    tail_swap_weight: float = Field(default=0.0, ge=0)


class _Selection(StrictModel):
    # Temporal nearby selection: bias swap partners / descent pairs / related-ruin clusters
    # toward shifts starting close in time (where the pairwise hard constraints interact).
    # 0.65 measured best across roster sizes; 0.8 wins bigger on ~1000+-shift rosters.
    nearby_shifts: bool = True
    nearby_shifts_probability: float = Field(default=0.65, ge=0, le=1)


class _RuinRecreate(RuinRecreateGroup):
    employee_ruin: bool = True


#: What a portfolio entry may change, as ``group.name``: search settings only. The time budget,
#: the stop limits, the seed and the callback stay with the request, so a request cannot widen
#: its own budget through a portfolio.
_PORTFOLIO_KEYS = frozenset(
    {f"construction.{n}" for n in _Construction.model_fields}
    | {f"acceptance.{n}" for n in _Acceptance.model_fields}
    | {f"perturbation.{n}" for n in PerturbationGroup.model_fields}
    | {f"ruin_recreate.{n}" for n in _RuinRecreate.model_fields}
    | {f"strategies.{n}" for n in _Strategies.model_fields}
    | {f"custom_moves.{n}" for n in _CustomMoves.model_fields}
    | {f"moves.{n}" for n in ("change_weight", "swap_weight")}
    | {f"selection.{n}" for n in _Selection.model_fields}
)


class SolverSettings(StrictModel):
    """Employee scheduling's search settings: a ``SolverConfig`` in JSON, by group (`optimaru._config`).

    The groups hold the config's settings under its names (``{"perturbation": {"min_ruin_fraction": 0.05}}``).
    ``random_seed`` and ``stop_at_first_feasible`` are the request's own fields under another
    name; ``multi_start``, ``portfolio`` and ``select_coverage_divisor`` steer the starts.
    """

    random_seed: int = 0
    stop_at_first_feasible: bool = False

    construction: _Construction = Field(default_factory=_Construction)
    stop: StopGroup = Field(default_factory=StopGroup)
    perturbation: PerturbationGroup = Field(default_factory=PerturbationGroup)
    strategies: _Strategies = Field(default_factory=_Strategies)
    custom_moves: _CustomMoves = Field(default_factory=_CustomMoves)
    moves: _Moves = Field(default_factory=_Moves)
    selection: _Selection = Field(default_factory=_Selection)
    acceptance: _Acceptance = Field(default_factory=_Acceptance)
    ruin_recreate: _RuinRecreate = Field(default_factory=_RuinRecreate)

    # Multi-start: run this many independent solves (seed = random_seed + i) in parallel
    # processes and keep the best. The metaheuristic has real run-to-run variance, so best-of-n
    # is a cheap, reliable quality lift. 1 (default) = a single solve.
    # `ScheduleRequest.parallel_solver_count` asks for the same thing; the larger of the two applies.
    multi_start: int = Field(default=1, ge=1)

    # Portfolio multi-start: per-start overrides, cycled across the n starts (start i uses
    # portfolio[i % len]). Each entry is settings by group, as ``solver_parameters`` are
    # (``{"acceptance": {"late_acceptance_size": 800}}``), limited to the search settings of
    # _PORTFOLIO_KEYS; anything else is rejected here. Diversifying the search makes the starts
    # explore complementary basins instead of n seeds of one config, which -- paired with a
    # true-objective selector -- lifts the hardest instances at no cost to the easy ones.
    # Empty (default) => every start identical.
    portfolio: list[dict[str, dict[str, Any]]] = Field(default_factory=list)

    # Multi-start SELECTION correction. When a caller inflates a constraint's weight for the
    # search (e.g. multiplies the shift_coverage_cost weight to prevent under-fill), the reported
    # soft score no longer tracks the true objective, so picking the best-of-n by that score
    # picks the wrong winner. This divisor un-inflates the shift_coverage_cost soft cost when
    # ranking candidates (selection only; the solved scores are untouched), so best-of-n is
    # chosen on the faithful objective. 1.0 = no correction (default); set it to the multiplier used.
    select_coverage_divisor: float = Field(default=1.0, gt=0)

    @field_validator("portfolio")
    @classmethod
    def _valid_portfolio_keys(cls, portfolio):
        for index, overrides in enumerate(portfolio):
            unknown = {f"{g}.{n}" for g, settings in overrides.items() for n in settings} - _PORTFOLIO_KEYS
            if unknown:
                raise ValueError(f"portfolio[{index}]: settings cannot be overridden per start: {sorted(unknown)}")
        return portfolio


class SchedulingInput(BaseModel):
    # validate_assignment: `input.constraints = [MaxConsecutiveDaysCost(...)]` after
    # construction goes through the same validators as the constructor.
    model_config = ConfigDict(extra="forbid", validate_assignment=True, validate_by_name=True, validate_by_alias=True)

    workers: list[WorkerModel] = Field(description="The people who can work.")
    shifts: list[ShiftModel] = Field(description="The shifts to cover, each by one worker.")
    # Constraint specs or their JSON form; a constraint may repeat (each entry is its
    # own instance), and the list may not be empty.
    constraints: list[ConstraintModel] = Field(
        default_factory=default_constraints,
        validation_alias=AliasChoices("constraints", "rules"),
        description="The constraints to score. Alias: rules.",
    )

    def model_copy(self, *, update=None, deep: bool = False):
        """`BaseModel.model_copy`, with ``rules`` in ``update`` read as ``constraints``; both
        together are refused."""
        if update and "rules" in update:
            if "constraints" in update:
                raise ValueError("constraints and rules are the same field: give one")
            update = {("constraints" if name == "rules" else name): value for name, value in update.items()}
        return super().model_copy(update=update, deep=deep)

    @property
    def rules(self) -> list:
        """Alias of `constraints`, the name of earlier versions."""
        return self.constraints

    @rules.setter
    def rules(self, value) -> None:
        self.constraints = value

    @field_validator("constraints", mode="before")
    @classmethod
    def _specs_as_constraints(cls, constraints):
        if isinstance(constraints, (list, tuple)):
            return [_as_constraint_data(constraint) for constraint in constraints]
        return constraints

    @field_validator("constraints")
    @classmethod
    def _a_selection(cls, constraints):
        # As in get_constraints(): an empty list is an error.
        _specs.get_constraints([constraint.to_spec() for constraint in constraints])
        return constraints

    @model_validator(mode="after")
    def _unique_ids(self):
        for kind, items in (("worker", self.workers), ("shift", self.shifts)):
            ids = [x.id for x in items]
            if len(ids) != len(set(ids)):
                raise ValueError(f"duplicate {kind} ids")
        return self

    @model_validator(mode="after")
    def _known_workers(self):
        workers = {worker.id for worker in self.workers}
        for shift in self.shifts:
            if shift.worker is not None and shift.worker not in workers:
                raise ValueError(f"shift {shift.id!r} pre-assigned to unknown worker {shift.worker!r}")
        return self


class ScheduleRequest(SolveRequest):
    """The scheduling problem with the settings of one solve (see `SolveRequest` for the shared ones).

    ``parallel_solver_count`` (alias ``num_workers``) and ``settings.multi_start`` ask for the
    same thing, independent starts in parallel processes: the larger of the two applies,
    and each start gets the full ``time_limit_seconds``. ``settings`` holds the search
    options of this use case. Its ``random_seed`` and ``stop_at_first_feasible`` are the
    request's own fields under another name. When the request is built, one given at the
    top level wins and one given only in ``settings`` is taken up, so both say the same.
    After that, a value set at the top level is the one used; until one is set there,
    a change to ``settings`` is. A request read back from its own JSON has the top-level
    fields set, so there the top level is the one to change. A dump writes the value in
    use to both places.

    ``solver_parameters`` are applied after ``settings``, so a field named in both takes the
    value in ``solver_parameters``. Two things come later still and win over it: the stop
    target (``settings.stop.target_score``, or ``stop_at_first_feasible``) and the per-start
    ``settings.portfolio`` overrides. The request keeps a synced copy of the ``settings`` it
    was built with, so change ``request.settings``, not the object that was passed in.
    """

    model_input: SchedulingInput = Field(description="The problem to solve.")
    settings: SolverSettings = Field(default_factory=SolverSettings)

    @model_validator(mode="after")
    def _one_seed_and_target(self):
        given = self.model_fields_set
        in_settings = self.settings.model_fields_set
        updates = {}
        for name in ("random_seed", "stop_at_first_feasible"):
            if name not in given and name in in_settings:
                object.__setattr__(self, name, getattr(self.settings, name))
            updates[name] = getattr(self, name)
        # Written past pydantic's __setattr__, as the fields above: syncing is not the caller
        # setting `settings`, so it stays out of model_fields_set.
        object.__setattr__(self, "settings", self.settings.model_copy(update=updates))
        return self

    @model_serializer(mode="wrap")
    def _dump_one_seed_and_target(self, handler):
        """A dump says the seed and the target this request solves with in both places, so the
        request read back from it solves the same way."""
        data = handler(self)
        for name in ("random_seed", "stop_at_first_feasible"):
            value = self._effective(name)
            if name in data:
                data[name] = value
            if isinstance(data.get("settings"), dict) and name in data["settings"]:
                data["settings"][name] = value
        return data

    def _effective(self, name: str):
        """The seed or the target of this solve: the top-level field once it was given or set,
        else what ``settings`` says, which may have been set after construction."""
        return getattr(self, name) if name in self.model_fields_set else getattr(self.settings, name)


class ShiftAssignmentModel(BaseModel):
    shift_id: str = Field(description="Id of the shift.")
    start: int = Field(description="The shift's start, in minutes from day 0 00:00.")
    end: int = Field(description="The shift's end, in minutes from day 0 00:00.")
    location: str = Field(default="", description="The shift's location.")
    required_skill: str = Field(default="", description="The skill the shift needs; empty is none.")


class ConstraintTotal(BaseModel):
    """Weighted cost of one constraint instance in the final schedule (positive =
    penalizing, negative = rewarding) — the score explanation. ``name`` is the
    constraint name (``"shift_coverage_cost"``); ``label`` tells the instances
    of a parametrized constraint apart (``"Shift coverage[Skill A 1..inf]"``; empty
    for a constraint without one)."""

    name: str = Field(description="The constraint's name.")
    label: str = Field(
        default="",
        description="Tells the instances of one constraint apart; empty for a constraint without parameters.",
    )
    cost: float = Field(description="Its weighted cost in the schedule: positive is a penalty, negative a reward.")
    level: Literal["hard", "medium", "soft"] = Field(default="soft", description="The score level it counts on.")
    is_hard: bool = Field(description="Whether `level` is hard.")


class ScheduleSolution(BaseModel):
    model_config = ConfigDict(validate_by_name=True, validate_by_alias=True)

    schedule: dict[str, list[ShiftAssignmentModel]] = Field(description="Worker id -> the shifts they work.")
    unassigned: list[str] = Field(default_factory=list, description="Ids of the shifts nobody works.")
    score_hard: int = Field(description="The hard score, 0 when no hard constraint is broken and negative otherwise.")
    score_soft: float = Field(description="The soft score, the higher the better.")
    feasible: bool = Field(description="Whether no hard constraint is broken.")
    constraint_totals: list[ConstraintTotal] = Field(
        default_factory=list,
        validation_alias=AliasChoices("constraint_totals", "rule_totals"),
        description="Weighted cost of each constraint instance. Alias: rule_totals.",
    )

    @property
    def rule_totals(self) -> list[ConstraintTotal]:
        """Alias of `constraint_totals`, the name of earlier versions."""
        return self.constraint_totals


# ---------------------------------------------------------------------------
# Bridging + the one-call entry point
# ---------------------------------------------------------------------------


def to_schedule(model_input: SchedulingInput) -> "_core.EmployeeSchedule":
    """Build the C++ EmployeeSchedule from the pydantic input (pre-assigned
    `shift.worker` ids become the starting assignment)."""
    workers = []
    for w in model_input.workers:
        emp = _core.Employee(
            w.id,
            set(w.skills),
            set(w.unavailable_dates),
            set(w.undesired_dates),
            set(w.desired_dates),
        )
        if w.desired_shifts:
            emp.desired_shifts = {(int(d), str(loc)) for d, loc in w.desired_shifts}
        workers.append(emp)
    index_of = {w.id: i for i, w in enumerate(model_input.workers)}
    shifts = []
    for s in model_input.shifts:
        shift = _core.Shift(s.id, s.start, s.end, s.location, s.required_skill)
        if s.worker is not None:
            if s.worker not in index_of:
                raise ValueError(f"shift {s.id!r} pre-assigned to unknown worker {s.worker!r}")
            shift.employee_index = index_of[s.worker]
        if s.pinned:
            if s.worker is None:
                raise ValueError(f"shift {s.id!r} is pinned but has no worker")
            shift.pinned = True
        shifts.append(shift)
    return _core.EmployeeSchedule(workers, shifts)


def _read_solution(solution: "ScheduleSolution | Mapping[str, Any]", model_input: SchedulingInput):
    """Check a solution against the problem's ids; returns ({shift id: worker id},
    the shift ids it lists as unassigned)."""
    data = solution.model_dump(mode="json") if isinstance(solution, ScheduleSolution) else solution
    if not isinstance(data, Mapping) or not isinstance(data.get("schedule"), Mapping):
        raise ValueError("solution must be a ScheduleSolution or a dict with a 'schedule' mapping")
    unassigned = data.get("unassigned", [])
    if not isinstance(unassigned, list):
        raise ValueError(f"solution: 'unassigned' must be a list of shift ids, got {unassigned!r}")

    worker_ids = {worker.id for worker in model_input.workers}
    shift_ids = {shift.id for shift in model_input.shifts}
    assigned: dict[str, str] = {}
    for worker, entries in data["schedule"].items():
        if worker not in worker_ids:
            raise ValueError(f"solution: unknown worker {worker!r}")
        if not isinstance(entries, list):
            raise ValueError(f"worker {worker!r}: assignments must be a list, got {entries!r}")
        for entry in entries:
            shift_id = entry.get("shift_id") if isinstance(entry, Mapping) else None
            if not isinstance(shift_id, str):
                raise ValueError(f"worker {worker!r}: an assignment needs a shift_id, got {entry!r}")
            if shift_id not in shift_ids:
                raise ValueError(f"worker {worker!r}: unknown shift {shift_id!r}")
            if shift_id in assigned:
                raise ValueError(f"shift {shift_id!r} is assigned twice: {assigned[shift_id]!r} and {worker!r}")
            assigned[shift_id] = worker
    for shift_id in unassigned:
        if not isinstance(shift_id, str) or shift_id not in shift_ids:
            raise ValueError(f"solution: unknown unassigned shift {shift_id!r}")
        if shift_id in assigned:
            raise ValueError(f"shift {shift_id!r} is both assigned to {assigned[shift_id]!r} and unassigned")
    return assigned, set(unassigned)


def with_initial_solution(
    problem: ScheduleRequest,
    solution: "ScheduleSolution | Mapping[str, Any]",
) -> ScheduleRequest:
    """A new request whose solve starts from `solution`; `problem` is not changed.

    `solution` is what `solve_request` returns: a `ScheduleSolution` or the plain
    dict of `model_dump(mode="json")`. Workers and shifts are matched by id, never
    by position, and an assignment is read for its `shift_id` only.

    Each shift's `ShiftModel.worker` becomes what the solution says, so the solve
    starts there instead of constructing it. A partial solution is fine: a shift
    it leaves out, or lists as `unassigned`, loses any earlier `worker` and is
    placed by normal construction, and nothing else is. A complete solution leaves
    construction nothing to do. Local search may still move a shift afterwards;
    use `pinned` to fix one.

    A pinned shift keeps its worker, whether the solution mentions it or not.

    Raises ValueError, naming the worker or shift, for an unknown id, a shift
    assigned twice or both assigned and unassigned, a malformed assignment, or a
    pinned shift the solution moves away from its worker or unassigns.
    """
    model_input = problem.model_input
    assigned, unassigned = _read_solution(solution, model_input)
    for shift in model_input.shifts:
        if shift.pinned and (shift.id in unassigned or assigned.get(shift.id, shift.worker) != shift.worker):
            raise ValueError(f"shift {shift.id!r} is pinned to {shift.worker!r}; the solution cannot change it")

    seeded = problem.model_copy(deep=True)
    for shift in seeded.model_input.shifts:
        if not shift.pinned:
            shift.worker = assigned.get(shift.id)
    return seeded


def disruption(
    request: ScheduleRequest,
    solution: "ScheduleSolution | Mapping[str, Any]",
    reference: "ScheduleSolution | Mapping[str, Any]",
) -> DisruptionReport:
    """How far `solution` moved from `reference`, two solutions of `request` matched by shift and worker id.

    ``changed`` is the shifts with another employee than in `reference`, or now unassigned (what
    `DisruptionCost` counts), ``by_unit`` the same by the worker id who had them. `reference` may be
    a plan of an earlier request (`disruption_reference`)."""
    plan = to_schedule(with_initial_solution(request, solution).model_input)
    earlier = disruption_reference(request, reference)
    units = [worker.id for worker in request.model_input.workers]
    return disruption_report(_core.constraint_costs, _specs.DisruptionCost, plan, earlier, units)


def disruption_reference(
    request: ScheduleRequest, reference: "ScheduleSolution | Mapping[str, Any]"
) -> "_core.EmployeeSchedule":
    """The reference of a ``DisruptionCost`` pick on `request`: `reference` (a solution of an earlier
    request, or its JSON) as the engine reads it, matched by worker and shift id.

    What the request no longer has drops out: the assignments of a worker it does not list, and
    shifts it does not list. So does what a pin of `request` decides (a pinned shift keeps its
    worker whatever the reference said: that change is the planner's, not the solve's). Shifts the
    reference does not assign (new ones, or unassigned there) never count. The solve calls it for a
    ``DisruptionCost`` reference given as a solution."""
    data = reference.model_dump(mode="json") if isinstance(reference, BaseModel) else dict(reference)
    workers = {worker.id for worker in request.model_input.workers}
    shifts = {shift.id: shift for shift in request.model_input.shifts}

    def kept(shift_id: str, worker: str | None) -> bool:
        shift = shifts.get(shift_id)
        return shift is not None and not (shift.pinned and shift.worker != worker)

    data["schedule"] = {
        worker: [item for item in items if kept(item["shift_id"], worker)]
        for worker, items in data.get("schedule", {}).items()
        if worker in workers
    }
    data["unassigned"] = [shift_id for shift_id in data.get("unassigned", []) if kept(shift_id, None)]
    return to_schedule(with_initial_solution(request, data).model_input)


def _constraint_specs(constraints: list) -> list[_specs.Constraint]:
    """The specs of a constraint list, also when items reached it without validation.

    ``SchedulingInput`` validates on construction and on assignment, but an
    in-place edit (``input.constraints.append(spec)``) bypasses pydantic; a spec or
    a JSON dict found there is accepted (and checked) all the same.
    """
    specs = []
    for constraint in constraints:
        if isinstance(constraint, ConstraintModelBase):
            specs.append(constraint.to_spec())
        elif isinstance(constraint, _specs.Constraint):
            specs.append(constraint)
        else:
            specs.append(_CONSTRAINT_ADAPTER.validate_python(constraint).to_spec())
    return _specs.get_constraints(specs)


def _build_and_solve(request: ScheduleRequest, seed: int, overrides: dict | None = None) -> ScheduleSolution:
    """One solve at a fixed random seed — the building block for multi-start.

    ``overrides`` sets extra SolverConfig attributes for THIS start only (used by
    portfolio multi-start to diversify per-start search behaviour, e.g. a
    different late_acceptance_size / ruin fraction). Applied last, so it wins."""
    model_input = request.model_input
    schedule = to_schedule(model_input)
    specs = compile_references(
        _constraint_specs(model_input.constraints),
        lambda plan: disruption_reference(request, plan),
    )
    calc = _core.DecomposedCalculator(specs)

    cfg = _core.SolverConfig()
    cfg.stop.time_limit_seconds = request.time_limit_seconds
    cfg.run.random_seed = seed
    cfg.run.full_assert = request.full_assert
    write_groups(request.settings, cfg)
    apply_solver_parameters(cfg, request.solver_parameters)
    cfg.custom_moves = move_libraries_of(request)
    if request._effective("stop_at_first_feasible"):
        cfg.stop.target_score = FIRST_FEASIBLE_LIMIT
    if request.settings.stop.target_score is not None:
        cfg.stop.target_score = request.settings.stop.target_score
    set_nested(cfg, overrides or {})  # per-start portfolio diversification
    _core.Solver(cfg).solve(schedule, calc)

    per_worker: dict[str, list[ShiftAssignmentModel]] = {w.id: [] for w in model_input.workers}
    unassigned: list[str] = []
    for spec, e in zip(model_input.shifts, schedule.assignment()):
        if e < 0:
            unassigned.append(spec.id)
            continue
        per_worker[model_input.workers[e].id].append(
            ShiftAssignmentModel(
                shift_id=spec.id,
                start=spec.start,
                end=spec.end,
                location=spec.location,
                required_skill=spec.required_skill,
            )
        )
    for assignments in per_worker.values():
        assignments.sort(key=lambda a: a.start)

    score = schedule.score
    return ScheduleSolution(
        schedule=per_worker,
        unassigned=unassigned,
        score_hard=score.hard,
        score_soft=score.soft,
        feasible=score.is_feasible(),
        constraint_totals=[ConstraintTotal(**t) for t in calc.constraint_totals()],
    )


def _ms_worker(args):
    request, seed, *rest = args
    overrides = rest[0] if rest else None
    return _build_and_solve(request, seed, overrides)


def _solve_in_processes(jobs: list, max_workers: int) -> list[ScheduleSolution] | None:
    """Run the starts in forked processes; None if processes cannot be used here.

    Only that one case returns None. An error raised by a start itself, such as a
    bad configuration, comes straight back to the caller: rerunning it would fail
    the same way after spending the time budget again."""
    try:
        import multiprocessing as mp
        from concurrent.futures import ProcessPoolExecutor
        from concurrent.futures.process import BrokenProcessPool

        # A daemonic process (a multiprocessing.Pool worker) may not have children.
        if mp.current_process().daemon:
            return None
        # 'fork' avoids re-running the caller's __main__ (which 'spawn' does,
        # breaking calls from a REPL/stdin/notebook) and gives true parallelism.
        # ValueError: no fork on this platform (e.g. Windows). The others: no
        # working semaphores to build the pool's queues with.
        pool = ProcessPoolExecutor(max_workers=max_workers, mp_context=mp.get_context("fork"))
    except (ValueError, OSError, NotImplementedError, ImportError):
        return None

    with pool:
        try:
            futures = [pool.submit(_ms_worker, job) for job in jobs]
        except (OSError, BrokenProcessPool):  # fork itself failed
            return None
        try:
            return [future.result() for future in futures]
        except BrokenProcessPool:  # a worker process died
            return None


# The worker parameters that act only through a cost: (field, the cost that reads it).
_WORKER_COSTS = (
    ("unavailable_dates", "employee_unavailability_cost"),
    ("undesired_dates", "undesired_day_cost"),
    ("desired_dates", "desired_day_cost"),
    ("desired_shifts", "desired_shift_cost"),
)


def parameter_uses(model_input: SchedulingInput) -> list[ParameterUse]:
    """The parameters `model_input` sets away from their defaults that act only through a cost.

    `solve_request` refuses a request whose constraints (``model_input.constraints``, or the
    ``constraints`` it is given) hold none of a parameter's costs
    (`optimaru._constraint.require_costs`). `desired_shift_cost` is off by default, so a
    worker's `desired_shifts` needs it picked. The table is in the use-case guide
    ("Parameters and their costs", docs/use-cases/README.md)."""
    uses = []
    for worker in model_input.workers:
        for field, cost in _WORKER_COSTS:
            if getattr(worker, field):
                uses.append(ParameterUse(f"worker {worker.id}", field, [], (cost,)))
    for shift in model_input.shifts:
        if shift.required_skill:
            uses.append(ParameterUse(f"shift {shift.id}", "required_skill", "", ("required_skill_cost",)))
    return uses


def _with_constraints(request: ScheduleRequest, constraints) -> ScheduleRequest:
    """`request` with ``constraints`` as its ``model_input.constraints``. The request given is not changed."""
    if isinstance(constraints, _core.DecomposedCalculator):
        raise TypeError("solve_request takes constraints as a list of specs, not a DecomposedCalculator")
    constraints = list(constraints)  # a generator is read once
    if any(isinstance(constraint, str) for constraint in constraints):
        raise TypeError("solve_request takes constraints as specs (or their JSON dicts), not as names")
    # A copy with the one field replaced: assignment validates the new list only.
    model_input = request.model_input.model_copy()
    model_input.constraints = constraints
    return request.model_copy(update={"model_input": model_input})


def _for_the_api(request: ScheduleRequest, constraints) -> ScheduleRequest:
    """`request` as the optimaru API takes it: the selection inside it, every pick a constraint model.

    Assigning the list validates it, so a spec that reached ``model_input.constraints``
    through an in-place edit is sent with its name, like the ones the request was built with.
    """
    return _with_constraints(request, request.model_input.constraints if constraints is None else constraints)


@_api.request_solve("employee-scheduling", "ScheduleSolution", prepare=_for_the_api)
def solve_request(
    request: ScheduleRequest,
    *,
    constraints=None,
    select: Callable[[list[ScheduleSolution]], ScheduleSolution] | None = None,
) -> ScheduleSolution:
    """Solve a pydantic request end-to-end and return the pydantic solution.

    ``constraints``, a list of constraint specs (see `optimaru.employee_scheduling.constraints`)
    as ``solve`` takes it, replaces ``request.model_input.constraints`` for this solve; None scores
    the request's own constraints. The request is not changed.

    ``request.parallel_solver_count`` or ``settings.multi_start`` > 1 runs that many
    independent solves (the larger of the two; seeds ``random_seed + i``) in
    parallel processes and returns the best-scoring one. Each start gets the
    full ``time_limit_seconds`` and at most one start per core runs at a time. The
    metaheuristic has real run-to-run variance, so best-of-n is a cheap,
    reliable quality lift (and uses the extra cores). 1 (default) is a single
    solve.

    Parallel starts are forked. Forking a process that runs other threads is
    unsafe: the child gets a copy of any lock another thread held and can hang
    on it, Python 3.12+ warns with a DeprecationWarning, and macOS system
    libraries may abort in the child. From a threaded host, call this in a
    subprocess of its own, or stay at one start. A single start does not fork,
    and releases the GIL while it solves.

    Where processes cannot be used (no fork, a daemonic process) or a worker
    dies, the starts run one after another, so the wall time can reach n times
    ``time_limit_seconds``. An error raised by a start is not retried.

    ``select`` lets the caller pick the best-of-n candidate itself (given the
    full list of solutions) instead of the built-in faithful-score key -- e.g.
    to rank candidates on an external objective the internal score only
    approximates. Ignored for a single start.

    A request that sets a parameter whose costs its constraints leave out is refused with
    ValueError (`parameter_uses`): the solve would not score it. ``es.solve`` on a compiled
    schedule is not checked."""
    if constraints is not None:
        request = _with_constraints(request, constraints)
    # No check_picks: the picks of a request are validated with its model already.
    require_costs(parameter_uses(request.model_input), request.model_input.constraints)
    n = max(request.parallel_solver_count, request.settings.multi_start)
    if n <= 1:
        return _build_and_solve(request, request._effective("random_seed"))

    # Portfolio multi-start: start i uses seed random_seed+i AND per-start config
    # overrides portfolio[i % len] (diversifying late_acceptance_size / ruin
    # aggressiveness so the n starts explore complementary basins rather than
    # n seeds of one identical config). Empty portfolio => all identical.
    port = request.settings.portfolio
    seed = request._effective("random_seed")
    jobs = [(request, seed + i, port[i % len(port)] if port else {}) for i in range(n)]
    solutions = _solve_in_processes(jobs, min(n, os.cpu_count() or 1))
    if solutions is None:
        # Sequential best-of-n, so the feature always works, just without the
        # parallel speedup.
        solutions = [_build_and_solve(r, s, o) for r, s, o in jobs]
    if select is not None:
        return select(solutions)

    # Higher score is better: hard first (<= 0, closer to 0), then FAITHFUL soft.
    # The faithful soft un-inflates the search-boosted shift_coverage_cost
    # (divide that cost by the divisor) so the winner is the best on the true
    # objective, not on the boosted internal score. div = 1 => plain score_soft.
    div = request.settings.select_coverage_divisor

    def _faithful_key(s: ScheduleSolution) -> tuple[int, float]:
        if div == 1.0:
            return (s.score_hard, s.score_soft)
        cov = sum(t.cost for t in s.constraint_totals if t.is_hard is False and t.name == "shift_coverage_cost")
        # constraint_totals cost is positive for penalties; score_soft is its negative.
        # Removing the boost inflation (cov -> cov/div) lifts the soft score by
        # the inflated excess cov*(1 - 1/div).
        return (s.score_hard, s.score_soft + cov * (1.0 - 1.0 / div))

    return max(solutions, key=_faithful_key)


# The names of earlier versions, kept as aliases.
Rule = ConstraintModel
RuleBase = ConstraintModelBase
RuleTotal = ConstraintTotal
RULE_MODELS = CONSTRAINT_MODELS
rule_model = constraint_model
default_rules = default_constraints


def recommend_request(
    request: ScheduleRequest, shift_id: str, *, top: int = 5, constraints=None
) -> list[dict[str, Any]]:
    """The best ``top`` workers for one shift in the request's schedule, best first, as JSON values.

    The schedule is the shifts' ``worker`` (`with_initial_solution` writes a solved schedule
    into them); a shift without one is unassigned. Each row is
    `optimaru.employee_scheduling.recommend_placements`'s: ``"value"`` (the worker id),
    ``"score"`` (as a string), ``"score_change"`` ([hard, soft]) and ``"constraints"``.
    ``constraints`` replaces the request's own constraints, as for `solve_request`. Local and
    read-only: never sent to the optimaru API.
    """
    if constraints is not None:
        request = _with_constraints(request, constraints)
    schedule = to_schedule(request.model_input)
    specs = _constraint_specs(request.model_input.constraints)
    return _placements.as_json(_core.recommend_placements(schedule, shift_id, top=top, constraints=specs))


def explain_request(request: ScheduleRequest, *, constraints=None) -> dict[str, Any]:
    """What each assigned shift costs and what keeps each unassigned one out, as JSON values.

    `optimaru.employee_scheduling.explain_placements` on the request's schedule (the shifts'
    ``worker``): an assigned shift's row moves it to its best other worker
    (``"alternative"``), an unassigned one's is its best worker and the constraints in the
    way (``"blocked_by"``); pinned shifts are listed under ``"skipped"``. Local and read-only.
    """
    if constraints is not None:
        request = _with_constraints(request, constraints)
    schedule = to_schedule(request.model_input)
    specs = _constraint_specs(request.model_input.constraints)
    return _placements.as_json(_core.explain_placements(schedule, constraints=specs))
