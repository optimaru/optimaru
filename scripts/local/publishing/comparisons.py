"""The use cases compared with CP-SAT on generated or demo instances by the shared runner (`compare/`)."""

from __future__ import annotations

import json
import re
from pathlib import Path
from typing import NamedTuple

from .harness_results import SOLVERS, runs_by_solver
from .tables import BENCHMARKS, homepage_dataset, homepage_section

#: Use cases compared on generated or demo instances by the shared runner
#: (``cpsat_plugins.benchmark``), in the order of the homepage.
COMPARED = (
    "bed-allocation",
    "box-sizing",
    "conference-scheduling",
    "container-loading",
    "employee-scheduling",
    "facility-location",
    "flight-crew-scheduling",
    "food-packaging",
    "knapsack",
    "maintenance-scheduling",
    "max-cut",
    "meeting-scheduling",
    "order-picking",
    "project-job-scheduling",
    "quadratic-assignment",
    "semiconductor-scheduling",
    "sports-league-scheduling",
    "task-assigning",
    "tournament-scheduling",
)


class Elsewhere(NamedTuple):
    """Where the comparison of a use case outside `COMPARED` is published."""

    #: The file of its results block.
    path: Path
    #: Its homepage data set, which `ORDER` places among the instance sets.
    dataset: str
    #: Whether the block opens with the "## Results" heading of `compare_block` (or the file has its own).
    heading: bool
    #: What follows the block's footer.
    after: str = ""


#: Use cases compared by the shared runner as well, but published in a place of their own.
COMPARED_ELSEWHERE = {
    "school-timetabling": Elsewhere(
        BENCHMARKS / "school-timetabling" / "RESULTS.md", "school-timetabling", heading=False
    ),
    "pickup-delivery": Elsewhere(
        BENCHMARKS / "pickup-delivery" / "README.md",
        "pickup-delivery-synthetic",
        heading=True,
        after="The Li & Lim results are in [`cpsat/PUBLIC_BENCHMARKS.md`](cpsat/PUBLIC_BENCHMARKS.md).",
    ),
}
MISSING = {
    "UNKNOWN": "no solution in time",
    "INFEASIBLE": "infeasible",
    "MODEL_INVALID": "no solution",
}

#: A CP-SAT run the harness refused before building the model (container loading's model is
#: built for up to `MAX_ITEMS` items): no comparison, like the size caps of the public runners.
NOT_RUN = {"TOO_LARGE"}

#: Comparisons whose hard level counts requests left unserved: a plan with a hard penalty is
#: incomplete, as the pickup-delivery tables have always shown it, and the row is decided on the
#: plans' distance (the last level).
HARD_IS_INCOMPLETE = {"pickup-delivery"}

#: What a result says about its instance and its run, apart from the runs themselves and
#: from `workers`, which is CP-SAT's alone (the engine runs single-threaded). `size` is the
#: harness's description of the instance each run built for itself, so a generator has to
#: build the same instance every time for two files to join.
_SAME_IN_BOTH_RUNS = ("case", "instance", "size", "budget", "seed", "exact", "caveat")


def join_solver_runs(slug: str, engine: list[dict], cpsat: list[dict]) -> list[dict]:
    """The comparison that an engine-only and a CP-SAT-only run of the same instances add up to.

    Refused: a failed instance (a run of both solvers reports one as failed; here one half
    would be missing, so it is run again first), instances that differ in name, order, size,
    budget or seed, and a result that is not of the one solver its file is for. The joined
    result states the workers of the CP-SAT run.
    """
    if [result.get("instance") for result in engine] != [result.get("instance") for result in cpsat]:
        raise SystemExit(f"{slug}: the engine and the cp-sat file hold different instances")
    joined = []
    for left, right in zip(engine, cpsat, strict=True):
        name = left["instance"]
        for result in (left, right):
            if "error" in result:
                raise SystemExit(f"{slug}: {name} failed in one of the two runs; run it again before joining")
        for key in _SAME_IN_BOTH_RUNS:
            if left.get(key) != right.get(key):
                raise SystemExit(f"{slug}: {name} differs in {key} between the engine and the cp-sat file")
        for result, solver in ((left, "engine"), (right, "cp-sat")):
            if [run["solver"] for run in result["runs"]] != [solver]:
                raise SystemExit(f"{slug}: {name} in the {solver} file is not a run of {solver} alone")
        joined.append({**left, "workers": right.get("workers"), "runs": [*left["runs"], *right["runs"]]})
    return joined


