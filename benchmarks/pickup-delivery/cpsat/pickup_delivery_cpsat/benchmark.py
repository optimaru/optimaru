"""Engine vs CP-SAT comparison for pickup-delivery, on generated Li & Lim-shaped instances.

Both solvers get the same request and wall-clock budget: the engine
(`optimaru.pickup_delivery.models.solve_request`, single-threaded) and the CP-SAT model of this
package (`pickup_delivery_cpsat.model`), each with the constraint selection of
`public_benchmark` (every request served, then the least distance). Both plans are rescored
independently by `pickup_delivery_cpsat.evaluator`: the requests left out, then the distance.

The instances are `public_benchmark.synthetic_instance(requests, seed)` at 10 to 200
requests, two instance seeds each: `r<requests>` is seed 0 and `r<requests>-2` seed 1. The
Li & Lim set is `pickup-delivery-public-bench` (`public_benchmark`), which also runs a
generated instance of any size (`--synthetic N`). Run: `uv run pickup-delivery-compare --seconds 10`.
"""

from __future__ import annotations

import sys
from collections.abc import Callable
from dataclasses import dataclass
from functools import partial

from cpsat_plugins.benchmark import run_cli, seeded

from .public_benchmark import (
    CPSAT_CONSTRAINTS,
    DISTANCE_SCALE,
    ENGINE_CONSTRAINTS,
    PdptwInstance,
    make_request,
    synthetic_instance,
)

NAME = "pickup-delivery"
PACKAGE = "pickup_delivery_cpsat.evaluator"
CPSAT_EXACT = True
CPSAT_CAVEAT = ""

#: Request counts of the ladder, each with instance seeds 0 and 1. At 400 requests the CP-SAT
#: model was still being built after 10 minutes at 11 GB (2026-10-29), so the ladder stops at
#: 200; `pickup-delivery-public-bench --synthetic 400 --backend engine` runs the engine there.
SIZES = (10, 15, 20, 25, 30, 40, 50, 75, 100, 200)
SEEDS = (0, 1)


@dataclass
class Plan:
    """A generated instance, its request to both solvers, and once solved the solution.

    `solve_engine` writes its solution into the plan it is given, so every run takes a plan
    fresh from its builder (as the runner does); `solve_cpsat` returns a new one.
    """

    instance: PdptwInstance
    request: object
    selected: tuple
    solution: object | None = None
    #: The engine's own account of its plan, for the crosscheck: (-unassigned requests, -distance).
    reported: tuple[float, float] | None = None


def _build(requests: int, seed: int) -> Plan:
    instance = synthetic_instance(requests, seed)
    # The budget, seed and workers are set by each solve.
    request, selected = make_request(instance, seconds=1.0, seed=0, workers=1)
    return Plan(instance, request, selected)


def instances() -> dict[str, Callable[[], Plan]]:
    # The first seed of a scale is the instance of that name; the other is `<scale>-2`.
    return seeded({f"r{requests}": (partial(_build, requests), SEEDS) for requests in SIZES})


def describe(problem: Plan) -> str:
    return f"{len(problem.selected)} requests / {len(problem.request.model_input.vehicles)} vehicles"


def _request(problem: Plan, seconds: float, seed: int, workers: int):
    update = {"time_limit_seconds": seconds, "random_seed": seed, "parallel_solver_count": workers}
    return problem.request.model_copy(update=update)


def solve_engine(problem: Plan, seconds: float, seed: int) -> None:
    from optimaru.pickup_delivery.models import solve_request

    solution = solve_request(_request(problem, seconds, seed, 1), constraints=ENGINE_CONSTRAINTS)
    problem.solution = solution
    problem.reported = (-len(solution.unassigned), -solution.total_driving_seconds / DISTANCE_SCALE)


def self_report(problem: Plan) -> tuple[float, float] | None:
    return problem.reported


def solve_cpsat(problem: Plan, seconds: float, seed: int, workers: int) -> Plan:
    from .model import solve_request

    # Without a plan the model raises NoSolutionError (a RuntimeError naming the status), which
    # the runner reports as that status.
    solution = solve_request(_request(problem, seconds, seed, workers), constraints=CPSAT_CONSTRAINTS)
    return Plan(problem.instance, problem.request, problem.selected, solution)


def main(argv: list[str] | None = None) -> int:
    return run_cli(sys.modules[__name__], argv)


if __name__ == "__main__":
    raise SystemExit(main())
