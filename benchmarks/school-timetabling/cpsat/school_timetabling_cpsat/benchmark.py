"""Engine vs CP-SAT comparison for school timetabling (the canonical model, track 2).

Both solvers get the same canonical `TimetableProblem` and wall-clock budget: the engine is
`optimaru.school_timetabling.solve` on the converted `Timetable` (single-threaded), CP-SAT is `teacher_scheduling.solve`,
the reference model of this project. Both timetables are rescored by
`teacher_scheduling.validate` (`school_timetabling_cpsat.validator`): hard violations, then the
soft penalty at the default weights.

The instances are the 20 schools of `gen_canonical.LADDER`, 3 to 60 classes in steps of 3,
named `canonical_<classes>`; the S, M and L presets are `canonical_6`, `canonical_12` and
`canonical_24`. Run: `uv run school-timetabling-compare --seconds 10`.

The quickstart model's track (track 1) is `school_timetabling_cpsat.quickstart_compare`, partial
timetabling (track 3) `school_timetabling_cpsat.partial_compare`.
"""

from __future__ import annotations

import sys
from collections.abc import Callable
from dataclasses import dataclass
from functools import partial

from cpsat_plugins.benchmark import run_cli, seeded
from cpsat_plugins.checkout import use_checkout_engine

from . import gen_canonical

use_checkout_engine("school_timetabling")

NAME = "school-timetabling"
PACKAGE = "school_timetabling_cpsat.validator"
CPSAT_EXACT = True
CPSAT_CAVEAT = ""


@dataclass
class School:
    """A canonical problem (`TimetableProblem` JSON) and, once solved, its timetable (`Timetable` JSON)."""

    problem: dict
    timetable: dict | None = None
    #: The engine's own score of its timetable, for the crosscheck: (hard, soft), higher is better.
    reported: tuple[float, float] | None = None


def _build(classes: int) -> School:
    return School(gen_canonical.generate(str(classes)))


def instances() -> dict[str, Callable[[], School]]:
    # One school per class count: the generator has no seed, so every scale is one instance.
    return seeded({f"canonical_{classes}": partial(_build, classes) for classes in gen_canonical.LADDER})


def describe(problem: School) -> str:
    school = problem.problem
    return (
        f"{len(school['class_groups'])} classes / {len(school['teachers'])} teachers / {len(school['courses'])} courses"
    )


def solve_engine(problem: School, seconds: float, seed: int) -> None:
    import time

    import optimaru.school_timetabling as st

    converted = st.convert_problem(problem.problem)
    start = time.perf_counter()
    st.solve(converted.table, time_limit_seconds=seconds, random_seed=seed, parallel_solver_count=1)
    result = st.convert_solution(converted, wall_time_seconds=time.perf_counter() - start)
    problem.timetable = result
    # FEASIBLE means no hard violation; the engine reports no count of them otherwise.
    if result["status"] == "FEASIBLE" and result.get("objective_value") is not None:
        problem.reported = (0.0, -float(result["objective_value"]))


def self_report(problem: School) -> tuple[float, float] | None:
    return problem.reported


def solve_cpsat(problem: School, seconds: float, seed: int, workers: int) -> School:
    from teacher_scheduling import SolverConfig, TimetableProblem, solve

    timetable = solve(
        TimetableProblem.model_validate(problem.problem),
        SolverConfig(
            time_limit_seconds=float(seconds),
            num_workers=workers,
            random_seed=seed,
            log_search_progress=False,
        ),
    )
    if not timetable.status.has_solution:
        # The runner reports the status; there is no timetable to rescore.
        raise RuntimeError(f"CP-SAT returned no timetable (status={timetable.status.value})")
    return School(problem.problem, timetable.model_dump(mode="json"))


def main(argv: list[str] | None = None) -> int:
    return run_cli(sys.modules[__name__], argv)


if __name__ == "__main__":
    raise SystemExit(main())