def load_compared(directory: Path) -> dict[str, list[dict]]:
    """The comparison results in `directory`, by use case.

    ``<slug>.json`` is a run of both solvers. ``<slug>.engine.json`` and
    ``<slug>.cp-sat.json`` are the two ``--solver`` runs and are joined. Refused: one of
    the two without the other, both forms for one use case, and an instance without a run
    of each solver, which would otherwise be published as a solver that found nothing.
    A failed instance of a ``<slug>.json`` passes and is published as failed; the per-solver
    files are stricter (`join_solver_runs`), and that difference is meant.
    """
    whole: dict[str, list[dict]] = {}
    halves: dict[str, dict[str, list[dict]]] = {}
    for path in sorted(directory.glob("*.json")):
        slug, _, solver = path.stem.partition(".")
        if not solver:
            whole[slug] = json.loads(path.read_text())
        elif solver in SOLVERS:
            halves.setdefault(slug, {})[solver] = json.loads(path.read_text())
        else:
            raise SystemExit(f"{path.name}: expected <slug>.json, <slug>.engine.json or <slug>.cp-sat.json")
    for slug, files in halves.items():
        if slug in whole:
            raise SystemExit(f"{slug}: both {slug}.json and per-solver files are here; keep one form")
        missing = [solver for solver in SOLVERS if solver not in files]
        if missing:
            raise SystemExit(f"{slug}: {slug}.{missing[0]}.json is missing; a comparison needs both solvers")
        whole[slug] = join_solver_runs(slug, files["engine"], files["cp-sat"])
    for slug, results in whole.items():
        for result in results:
            if "error" not in result and sorted(runs_by_solver(result)) != sorted(SOLVERS):
                raise SystemExit(
                    f"{slug}: {result['instance']} has runs of {sorted(runs_by_solver(result)) or 'no solver'}, not of both; "
                    f"a --solver run is published as {slug}.engine.json beside {slug}.cp-sat.json"
                )
    return whole


def _status(run: dict | None) -> str:
    status = (run or {}).get("status") or "no solution"
    return MISSING.get(status, status)


def _best(result: dict) -> list[str]:
    scored = [run for run in result.get("runs", []) if run.get("score") is not None]
    if not scored:
        return []
    top = max(tuple(run["score"]) for run in scored)
    return [run["solver"] for run in scored if tuple(run["score"]) == top]


def _incomplete(result: dict, hard_is_incomplete: bool) -> set[str]:
    """The solvers whose plan leaves requests out: a negative `hard` level, where
    `hard_is_incomplete` (`HARD_IS_INCOMPLETE`) says that level counts requests left unserved."""
    if not hard_is_incomplete:
        return set()
    out = set()
    for solver, run in runs_by_solver(result).items():
        if run.get("score") is None:
            continue
        names = run["score_names"]
        if "hard" in names and run["score"][names.index("hard")] < 0:
            out.add(solver)
    return out


def _refused(result: dict) -> bool:
    """Whether a solver's run was refused before it started (`NOT_RUN`): no comparison."""
    return any(run.get("score") is None and run.get("status") in NOT_RUN for run in runs_by_solver(result).values())


def _row_best(result: dict, hard_is_incomplete: bool = False) -> list[str]:
    """The best solvers of a compared row: none when a run was refused, and an incomplete plan
    (`_incomplete`) is never best, so a row without a complete plan has none."""
    if _refused(result):
        return []
    left_out = _incomplete(result, hard_is_incomplete)
    if not left_out:
        return _best(result)
    complete = {"runs": [run for run in result.get("runs", []) if run["solver"] not in left_out]}
    return _best(complete)


def readme_of(slug: str) -> Path:
    for path in (
        BENCHMARKS / slug / "README.md",
        BENCHMARKS / slug / "cpsat" / "README.md",
    ):
        if path.exists() and "<!-- results:start -->" in path.read_text():
            return path
    raise FileNotFoundError(f"{slug}: no README with a results block")


def compare_block(results: list[dict], footer: str, *, hard_is_incomplete: bool = False) -> str:
    lines = [
        "## Results",
        "",
        (
            "Every cell is the score of that solver's final solution under the use case's own rules, "
            "re-scored by the comparison's evaluator. Higher is better; ties are all bold."
        ),
        "",
        "| Instance | Size | optimaru engine | OR-Tools CP-SAT |",
        "| --- | --- | --- | --- |",
    ]
    caveats = []
    for result in results:
        if "error" in result:
            lines.append(f"| {result['instance']} | — | failed | failed |")
            continue
        runs, best = runs_by_solver(result), _row_best(result, hard_is_incomplete)
        left_out = _incomplete(result, hard_is_incomplete)
        cells = []
        for solver in SOLVERS:
            run = runs.get(solver)
            if run is not None and run.get("score") is None and run.get("status") in NOT_RUN:
                cells.append("not run (size cap)")
            elif run is None or run.get("score") is None:
                cells.append(f"— ({_status(run)})")
            elif solver in left_out:
                cells.append(f"{run['score_text']} (incomplete: leaves requests unserved)")
            else:
                text = run["score_text"]
                cells.append(f"**{text}**" if solver in best else text)
        lines.append(f"| {result['instance']} | {result['size']} | {cells[0]} | {cells[1]} |")
        if result.get("caveat") and result["caveat"] not in caveats:
            caveats.append(result["caveat"])
    lines += ["", footer]
    lines += [f"Note: {caveat}." for caveat in caveats]
    return "\n".join(lines)


