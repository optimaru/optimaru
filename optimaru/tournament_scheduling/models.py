"""The tournament schedule as a pydantic model, the JSON contract. Teams and days are referred to by their position
in the list.

`to_core()` builds the engine's `TournamentSchedule`, `from_core()` the model back, with teams and score::

    from optimaru.tournament_scheduling.models import TournamentScheduleModel, generate_demo_data

    model = generate_demo_data()
    clone = TournamentScheduleModel.model_validate_json(model.model_dump_json())
    schedule = clone.to_core()

``score_soft`` is ``-(medium unfairness * 1e6 + soft unfairness)``.
"""

import random

from pydantic import Field, model_validator

from .._constraint import ParameterUse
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
    "DayModel",
    "TeamAssignmentModel",
    "TeamModel",
    "TournamentScheduleModel",
    "TournamentScheduleRequest",
    "UnavailabilityPenaltyModel",
    "disruption",
    "disruption_reference",
    "generate_demo_data",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class TeamModel(StrictModel):
    """A team, identified by its position in the list. Results name it by `name`: a solve refuses two teams with
    one name.
    """

    name: str


class DayModel(StrictModel):
    """A match day. date_index is for information only; references use the position in the list."""

    date_index: int = Field(ge=0)


class UnavailabilityPenaltyModel(StrictModel):
    """The team cannot play on the day: one hard point when it has at least one slot there."""

    team: int = Field(ge=0)
    day: int = Field(ge=0)


class TeamAssignmentModel(StrictModel):
    """A match slot of a day. `team` is the decision (None = unassigned). ids must be unique: a solve refuses a
    repeated one.
    """

    id: int
    day: int = Field(ge=0)
    index_in_day: int = Field(default=0, ge=0)
    team: int | None = None
    pinned: bool = False


class TournamentScheduleModel(StrictModel):
    """The problem and its solution. `score` is a read-only result."""

    teams: list[TeamModel]
    days: list[DayModel]
    unavailability_penalties: list[UnavailabilityPenaltyModel] = Field(default_factory=list)
    team_assignments: list[TeamAssignmentModel] = Field(default_factory=list)
    score_hard: int | None = None
    score_soft: float | None = None

    @model_validator(mode="after")
    def _check_indices(self):
        """The engine refuses a position out of range too. A penalty has no id, so its errors give its place in the
        list.
        """
        team_count = len(self.teams)
        day_count = len(self.days)
        valid_teams = valid_positions(team_count)
        valid_days = valid_positions(day_count)
        for position, penalty in enumerate(self.unavailability_penalties):
            if not 0 <= penalty.team < team_count:
                raise ValueError(
                    f"unavailability penalty {position}: team {penalty.team!r} is out of range {valid_teams}"
                )
            if not 0 <= penalty.day < day_count:
                raise ValueError(f"unavailability penalty {position}: day {penalty.day!r} is out of range {valid_days}")
        for assignment in self.team_assignments:
            if not 0 <= assignment.day < day_count:
                raise ValueError(
                    f"team assignment {assignment.id!r}: day {assignment.day!r} is out of range {valid_days}"
                )
            if assignment.team is not None and not 0 <= assignment.team < team_count:
                raise ValueError(
                    f"team assignment {assignment.id!r}: team {assignment.team!r} is out of range {valid_teams}"
                )
        return self

    def to_core(self) -> "_core.TournamentSchedule":
        """The engine object of this model. The score is not passed on: the engine recomputes it."""
        self._check_indices()  # the fields stay mutable after validation
        return _core.TournamentSchedule(
            [_core.Team(t.name) for t in self.teams],
            [_core.Day(d.date_index) for d in self.days],
            [_core.UnavailabilityPenalty(p.team, p.day) for p in self.unavailability_penalties],
            [
                _core.TeamAssignment(
                    a.id,
                    a.day,
                    index_in_day=a.index_in_day,
                    team=-1 if a.team is None else a.team,
                    pinned=a.pinned,
                )
                for a in self.team_assignments
            ],
        )

    @classmethod
    def from_core(cls, schedule: "_core.TournamentSchedule") -> "TournamentScheduleModel":
        """The model of an engine object, with its assignment and score."""
        return cls(
            teams=[TeamModel(name=t.name) for t in schedule.teams],
            days=[DayModel(date_index=d.date_index) for d in schedule.days],
            unavailability_penalties=[
                UnavailabilityPenaltyModel(team=p.team, day=p.day) for p in schedule.unavailability_penalties
            ],
            team_assignments=[
                TeamAssignmentModel(
                    id=a.id,
                    day=a.day,
                    index_in_day=a.index_in_day,
                    team=None if a.team < 0 else a.team,
                    pinned=a.pinned,
                )
                for a in schedule.team_assignments
            ],
            score_hard=schedule.score.hard,
            score_soft=schedule.score.soft,
        )


