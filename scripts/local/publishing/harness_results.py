"""What the benchmark harnesses wrote: reading it, and the checks a result passes before it is published."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

#: The solvers of a comparison -> their column in the tables and on the homepage.
SOLVERS = {"engine": "engine", "cp-sat": "ortools"}


def load_results(results: Path, name: str):
    path = results / name
    return json.loads(path.read_text()) if path.exists() else None


def runs_by_solver(result: dict) -> dict[str, dict]:
    return {run["solver"]: run for run in result.get("runs", [])}


def lowest(cells: dict[str, dict]) -> list[str]:
    """The solvers with the lowest value, when both were run."""
    if any(cell.get("status") == "not run" for cell in cells.values()) or len(cells) < 2:
        return []
    values = {name: cell["value"] for name, cell in cells.items() if cell["value"] is not None}
    if not values:
        return []
    top = min(values.values())
    return [name for name, value in values.items() if value == top]


def common_seed(results: list[dict], default: int) -> int:
    """The seed the results record. `default` is the harness's own default, for results written
    before a harness recorded its seed; results of different seeds do not share a table."""
    seeds = {result["seed"] for result in results if "seed" in result}
    if len(seeds) > 1:
        raise SystemExit(f"results of different seeds cannot share a table: {sorted(seeds)}")
    return seeds.pop() if seeds else default


def shared_numbers(names: list[str]) -> list[str] | None:
    """The instance numbers every class of a sample has in common (`u120_00`, `t60_00`, ... ->
    ['00', ...]); None when the classes were sampled differently."""
    by_class: dict[str, list[str]] = {}
    for name in names:
        stem, _, number = name.rpartition("_")
        by_class.setdefault(stem, []).append(number)
    picks = list(by_class.values())
    return picks[0] if picks and all(pick == picks[0] for pick in picks) else None


def exact_cap(results: list[dict], size: str) -> int | None:
    """The size up to which CP-SAT was run, when larger instances were left to the engine."""
    stated = {result["exact_max_size"] for result in results if result.get("exact_max_size")}
    if len(stated) == 1:
        return stated.pop()
    ran = [result[size] for result in results if "cp-sat" in runs_by_solver(result)]
    skipped = [result[size] for result in results if "cp-sat" not in runs_by_solver(result)]
    return max(ran) if ran and skipped else None


def check_protocol(what: str, results: list[dict], args: argparse.Namespace) -> None:
    """Refuse results that were run with another budget or worker count than the tables will state.

    A harness records `budget` (and `workers`) in each result; results written before they did
    carry neither and pass.
    """
    for result in results:
        budget, workers = result.get("budget"), result.get("workers")
        if budget is not None and budget != args.seconds:
            raise SystemExit(f"{what}: {result['instance']} was run with {budget:g} s, not --seconds {args.seconds:g}")
        if workers is not None and workers != args.workers and "cp-sat" in runs_by_solver(result):
            raise SystemExit(
                f"{what}: {result['instance']} gave CP-SAT {workers} workers, not --workers {args.workers}"
            )


_SYNTHETIC_NAME = re.compile(r"synthetic-(\d+)-s(\d+)")


def synthetic_size_and_seed(result: dict) -> tuple[int, int]:
    """(size, instance seed) of a generated instance, which the runners name synthetic-<size>-s<seed>."""
    match = _SYNTHETIC_NAME.fullmatch(result["instance"])
    if match is None:
        raise SystemExit(f"{result['instance']}: a generated instance is named synthetic-<size>-s<seed>")
    return int(match[1]), int(match[2])


def synthetic_commands(runner: str, results: list[dict], seconds: float, workers: int) -> list[str]:
    """The commands that run these generated instances: one for the sizes that share their seeds
    and their backends, in the order of the results."""
    seeds_of: dict[int, list[int]] = {}
    engine_only: dict[int, bool] = {}
    for result in results:
        size, seed = synthetic_size_and_seed(result)
        seeds_of.setdefault(size, []).append(seed)
        # A size is engine only when no seed of it has a CP-SAT run.
        engine_only[size] = engine_only.get(size, True) and "cp-sat" not in runs_by_solver(result)
    groups: dict[tuple, list[int]] = {}
    for size, seeds in seeds_of.items():
        groups.setdefault((tuple(seeds), engine_only[size]), []).append(size)
    commands = []
    for (seeds, without_cpsat), sizes in groups.items():
        # The seeds are always named: the two runners default them differently.
        command = f"uv run {runner} " + " ".join(f"--synthetic {size}" for size in sizes)
        command += " --synthetic-seeds " + ",".join(str(seed) for seed in seeds)
        command += f" --seconds {seconds:g}"
        commands.append(command + (" --backend engine" if without_cpsat else f" --workers {workers}"))
    return commands