def _level_label(name: str) -> str:
    return re.sub(r"(\D)(\d+)$", r"\1 \2", name)


def _penalty(value: float) -> float:
    return round(-float(value), 2) + 0.0  # + 0.0 turns -0.0 into 0.0


def _deciding_level(result: dict) -> tuple[int, list[str]]:
    """The level a row is decided on, and the names of the levels: the first level the solvers
    differ on; on a full tie, the objective (last) level; with one solution only, its first
    non-zero level."""
    scored = {solver: run for solver, run in runs_by_solver(result).items() if run.get("score") is not None}
    names = next(iter(scored.values()))["score_names"] if scored else ["soft"]
    if len(scored) == 2:
        engine, ortools = (scored[name]["score"] for name in SOLVERS)
        level = next(
            (i for i, (a, b) in enumerate(zip(engine, ortools)) if a != b),
            len(names) - 1,
        )
    elif scored:
        score = next(iter(scored.values()))["score"]
        level = next((i for i, value in enumerate(score) if value != 0), len(names) - 1)
    else:
        level = len(names) - 1
    return level, names


def _row_level(result: dict, hard_is_incomplete: bool = False) -> tuple[int, list[str]]:
    """`_deciding_level`, except that a row with an incomplete plan (`_incomplete`) is decided on
    the last level, the complete plans' objective."""
    level, names = _deciding_level(result)
    if _incomplete(result, hard_is_incomplete):
        level = len(names) - 1
    return level, names


def planning_row(result: dict, *, hard_is_incomplete: bool = False) -> dict:
    """The homepage row of one compared instance. With `hard_is_incomplete` (`HARD_IS_INCOMPLETE`),
    a plan with a hard penalty is 'incomplete' and the row is decided on the last level."""
    runs = runs_by_solver(result)
    level, names = _row_level(result, hard_is_incomplete)
    incomplete = _incomplete(result, hard_is_incomplete)
    cells = {}
    for solver, key in SOLVERS.items():
        run = runs.get(solver)
        if run is not None and run.get("score") is None and run.get("status") in NOT_RUN:
            cells[key] = {"value": None, "status": "not run"}
        elif run is None or run.get("score") is None:
            cells[key] = {"value": None, "status": "no solution"}
        elif solver in incomplete:
            cells[key] = {"value": None, "status": "incomplete", "detail": run["score_text"]}
        else:
            cells[key] = {"value": _penalty(run["score"][level]), "detail": run["score_text"]}
    return {
        "instance": result["instance"],
        "size": result["size"],
        "level": _level_label(names[level]),
        "cells": cells,
        "best": [SOLVERS[name] for name in _row_best(result, hard_is_incomplete)],
    }


def _as_rewards(rows: list[dict], on_objective: list[bool]) -> bool:
    """Whether a use case scores a reward (a knapsack's value, a cut's weight): then its
    objective level is positive on every row decided there, and the table shows scores,
    higher being better.

    A row of such a use case that is decided on an earlier level (one solver breaks a hard
    rule) shows the score on that level, zero or negative: its violations are no reward,
    and they do not turn the table into penalties.
    """
    values = [
        cell["value"]
        for row, objective in zip(rows, on_objective, strict=True)
        if objective
        for cell in row["cells"].values()
        if cell["value"] is not None
    ]
    if not values or max(values) > 0 or min(values) == 0:
        return False
    for row in rows:
        for cell in row["cells"].values():
            if cell["value"] is not None:
                cell["value"] = -cell["value"] + 0.0  # + 0.0 turns -0.0 into 0.0
    return True


def compare_dataset(slug: str, results: list[dict], seconds: float, dataset_slug: str | None = None) -> dict:
    """The homepage data set of the comparison of use case `slug` (named `dataset_slug`, by default `slug`)."""
    measured = [result for result in results if "error" not in result]
    hard_is_incomplete = slug in HARD_IS_INCOMPLETE
    rows = [planning_row(result, hard_is_incomplete=hard_is_incomplete) for result in measured]
    on_objective = [level == len(names) - 1 for level, names in (_row_level(r, hard_is_incomplete) for r in measured)]
    metric = "reward" if _as_rewards(rows, on_objective) else "penalty"
    caveats = list(dict.fromkeys(result["caveat"] for result in results if result.get("caveat")))
    dataset = homepage_dataset(
        dataset_slug or slug,
        slug,
        "generated",
        "cp-sat",
        f"{slug}/cpsat",
        f"uv run {slug}-compare --seconds {seconds:g} --workers 8",
        [homepage_section("instances", metric, rows)],
    )
    if caveats:
        dataset["caveats"] = caveats
    return dataset