def _pick(rng: random.Random, n: int) -> int:
    """An index in [0, n). Built on random(), whose output Python guarantees per seed."""
    return int(rng.random() * n)


def generate_demo_data() -> TournamentScheduleModel:
    """The demo instance: 7 teams, 18 days x 4 slots = 72 assignments, 12 unavailable days. Always the same
    (seeded).
    """
    rng = random.Random(0)
    teams = ["Maarten", "Geoffrey", "Lukas", "Chris", "Fred", "Radek", "Maciej"]
    day_count = 18
    penalties: list[UnavailabilityPenaltyModel] = []
    while len(penalties) < 12:
        team = _pick(rng, len(teams))
        day = _pick(rng, day_count)
        if all(p.team != team or p.day != day for p in penalties):
            penalties.append(UnavailabilityPenaltyModel(team=team, day=day))
    assignments = [TeamAssignmentModel(id=d * 4 + i, day=d, index_in_day=i) for d in range(day_count) for i in range(4)]
    return TournamentScheduleModel(
        teams=[TeamModel(name=name) for name in teams],
        days=[DayModel(date_index=d) for d in range(day_count)],
        unavailability_penalties=penalties,
        team_assignments=assignments,
    )


demo_data = generate_demo_data  # the name before 0.5.1


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Assignments are matched by id. One left out is unassigned and placed by the construction; a complete
    solution is the start as it is. Pinned assignments keep their team on `problem`.

    `team` is a position in `teams`, so it is only valid for the same teams in the same order. Raises ValueError
    for other teams, an unknown or repeated id and a `team` outside 0..team_count - 1 (None = unassigned).
    """
    if not isinstance(problem, TournamentScheduleModel):
        raise TypeError(f"problem must be a TournamentScheduleModel: {type(problem)!r}")
    solved = solution_dict(solution)
    require_same_order(solved, "teams", [t.name for t in problem.teams], key="name")
    assignments = entities_by_id(solved, "team_assignments", [a.id for a in problem.team_assignments])
    value_count = len(problem.teams)
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_soft = None
    for assignment in seeded.team_assignments:
        if not assignment.pinned:
            assignment.team = assignments.get(assignment.id, {}).get("team")
        value = assignment.team
        if value is None:
            continue
        if not isinstance(value, int) or isinstance(value, bool) or not 0 <= value < value_count:
            raise ValueError(
                f"team assignment {assignment.id!r}: team {value!r} is out of range {valid_positions(value_count)}"
            )
    return seeded


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, two solved models (or dicts) matched by team assignment id.

    ``changed``: the assignments with another team, or now with none (what `DisruptionCost` counts).
    ``by_unit``: the same by the name of the team that lost the slot. Assignments the reference leaves out are
    new and never count; the teams must be the same.
    """
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [team.name for team in solved.teams]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


def parameter_uses(schedule: TournamentScheduleModel) -> list[ParameterUse]:
    """The parameters `schedule` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.
    """
    if not schedule.unavailability_penalties:
        return []
    return [ParameterUse("the schedule", "unavailability_penalties", [], ("team_unavailability_cost",))]


class TournamentScheduleRequest(SolveRequest):
    """The tournament schedule with the settings of one solve (see `SolveRequest`)."""

    model_input: TournamentScheduleModel


def solve_request(request: TournamentScheduleRequest, *, constraints=None) -> TournamentScheduleModel:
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
