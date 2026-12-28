"""The pydantic models and their engine conversion::

from optimaru.sports_league_scheduling.models import LeagueScheduleModel, SolveConfig

model = LeagueScheduleModel.from_core(schedule)   # engine -> pydantic
clone = LeagueScheduleModel.model_validate_json(model.model_dump_json())
schedule2 = clone.to_core()                       # pydantic -> engine
"""

from pydantic import Field, model_validator

from .._constraint import ParameterUse, is_set
from .._models import (
    SolveConfigBase,
    SolveRequest,
    StrictModel,
    entities_by_id,
    require_same_order,
    solution_dict,
    solve_model_request,
)
from .._solve import DisruptionReport, disruption_report
from . import _core

__all__ = [
    "LeagueScheduleModel",
    "LeagueScheduleRequest",
    "MatchModel",
    "RoundModel",
    "SolveConfig",
    "TeamModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "with_initial_solution",
]


class TeamModel(StrictModel):
    """A team. Matches name teams by their position in the team list."""

    id: str
    name: str = ""


class RoundModel(StrictModel):
    """A round. index is its number for the constraints (same, next, first and last round). weekend_or_holiday:
    classic matches belong here (workday_classic_matches_cost).
    """

    index: int = Field(ge=0)
    weekend_or_holiday: bool = False


class MatchModel(StrictModel):
    """A match. round is a position in the rounds list (-1 = unassigned)."""

    id: str
    home_team: int = Field(ge=0)
    away_team: int = Field(ge=0)
    classic_match: bool = False
    round: int = -1


class LeagueScheduleModel(StrictModel):
    """The problem and its solution. `score` is a read-only result."""

    teams: list[TeamModel]
    rounds: list[RoundModel]
    matches: list[MatchModel]
    distance_to_team: list[list[int]] = Field(default_factory=list)
    score_hard: int | None = None
    score_soft: float | None = None

    @model_validator(mode="after")
    def _check_indices(self):
        """The engine refuses a `round` out of range too, and unknown teams."""
        value_count = len(self.rounds)
        for match in self.matches:
            if not -1 <= match.round < value_count:
                raise ValueError(f"match {match.id!r}: round {match.round!r} is out of range -1..{value_count - 1}")
        return self

    def to_core(self) -> "_core.LeagueSchedule":
        """The engine object of this model. The score is not passed on: the engine recomputes it."""
        self._check_indices()  # the fields stay mutable after validation
        return _core.LeagueSchedule(
            [_core.Team(t.id, t.name) for t in self.teams],
            [_core.Round(r.index, r.weekend_or_holiday) for r in self.rounds],
            [
                _core.Match(
                    m.id,
                    m.home_team,
                    m.away_team,
                    classic_match=m.classic_match,
                    round=m.round,
                )
                for m in self.matches
            ],
            [list(row) for row in self.distance_to_team],
        )

    @classmethod
    def from_core(cls, schedule: "_core.LeagueSchedule") -> "LeagueScheduleModel":
        """The model of an engine object, with its assignment and score."""
        return cls(
            teams=[TeamModel(id=t.id, name=t.name) for t in schedule.teams],
            rounds=[RoundModel(index=r.index, weekend_or_holiday=r.weekend_or_holiday) for r in schedule.rounds],
            matches=[
                MatchModel(
                    id=m.id,
                    home_team=m.home_team,
                    away_team=m.away_team,
                    classic_match=m.classic_match,
                    round=m.round,
                )
                for m in schedule.matches
            ],
            distance_to_team=[list(row) for row in schedule.distance_to_team],
            score_hard=schedule.score.hard,
            score_soft=schedule.score.soft,
        )


class SolveConfig(SolveConfigBase):
    """The settings of a solve in JSON form (for `solve(config=...)`).

    ``acceptance.late_acceptance_size`` 0 is automatic: ``clamp(32 * matches, 400, 3200)``. A stalled search
    restarts with twice the history while the next stage fits in the budget, unless the solve starts from a
    given solution.
    """

    def to_core(self) -> "_core.SolverConfig":
        return self._apply_to(_core.SolverConfig())


def with_initial_solution(problem, solution):
    """A copy of `problem` whose search starts from `solution`: a solved model, or a dict of that shape.

    Matches are matched by id. One left out is unassigned and placed by the construction.

    `round` is a position in `rounds`, not `Round.index`, so it is only valid for the same rounds in the same
    order. Raises ValueError for other rounds, for an unknown or repeated id and for a `round` outside
    -1..round_count - 1.
    """
    if not isinstance(problem, LeagueScheduleModel):
        raise TypeError(f"problem must be a LeagueScheduleModel: {type(problem)!r}")
    solved = solution_dict(solution)
    require_same_order(solved, "rounds", [r.index for r in problem.rounds], key="index")
    matches = entities_by_id(solved, "matches", [m.id for m in problem.matches])
    value_count = len(problem.rounds)
    seeded = problem.model_copy(deep=True)
    seeded.score_hard = seeded.score_soft = None
    for match in seeded.matches:
        value = matches.get(match.id, {}).get("round", -1)
        if not isinstance(value, int) or isinstance(value, bool) or not -1 <= value < value_count:
            raise ValueError(f"match {match.id!r}: round {value!r} is out of range -1..{value_count - 1}")
        match.round = value
    return seeded


def disruption(solved, reference) -> DisruptionReport:
    """How far `solved` moved from `reference`, a solved model or its dict with the same rounds,
    matched by match id.

    ``changed``: the matches in another round, or now unassigned (what `DisruptionCost` counts). ``by_unit``:
    the same by the index of the round they left. Matches the reference leaves out are new and never count.
    """
    from .constraints import DisruptionCost

    plan = with_initial_solution(solved, solved).to_core()
    earlier = with_initial_solution(solved, reference).to_core()
    units = [round_.index for round_ in solved.rounds]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


_HOP_COSTS = (
    "start_to_away_hop_cost",
    "away_to_end_hop_cost",
    "home_to_away_hop_cost",
    "away_to_away_hop_cost",
    "away_to_home_hop_cost",
)


def parameter_uses(schedule: LeagueScheduleModel) -> list[ParameterUse]:
    """The parameters `schedule` sets that act only through a cost (docs/input-fields.md). A selection without any
    of their costs is refused.
    """
    uses = []
    for match in schedule.matches:
        if match.classic_match:
            uses.append(ParameterUse(f"match {match.id}", "classic_match", False, ("workday_classic_matches_cost",)))
    for round_ in schedule.rounds:
        if round_.weekend_or_holiday:
            uses.append(
                ParameterUse(f"round {round_.index}", "weekend_or_holiday", False, ("workday_classic_matches_cost",))
            )
    if is_set(schedule.distance_to_team, []):
        uses.append(ParameterUse("the schedule", "distance_to_team", [], _HOP_COSTS))
    return uses


class LeagueScheduleRequest(SolveRequest):
    """The league schedule with the settings of one solve (see `SolveRequest`)."""

    model_input: LeagueScheduleModel


def solve_request(request: LeagueScheduleRequest, *, constraints=None) -> LeagueScheduleModel:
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
