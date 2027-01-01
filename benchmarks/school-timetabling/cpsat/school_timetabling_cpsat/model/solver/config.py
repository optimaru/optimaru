"""Solver settings and objective weights."""

from __future__ import annotations

from pydantic import BaseModel, ConfigDict, Field

from optimaru.school_timetabling import constraint_info


def _default_weights() -> dict[str, int]:
    """The engine's default weight of each soft constraint (C++ kDefaultWeight), the one source.

    CP-SAT objectives are integral, so a non-integral engine default fails loudly here
    instead of being truncated."""
    weights = {}
    for row in constraint_info():
        if row.default_level != "soft":
            continue
        if not float(row.default_weight).is_integer():
            raise ValueError(f"{row.name}: CP-SAT needs an integer default weight, not {row.default_weight!r}")
        weights[row.name] = int(row.default_weight)
    return weights


_DEFAULT_WEIGHTS = _default_weights()


def _weight_field(name: str, description: str):
    return Field(default=_DEFAULT_WEIGHTS[name], ge=0, description=description)


class ObjectiveWeights(BaseModel):
    """Soft-constraint weights, keyed by the soft constraint names. 0 removes the term from the objective.

    The defaults are the engine's (`optimaru.school_timetabling.constraint_info()`).
    """

    model_config = ConfigDict(extra="forbid")

    teacher_gap_cost: int = _weight_field(
        "teacher_gap_cost", "Penalty per idle period in the middle of a teacher's day"
    )
    teacher_workday_cost: int = _weight_field(
        "teacher_workday_cost", "Penalty per teacher working day (favours compact teaching days)"
    )
    teacher_free_day_cost: int = _weight_field(
        "teacher_free_day_cost", "Penalty per worked requested free day (a lesson on a preferred free day)"
    )
    class_gap_cost: int = _weight_field("class_gap_cost", "Penalty per idle period in the middle of a class's day")
    avoided_period_cost: int = _weight_field(
        "avoided_period_cost", "Penalty for a lesson in one of its subject's avoided periods"
    )
    non_preferred_period_cost: int = _weight_field(
        "non_preferred_period_cost", "Penalty for a lesson outside its subject's preferred periods"
    )


class SolverConfig(BaseModel):
    """CP-SAT run parameters."""

    time_limit_seconds: float = Field(default=60.0, gt=0, description="Search time limit (seconds)")
    num_workers: int = Field(default=8, ge=1, description="Number of parallel search workers")
    log_search_progress: bool = Field(default=False, description="Whether to print the CP-SAT search log")
    random_seed: int = 0
    weights: ObjectiveWeights = Field(default_factory=ObjectiveWeights)
