"""Scores a timetable with the CP-SAT package's validator, for both solvers of the comparison.

`teacher_scheduling.validate` is the independent check of the canonical model:
`validate_timetable` lists every hard violation and `compute_penalties` counts each soft
constraint, keyed by the engine's names. Both solvers' timetables are scored here, never by
the score a solver reports for itself.

This module has the shape the comparison runner asks of a use case package
(`constraint_costs`, and `constraints.score` beside it), so the benchmark names it as its
`PACKAGE`. For the engine's answers the runner also compares the score computed here with the
one the engine reported itself.
"""

from __future__ import annotations

from typing import Any

__all__ = ["HARD", "constraint_costs"]

#: The key of the hard-violation count in the costs; the other keys are the soft constraints.
HARD = "hard_violations"


def constraint_costs(school: Any) -> dict[str, int]:
    """The hard-violation count and the raw soft counts of `school.timetable`.

    `school` has `problem` (a `TimetableProblem` as JSON) and `timetable` (a `Timetable` as
    JSON, the result of either solver).
    """
    from teacher_scheduling import Timetable, TimetableProblem
    from teacher_scheduling.validate import compute_penalties, validate_timetable

    problem = TimetableProblem.model_validate(school.problem)
    timetable = Timetable.model_validate(school.timetable)
    return {HARD: len(validate_timetable(problem, timetable)), **compute_penalties(problem, timetable)}
