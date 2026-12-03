"""Write benchmark results into the README tables and the homepage data file.

Usage::

    python scripts/publish_benchmarks.py RESULTS_DIR --date 2026-11-10 \\
        --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "<the same in Korean>" \\
        [--homepage ../homepage]

RESULTS_DIR holds what the harnesses wrote. Every file is optional: a data set
whose file is missing keeps its README text and its homepage entry.

- ``compare/<slug>.json``: ``python -m <package>.benchmark --json`` of a use case, or
  ``compare/<slug>.engine.json`` and ``compare/<slug>.cp-sat.json``, its two ``--solver``
  runs, which are joined instance by instance (any other ``*.json`` in ``compare/`` is
  refused, so keep scratch files elsewhere). School timetabling's is
  ``compare/school-timetabling.json`` too (``school-timetabling-compare --json``, the
  20-school ladder; its table goes into its ``RESULTS.md``), and pickup and delivery's
  generated instances are ``compare/pickup-delivery.json`` (``pickup-delivery-compare
  --json``, the homepage data set ``pickup-delivery-synthetic``);
- ``vrp-x.json``, ``vrp-a.json``: ``python -m vrp_benchmark --series x|a --out FILE``;
- ``vrptw-solomon.json``, ``vrptw-homberger.json``:
  ``python -m vrp_benchmark --series solomon|homberger --out FILE`` (their own results block
  in the vehicle-routing README, ``vrptw``, so they can be measured apart from the CVRP sets;
  the two are published together, as they share that block);
- ``pdp-li-lim.json``: ``pickup-delivery-public-bench --json`` (the lists of several runs
  concatenated);
- ``rcpsp.json``: ``project-job-scheduling-public-bench --all --json``, and
  ``rcpsp-synthetic.json``: its ``--synthetic N --synthetic-seeds ... --json`` (the generated
  instances are a second table of the same README block, so they are published with ``rcpsp.json``,
  and the homepage data set ``rcpsp-synthetic`` of kind generated);
- ``bpp.json``: ``bin-packing-public-bench --json``;
- ``qaplib.json``: ``quadratic-assignment-public-bench --all --json``;
- ``salbp-<data set>.json``:
  ``assembly-line-balancing-public-bench --dataset <data set> --json``;
- ``budgets/<set>.<seconds>s.json``: the engine alone on a public set at one time budget, for the
  tables of the gap to the best known by budget (``BUDGET_SETS``; every set at once, as the summary
  in ``benchmarks/README.md`` holds them all): ``vrp-x``, ``vrptw-solomon`` and ``vrptw-homberger``
  (``python -m vrp_benchmark --backend engine --out FILE``), ``pdp-li-lim``
  (``pickup-delivery-public-bench --all --backend engine --out FILE``), ``bpp``, ``qaplib`` and
  ``salbp`` (their runners' ``--exact-max-size 0 --json``; SALBP's data sets concatenated into one
  list). ``budgets/<set>.<seconds>s.seed<N>.json`` are runs of some of the same instances with
  another seed, published as the spread over seeds. ``--engine`` names the engine they measured and
  ``--side-by-side`` the most of their runs that shared the machine at once.

``--machine`` / ``--machine-ko`` name the machine of every file in RESULTS_DIR: each data set
built from it is published as measured there. Put only one machine's results in a directory, and
publish the results of another machine in a run of their own.

``--seconds`` and ``--workers`` are what the harnesses were run with: the tables state
them, and a result that records another budget or worker count is refused. Which instances
a table holds, and up to which size CP-SAT was run, is read from the results.

Every README results block between ``<!-- results:start -->`` and ``<!-- results:end -->``
of a data set with results is regenerated. The homepage file (``src/data/benchmarks.ts``)
holds one entry per data set; its prose lives in the homepage repository.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import statistics
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[1]
BENCHMARKS = ROOT / "benchmarks"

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

SOLVERS = {"engine": "engine", "cp-sat": "ortools"}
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
VRP_BUCKETS = (
    ("100-200", 100, 200),
    ("200-400", 200, 400),
    ("400-600", 400, 600),
    ("600-800", 600, 800),
    ("800-1000", 800, 1_001),
)
#: The VRPTW series: homepage slug, README title, how a summary group is labelled.
VRPTW_SERIES = {
    "solomon": ("solomon-vrptw", "Solomon (100 customers)"),
    "homberger": ("homberger-vrptw", "Gehring & Homberger (200 to 1000 customers)"),
}
VRPTW_CLASSES = ("C1", "C2", "R1", "R2", "RC1", "RC2")
VRPTW_SIZES = ("200", "400", "600", "800", "1000")
SALBP_SETS = (("small", 20), ("medium", 50), ("large", 100), ("very-large", 1000))


def _status(run: dict | None) -> str:
    status = (run or {}).get("status") or "no solution"
    return MISSING.get(status, status)


def _runs(result: dict) -> dict[str, dict]:
    return {run["solver"]: run for run in result.get("runs", [])}


def _best(result: dict) -> list[str]:
    scored = [run for run in result.get("runs", []) if run.get("score") is not None]
    if not scored:
        return []
    top = max(tuple(run["score"]) for run in scored)
    return [run["solver"] for run in scored if tuple(run["score"]) == top]


def _lowest(cells: dict[str, dict]) -> list[str]:
    """The solvers with the lowest value, when both were run."""
    if any(cell.get("status") == "not run" for cell in cells.values()) or len(cells) < 2:
        return []
    values = {name: cell["value"] for name, cell in cells.items() if cell["value"] is not None}
    if not values:
        return []
    top = min(values.values())
    return [name for name, value in values.items() if value == top]


def _number(value: float) -> str:
    """1234.5 -> '1,234.5'; whole numbers lose the decimals."""
    return f"{value:,.2f}".rstrip("0").rstrip(".")


def _signed(percent: float) -> str:
    """+5.1% / -0.3%; a difference that rounds to nothing has no sign."""
    text = f"{percent:+.1f}%"
    return "0.0%" if text in ("+0.0%", "-0.0%") else text


def _listed(items: list[str]) -> str:
    """'a', 'a and b', 'a, b and c'."""
    items = list(items)
    return items[0] if len(items) == 1 else f"{', '.join(items[:-1])} and {items[-1]}"


def _shared_numbers(names: list[str]) -> list[str] | None:
    """The instance numbers every class of a sample has in common (`u120_00`, `t60_00`, ... ->
    ['00', ...]); None when the classes were sampled differently."""
    by_class: dict[str, list[str]] = {}
    for name in names:
        stem, _, number = name.rpartition("_")
        by_class.setdefault(stem, []).append(number)
    picks = list(by_class.values())
    return picks[0] if picks and all(pick == picks[0] for pick in picks) else None


def _exact_cap(results: list[dict], size: str) -> int | None:
    """The size up to which CP-SAT was run, when larger instances were left to the engine."""
    stated = {result["exact_max_size"] for result in results if result.get("exact_max_size")}
    if len(stated) == 1:
        return stated.pop()
    ran = [result[size] for result in results if "cp-sat" in _runs(result)]
    skipped = [result[size] for result in results if "cp-sat" not in _runs(result)]
    return max(ran) if ran and skipped else None


def _check_protocol(what: str, results: list[dict], args: argparse.Namespace) -> None:
    """Refuse results that were run with another budget or worker count than the tables will state.

    A harness records `budget` (and `workers`) in each result; results written before they did
    carry neither and pass.
    """
    for result in results:
        budget, workers = result.get("budget"), result.get("workers")
        if budget is not None and budget != args.seconds:
            raise SystemExit(f"{what}: {result['instance']} was run with {budget:g} s, not --seconds {args.seconds:g}")
        if workers is not None and workers != args.workers and "cp-sat" in _runs(result):
            raise SystemExit(
                f"{what}: {result['instance']} gave CP-SAT {workers} workers, not --workers {args.workers}"
            )


def _bold(cells: dict[str, dict], texts: dict[str, str]) -> dict[str, str]:
    best = _lowest(cells)
    return {name: f"**{text}**" if name in best else text for name, text in texts.items()}


def _seed(results: list[dict], default: int) -> int:
    """The seed the results record. `default` is the harness's own default, for results written
    before a harness recorded its seed; results of different seeds do not share a table."""
    seeds = {result["seed"] for result in results if "seed" in result}
    if len(seeds) > 1:
        raise SystemExit(f"results of different seeds cannot share a table: {sorted(seeds)}")
    return seeds.pop() if seeds else default


_SYNTHETIC_NAME = re.compile(r"synthetic-(\d+)-s(\d+)")


def _synthetic(result: dict) -> tuple[int, int]:
    """(size, instance seed) of a generated instance, which the runners name synthetic-<size>-s<seed>."""
    match = _SYNTHETIC_NAME.fullmatch(result["instance"])
    if match is None:
        raise SystemExit(f"{result['instance']}: a generated instance is named synthetic-<size>-s<seed>")
    return int(match[1]), int(match[2])


def _synthetic_commands(runner: str, results: list[dict], seconds: float, workers: int) -> list[str]:
    """The commands that run these generated instances: one for the sizes that share their seeds
    and their backends, in the order of the results."""
    seeds_of: dict[int, list[int]] = {}
    engine_only: dict[int, bool] = {}
    for result in results:
        size, seed = _synthetic(result)
        seeds_of.setdefault(size, []).append(seed)
        # A size is engine only when no seed of it has a CP-SAT run.
        engine_only[size] = engine_only.get(size, True) and "cp-sat" not in _runs(result)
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


def _check_vrp(what: str, data: dict, args: argparse.Namespace) -> None:
    """Refuse a routing file run with another budget than the homepage entry will state."""
    seconds = data["protocol"]["seconds"]
    if seconds != args.seconds:
        raise SystemExit(f"{what}: run with {seconds:g} s, not --seconds {args.seconds:g}")
    only = data["protocol"].get("only")
    if only:
        # The tables and the bucket means read as the whole series.
        raise SystemExit(f"{what}: a run of chosen instances ({', '.join(only)}) is not published as the series")
    if data["protocol"].get("limit_per_bucket"):
        # A sample would read as the whole series too: its tables have no word for sampling.
        raise SystemExit(f"{what}: a sampled run (--limit-per-bucket) is not published as the series")


def _footer(args: argparse.Namespace, seed: int, *, workers: bool = True) -> str:
    text = f"Measured {args.date} on {args.machine}, {args.seconds:g} s per solver and instance, seed {seed}. "
    if workers:
        text += (
            f"The engine runs single-threaded; CP-SAT uses {args.workers} workers and its budget starts once "
            "its model is built. "
        )
    return text + "Single runs — a snapshot, not a statistical study."


# ---------------------------------------------------------------------- README blocks


def _replace_block(path: Path, body: str, tag: str = "results") -> None:
    text = path.read_text()
    opening, closing = f"<!-- {tag}:start -->", f"<!-- {tag}:end -->"
    start, end = text.index(opening), text.index(closing)
    path.write_text(text[:start] + opening + "\n" + body.strip() + "\n" + text[end:])


def _readme_of(slug: str) -> Path:
    for path in (
        BENCHMARKS / slug / "README.md",
        BENCHMARKS / slug / "cpsat" / "README.md",
    ):
        if path.exists() and "<!-- results:start -->" in path.read_text():
            return path
    raise FileNotFoundError(f"{slug}: no README with a results block")


def _incomplete(result: dict, hard_is_incomplete: bool) -> set[str]:
    """The solvers whose plan leaves requests out: a negative `hard` level, where
    `hard_is_incomplete` (`HARD_IS_INCOMPLETE`) says that level counts requests left unserved."""
    if not hard_is_incomplete:
        return set()
    out = set()
    for solver, run in _runs(result).items():
        if run.get("score") is None:
            continue
        names = run["score_names"]
        if "hard" in names and run["score"][names.index("hard")] < 0:
            out.add(solver)
    return out


def _refused(result: dict) -> bool:
    """Whether a solver's run was refused before it started (`NOT_RUN`): no comparison."""
    return any(run.get("score") is None and run.get("status") in NOT_RUN for run in _runs(result).values())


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
        runs, best = _runs(result), _row_best(result, hard_is_incomplete)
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


def _vrp_cell(row: dict | None) -> tuple[float | None, str]:
    if row is None:
        return None, "not run"
    if row["unassigned"]:
        return None, f"{row['unassigned']} unassigned"
    if not row["feasible"] or row["gap"] is None:
        return None, "infeasible"
    return row["gap"], f"{row['gap']:.2f}%"


def _customers(label: str) -> str:
    """A group label as the chart shows it: `100–200`, `1,000`."""
    return label.replace("-", "–") if "-" in label else f"{int(label):,}"


def _instances(count: int) -> str:
    return "1 instance" if count == 1 else f"{count} instances"


def _vrp_distance(value: int, row: dict) -> str:
    """A distance as the instance states it: whole numbers on CVRPLIB, tenths on VRPTW (`scale` 10)."""
    scale = row.get("scale", 1)
    return f"{value:,}" if scale == 1 else f"{value / scale:,.1f}"


def _vrp_instances(data: dict) -> dict[str, dict[str, dict]]:
    by_instance: dict[str, dict[str, dict]] = {}
    for row in data["results"]:
        by_instance.setdefault(row["instance"], {})[row["backend"]] = row
    return by_instance


def _vrp_bucket(customers: int) -> str:
    for label, lower, upper in VRP_BUCKETS:
        if lower <= customers < upper:
            return label
    raise ValueError(f"{customers} customers is outside the Set X size buckets (100 to 1000)")


def _vrp_group(series: str, row: dict) -> str:
    """The summary group of a run: the size bucket (Set X), the class (Solomon) or the size (Homberger)."""
    if series == "solomon":
        return row["instance_class"]
    if series == "homberger":
        return str(row["customer_count"])
    return _vrp_bucket(row["customer_count"])


def _vrp_groups(series: str) -> tuple[str, ...]:
    if series == "solomon":
        return VRPTW_CLASSES
    if series == "homberger":
        return VRPTW_SIZES
    return tuple(label for label, _, _ in VRP_BUCKETS)


def _vrp_means(runs_by_instance: dict[str, dict[str, dict]], label: str | None, series: str = "x") -> dict[str, tuple]:
    """Per backend: (mean gap over complete runs, complete runs, runs), for one group or all."""
    means = {}
    for backend in ("engine", "ortools"):
        rows = [
            runs[backend]
            for runs in runs_by_instance.values()
            if backend in runs and (label is None or _vrp_group(series, runs[backend]) == label)
        ]
        gaps = [value for value, _ in map(_vrp_cell, rows) if value is not None]
        means[backend] = (statistics.fmean(gaps) if gaps else None, len(gaps), len(rows))
    return means


def _vrp_table(by_instance: dict[str, dict[str, dict]]) -> list[str]:
    lines = [
        "| Instance | Customers | Best known | engine | ortools |",
        "|---|---:|---:|---:|---:|",
    ]
    for instance, runs in by_instance.items():
        cells = {name: _vrp_cell(runs.get(name)) for name in ("engine", "ortools")}
        values = {name: value for name, (value, _) in cells.items() if value is not None}
        top = min(values.values()) if values else None
        texts = [f"**{text}**" if value is not None and value == top else text for value, text in cells.values()]
        first = next(iter(runs.values()))
        best = _vrp_distance(first["best_known_distance"], first)
        lines.append(f"| {instance} | {first['customer_count']} | {best} | {texts[0]} | {texts[1]} |")
    return lines


def _mean_text(mean: tuple) -> str:
    value, solved, runs = mean
    return f"{'-' if value is None else f'{value:.2f}%'} ({solved}/{runs})"


def vrp_block(set_x: dict | None, set_a: dict | None, args: argparse.Namespace) -> str:
    lines = [
        "## Results",
        "",
        (
            "Gap to the best-known solution; every route is re-verified by the harness. Lower is better; "
            "the best complete run is bold (a run that leaves a customer out has no gap). A mean gap counts "
            "the complete runs only (complete runs / runs)."
        ),
    ]
    for title, data in (("CVRPLIB Set X", set_x), ("CVRPLIB Set A (Augerat)", set_a)):
        if data is None:
            continue
        by_instance = _vrp_instances(data)
        lines += ["", f"### {title}", ""]
        if data["protocol"]["series"] == "x":
            lines += ["| Customers | Instances | engine | ortools |", "|---|---:|---:|---:|"]
            for label, _, _ in VRP_BUCKETS:
                means = _vrp_means(by_instance, label)
                if means["engine"][2] or means["ortools"][2]:
                    count = max(means["engine"][2], means["ortools"][2])
                    lines.append(
                        f"| {label} | {count} | {_mean_text(means['engine'])} | {_mean_text(means['ortools'])} |"
                    )
        means = _vrp_means(by_instance, None)
        if data["protocol"]["series"] == "x":
            lines.append(
                f"| all | {len(by_instance)} | {_mean_text(means['engine'])} | {_mean_text(means['ortools'])} |"
            )
        else:
            lines.append(
                f"Mean gap over the {len(by_instance)} instances: engine {_mean_text(means['engine'])}, "
                f"ortools {_mean_text(means['ortools'])}."
            )
        lines += ["", *_vrp_table(by_instance)]
    protocols = [data["protocol"] for data in (set_x, set_a) if data is not None]
    lines += ["", _vrp_footer("Set X and Set A", protocols, args)]
    return "\n".join(lines)


def _vrp_footer(what: str, protocols: list[dict], args: argparse.Namespace) -> str:
    """The footer of a routing results block, whose files share one seed and one `--jobs`.

    `seconds` is checked per file against --seconds (_check_vrp); seed and jobs have no flag to check against.
    """
    for key, default in (("seed", None), ("jobs", 1)):
        values = sorted({protocol.get(key, default) for protocol in protocols})
        if len(values) > 1:
            raise SystemExit(f"vehicle-routing: {what} were run with different {key}s {values}")
    protocol = protocols[0]
    jobs = protocol.get("jobs", 1)
    side = f", {jobs} runs side by side" if jobs > 1 else ""
    return (
        f"Measured {args.date} on {args.machine}, {protocol['seconds']:g} s per run, seed "
        f"{protocol['seed']}, single-threaded{side}. Single runs — a snapshot, not a statistical study."
    )


def _vrp_group_table(by_instance: dict[str, dict[str, dict]], series: str) -> list[str]:
    head = "Class" if series == "solomon" else "Customers"
    lines = [f"| {head} | Instances | engine | ortools |", "|---|---:|---:|---:|"]
    for label in _vrp_groups(series):
        means = _vrp_means(by_instance, label, series)
        if means["engine"][2] or means["ortools"][2]:
            count = max(means["engine"][2], means["ortools"][2])
            lines.append(f"| {label} | {count} | {_mean_text(means['engine'])} | {_mean_text(means['ortools'])} |")
    means = _vrp_means(by_instance, None, series)
    lines.append(f"| all | {len(by_instance)} | {_mean_text(means['engine'])} | {_mean_text(means['ortools'])} |")
    return lines


def vrptw_block(sets: dict[str, dict], args: argparse.Namespace) -> str:
    """The `vrptw` results block of the vehicle-routing README: Solomon, then Gehring & Homberger."""
    lines = [
        "## Results: VRPTW",
        "",
        (
            "Gap to the CVRPLIB best-known solution under the DIMACS convention (distance alone, every "
            "distance truncated to one decimal); every route is re-verified by the harness, time windows "
            "included. Lower is better; the best complete run is bold (a run that leaves a customer out or "
            "misses a window has no gap). A mean gap counts the complete runs only (complete runs / runs)."
        ),
    ]
    for series, data in sets.items():
        by_instance = _vrp_instances(data)
        lines += ["", f"### {VRPTW_SERIES[series][1]}", "", *_vrp_group_table(by_instance, series)]
        lines += ["", *_vrp_table(by_instance)]
    protocols = [data["protocol"] for data in sets.values()]
    lines += ["", _vrp_footer("Solomon and Gehring & Homberger", protocols, args)]
    return "\n".join(lines)


def _pdp_cell(run: dict | None) -> tuple[dict, str]:
    """Homepage cell and README text of one pickup-delivery run."""
    if run is None:
        return {"value": None, "status": "not run"}, "not run"
    outcome = run.get("outcome")
    if outcome == "mismatch":
        raise SystemExit(f"pickup-delivery: a run cannot be published: {run['status']}")
    if run["distance"] is None:
        status = run["status"]
        if outcome is None:
            # Results written before a run carried its outcome: read it from the words.
            if status.startswith("no solution"):
                outcome = "no solution"
            else:
                outcome = "incomplete" if "do not cover" in status else "infeasible"
        if outcome == "no solution":
            return {"value": None, "status": "no solution"}, "no solution in time"
        note = "leaves stops unserved" if outcome == "incomplete" else status.removeprefix("rejected: ")
        return {"value": None, "status": outcome}, f"{outcome} ({note})"
    distance = round(run["distance"], 1)
    return (
        {"value": distance, "detail": f"{run['vehicles']} vehicles"},
        f"{run['vehicles']} / {_number(distance)}",
    )


def _pdp_cells(case: dict) -> tuple[dict[str, dict], dict[str, str]]:
    runs = _runs(case)
    # A backend the case was not run with is "not run", as in the other tables.
    pairs = {key: _pdp_cell(runs.get(solver)) for solver, key in SOLVERS.items()}
    return {key: cell for key, (cell, _) in pairs.items()}, {key: text for key, (_, text) in pairs.items()}


def _pdp_size(case: dict) -> str:
    if case["requests"] == case["total_requests"]:
        return f"all {case['requests']} requests"
    return f"first {case['requests']} of {case['total_requests']} requests"


def _pdp_split(cases: list[dict]) -> tuple[list[dict], list[dict]]:
    """Li & Lim cases -> (every full instance, the cases of instances CP-SAT was run on)."""
    full = sorted(
        (case for case in cases if case["requests"] == case["total_requests"]),
        key=lambda case: case["instance"],
    )
    head = sorted(
        (case for case in cases if "cp-sat" in _runs(case)),
        key=lambda case: (case["instance"], case["requests"]),
    )
    return full, head


def pdp_li_lim_block(cases: list[dict], args: argparse.Namespace) -> str:
    full, head = _pdp_split(cases)
    lines = [
        "Each plan is re-verified independently: every request served, pickup before dropoff on the",
        "same vehicle, capacity and every time window. Distance is the Li & Lim round trip, with every",
        "leg rounded to a tenth of a unit; lower is better. Cells are vehicles / distance.",
    ]
    if head:
        names = list(dict.fromkeys(case["instance"] for case in head))
        partial = sorted({case["requests"] for case in head if case["requests"] < case["total_requests"]})
        sizes = [f"their first {_listed([str(count) for count in partial])} requests"] if partial else []
        if any(case["requests"] == case["total_requests"] for case in head):
            sizes.append("whole")
        lines += [
            "",
            f"**Engine and CP-SAT** on {_listed(names)}, at {' and '.join(sizes)}:",
            "",
            "| Instance | Requests | engine | CP-SAT |",
            "| --- | --- | --- | --- |",
        ]
        for case in head:
            cells, texts = _pdp_cells(case)
            texts = _bold(cells, texts)
            lines.append(f"| {case['instance']} | {_pdp_size(case)} | {texts['engine']} | {texts['ortools']} |")
    if full:
        lines += [
            "",
            f"**Engine on {len(full)} whole instances**, beside the best-known solution (which ranks by",
            "fewest vehicles first, then distance, on unrounded distances — a reference, not this",
            "harness's objective):",
            "",
            "| Instance | Requests | Best known | engine | Distance vs best known |",
            "| --- | ---: | --- | --- | ---: |",
        ]
        for case in full:
            cell, text = _pdp_cell(_runs(case).get("engine"))
            best = case.get("best_known")
            reference = "—" if best is None else f"{best['vehicles']} / {_number(best['distance'])}"
            delta = (
                "—"
                if best is None or cell["value"] is None
                else _signed(100 * (cell["value"] - best["distance"]) / best["distance"])
            )
            lines.append(f"| {case['instance']} | {case['requests']} | {reference} | {text} | {delta} |")
    return "\n".join(lines)


def _count_cells(result: dict, field: str) -> tuple[dict[str, dict], dict[str, str]]:
    """Cells of a bin-count / station-count / makespan result; a missing CP-SAT run is 'not run'."""
    runs = _runs(result)
    cells, texts = {}, {}
    for solver, key in SOLVERS.items():
        run = runs.get(solver)
        if run is not None and run.get("outcome") == "mismatch":
            raise SystemExit(f"{result['instance']}: a run cannot be published: {run['status']}")
        if run is None:
            cells[key], texts[key] = {"value": None, "status": "not run"}, "not run (size cap)"
        elif run.get(field) is None or run.get("feasible") is False:
            kind = "no solution" if run.get(field) is None else "infeasible"
            text = "no solution in time" if kind == "no solution" else kind
            cells[key], texts[key] = {"value": None, "status": kind}, text
        else:
            cells[key], texts[key] = {"value": run[field]}, _number(run[field])
    return cells, texts


def _rcpsp_table(results: list[dict]) -> list[str]:
    lines = [
        "| Instance | Activities | Critical path | engine | CP-SAT |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for result in results:
        cells, texts = _count_cells(result, "makespan")
        texts = _bold(cells, texts)
        lines.append(
            f"| {result['instance']} | {result['tasks'] - 2} | {result['critical_path']} | "
            f"{texts['engine']} | {texts['ortools']} |"
        )
    return lines


def rcpsp_block(results: list[dict], args: argparse.Namespace, synthetic: list[dict] | None = None) -> str:
    lines = [
        "Makespan of each solver's schedule, re-verified independently (durations, precedences and",
        "cumulative resource use at every tick). Lower is better; the best value is bold.",
        "",
        *_rcpsp_table(results),
    ]
    if synthetic:
        seeds = sorted({_synthetic(result)[1] for result in synthetic})
        seeded = "instance seed" if len(seeds) == 1 else "instance seeds"
        lines += [
            "",
            f"**Generated instances of the same shape** (`--synthetic N`, {seeded} {_listed(map(str, seeds))}):",
            "four renewable resources of capacity 10, activities of 1 to 10 time units that each use three",
            "of them, and a wide, shallow precedence network (a layer per eight activities).",
            "",
            *_rcpsp_table(synthetic),
        ]
    lines += ["", _footer(args, _seed([*results, *(synthetic or [])], 0))]
    return "\n".join(lines)


def bpp_block(results: list[dict], args: argparse.Namespace) -> str:
    numbers = _shared_numbers([result["instance"] for result in results])
    sample = f"instances {_listed(numbers)} of each class" if numbers else f"{len(results)} instances"
    cap = _exact_cap(results, "items")
    lines = [
        "## Results",
        "",
        f"Falkenauer: {sample}. Bins used; lower is better and the best value is bold.",
        "",
        "| Instance | Items | Best known | optimaru engine | CP-SAT |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for result in results:
        cells, texts = _count_cells(result, "bins")
        texts = _bold(cells, texts)
        lines.append(
            f"| {result['instance']} | {result['items']} | {result['best_known']} | "
            f"{texts['engine']} | {texts['ortools']} |"
        )
    lines += [
        "",
        (f"CP-SAT runs only up to the exact-model size cap (`--exact-max-size`, {cap} items). " if cap else "")
        + _footer(args, _seed(results, 1)),
    ]
    return "\n".join(lines)


def _qap_gap(result: dict) -> tuple[int | None, float | None]:
    run = _runs(result).get("engine") or {}
    return run.get("objective"), run.get("gap_to_qaplib_percent")


def qaplib_block(results: list[dict], args: argparse.Namespace) -> str:
    gaps = [gap for _, gap in map(_qap_gap, results) if gap is not None]
    missing = [result["instance"] for result in results if result["qaplib_best_known"] is None]
    lines = [
        f"The {len(results)} QAPLIB instances with 30 to 50 facilities. Lower is better; the gap is to the",
        "QAPLIB best-known value. CP-SAT runs only up to the exact-model size cap (`--exact-max-size`);",
        "these instances are above it.",
    ]
    if missing:
        lines += [
            "",
            f"The archive has no solution file for {', '.join(missing)}, so they have no reference and no gap.",
        ]
    lines += [
        "",
        "| Instance | Size | QAPLIB best known | optimaru engine | Gap |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for result in results:
        objective, gap = _qap_gap(result)
        best = result["qaplib_best_known"]
        lines.append(
            f"| {result['instance']} | {result['size']} | {'—' if best is None else f'{best:,}'} | "
            f"{'—' if objective is None else f'{objective:,}'} | {'—' if gap is None else f'{gap:.2f}%'} |"
        )
    summary = (
        f"Mean gap {statistics.fmean(gaps):.2f}%, median {statistics.median(gaps):.2f}%, worst {max(gaps):.2f}%. "
        if gaps
        else ""
    )
    lines += ["", summary + _footer(args, _seed(results, 1), workers=False)]
    return "\n".join(lines)


def salbp_block(sets: dict[str, list[dict]], args: argparse.Namespace) -> str:
    everything = [result for name, _ in SALBP_SETS for result in sets.get(name, [])]
    numbers = _shared_numbers([result["instance"] for result in everything])
    sample = f"instances {_listed(numbers)} of each data set" if numbers else f"{len(everything)} instances"
    cap = _exact_cap(everything, "tasks")
    lines = [
        "## Results",
        "",
        f"SALBP-1: {sample}. Stations used; lower is better and the best value is bold. The upper bound",
        "is the one in the archive's details workbook: the optimum where the workbook's lower bound meets",
        "it, otherwise the best its authors' solver found in 100 s.",
        "",
        "| Data set | Instance | Tasks | Archive upper bound | optimaru engine | CP-SAT |",
        "| --- | --- | ---: | ---: | ---: | ---: |",
    ]
    for name, _ in SALBP_SETS:
        for result in sets.get(name, []):
            cells, texts = _count_cells(result, "stations")
            texts = _bold(cells, texts)
            lines.append(
                f"| {name} | {result['instance']} | {result['tasks']} | {result['best_known']} | "
                f"{texts['engine']} | {texts['ortools']} |"
            )
    lines += [
        "",
        (f"CP-SAT runs only up to the exact-model size cap (`--exact-max-size`, {cap} tasks). " if cap else "")
        + _footer(args, _seed(everything, 1)),
    ]
    return "\n".join(lines)


# ---------------------------------------------------------------------- time budgets


class BudgetSet(NamedTuple):
    """A public set run by the engine alone at several budgets and compared with the best known."""

    #: Its title in the tables.
    title: str
    #: Use-case slug, as in the docs and the homepage.
    use_case: str
    #: The file of its `budgets` block.
    readme: Path
    #: The head of its group column ("" when it has no group table).
    group_title: str
    #: The group labels, in table order.
    groups: tuple[str, ...]
    #: What the gap compares, after "Gap = (" in the block's first line.
    gap_of: str


LI_LIM_CLASSES = ("lc1", "lc2", "lr1", "lr2", "lrc1", "lrc2")
FALKENAUER_CLASSES = ("u120", "u250", "u500", "u1000", "t60", "t120", "t249", "t501")
SALBP_SIZES = {tasks: name for name, tasks in SALBP_SETS}

#: The sets run at several time budgets, in the order of the summary. RESULTS_DIR/budgets holds
#: `<set>.<seconds>s.json` (one seed, every instance of the run) and, for the spread over seeds,
#: `<set>.<seconds>s.seed<N>.json` (other seeds, on a subset of those instances).
BUDGET_SETS = {
    "vrp-x": BudgetSet(
        "CVRPLIB Set X",
        "vehicle-routing",
        BENCHMARKS / "vehicle-routing" / "README.md",
        "Customers",
        tuple(label for label, _, _ in VRP_BUCKETS),
        "distance − best known) / best known",
    ),
    "vrptw-solomon": BudgetSet(
        "Solomon VRPTW (100 customers)",
        "vehicle-routing",
        BENCHMARKS / "vehicle-routing" / "README.md",
        "Class",
        VRPTW_CLASSES,
        "distance − best known) / best known, DIMACS convention",
    ),
    "vrptw-homberger": BudgetSet(
        "Gehring & Homberger VRPTW (200 to 1000 customers)",
        "vehicle-routing",
        BENCHMARKS / "vehicle-routing" / "README.md",
        "Customers",
        VRPTW_SIZES,
        "distance − best known) / best known, DIMACS convention",
    ),
    "pdp-li-lim": BudgetSet(
        "Li & Lim PDPTW (100 customers)",
        "pickup-delivery",
        BENCHMARKS / "pickup-delivery" / "cpsat" / "PUBLIC_BENCHMARKS.md",
        "Class",
        LI_LIM_CLASSES,
        "distance − best-known distance) / best-known distance",
    ),
    "bpp": BudgetSet(
        "Falkenauer bin packing",
        "bin-packing",
        BENCHMARKS / "bin-packing" / "README.md",
        "Class",
        FALKENAUER_CLASSES,
        "bins − best known) / best known",
    ),
    "qaplib": BudgetSet(
        "QAPLIB (30 to 50 facilities)",
        "quadratic-assignment",
        BENCHMARKS / "quadratic-assignment" / "cpsat" / "PUBLIC_BENCHMARKS.md",
        "",
        (),
        "cost − best known) / best known",
    ),
    "salbp": BudgetSet(
        "SALBP-1",
        "assembly-line-balancing",
        BENCHMARKS / "assembly-line-balancing" / "README.md",
        "Data set",
        tuple(name for name, _ in SALBP_SETS),
        "stations − archive upper bound) / archive upper bound",
    ),
}
_BUDGET_FILE = re.compile(r"(?P<set>[a-z-]+)\.(?P<seconds>\d+(?:\.\d+)?)s(?:\.seed(?P<seed>\d+))?\.json")


class BudgetRun(NamedTuple):
    """One engine run at a time budget: its gap to the best known in percent (None: no complete plan)."""

    instance: str
    group: str
    size: str
    gap: float | None
    #: The best known, as the tables show it.
    reference: str


def _engine_only(what: str, result: dict) -> dict | None:
    """The engine run of a public runner's result, refusing a result with another solver's run."""
    solvers = [run["solver"] for run in result["runs"]]
    if solvers != ["engine"]:
        raise SystemExit(f"{what}: {result['instance']} has runs of {solvers}; a budget run is the engine's alone")
    run = result["runs"][0]
    if run.get("outcome") == "mismatch":
        raise SystemExit(f"{what}: {result['instance']} cannot be published: {run['status']}")
    return run


def _check_budget_file(what: str, seconds: float, seed: int | None, results: list[dict]) -> int:
    """The seed of a public runner's budgets file, after checking its budget and that it has one seed."""
    for result in results:
        if result.get("budget") != seconds:
            raise SystemExit(f"{what}: {result['instance']} was run with {result.get('budget')} s, not {seconds:g}")
    found = _seed(results, 0)
    if seed is not None and found != seed:
        raise SystemExit(f"{what}: the file name says seed {seed}, its results seed {found}")
    return found


def budget_runs(name: str, data, seconds: float, seed: int | None = None) -> tuple[list[BudgetRun], dict]:
    """The runs of one budgets file and what it was run with (`seed`, `jobs`)."""
    what = f"budgets {name} {seconds:g} s"
    runs: list[BudgetRun] = []
    if name.startswith("vrp"):
        protocol = data["protocol"]
        series = {"vrp-x": "x", "vrptw-solomon": "solomon", "vrptw-homberger": "homberger"}[name]
        if protocol["series"] != series:
            raise SystemExit(f"{what}: holds the {protocol['series']} series")
        if protocol["seconds"] != seconds:
            raise SystemExit(f"{what}: run with {protocol['seconds']:g} s")
        if protocol["backends"] != ["engine"]:
            raise SystemExit(f"{what}: run with {protocol['backends']}; a budget run is the engine's alone")
        if seed is not None and protocol["seed"] != seed:
            raise SystemExit(f"{what}: the file name says seed {seed}, its protocol seed {protocol['seed']}")
        if seed is None and (protocol.get("only") or protocol.get("limit_per_bucket")):
            # The tables read as the whole series; only the spread over seeds runs a subset.
            raise SystemExit(f"{what}: a run of chosen or sampled instances is published only as a spread file")
        for row in data["results"]:
            gap, _ = _vrp_cell(row)
            runs.append(
                BudgetRun(
                    row["instance"],
                    _vrp_group(series, row),
                    f"{row['customer_count']} customers",
                    gap,
                    _vrp_distance(row["best_known_distance"], row),
                )
            )
        return runs, {"seed": protocol["seed"], "jobs": protocol.get("jobs", 1), "unreferenced": 0}
    found = _check_budget_file(what, seconds, seed, data)
    for result in data:
        if name == "pdp-li-lim":
            if result["requests"] != result["total_requests"]:
                raise SystemExit(f"{what}: {result['instance']} is cut to {result['requests']} requests")
            run, best = _engine_only(what, result), result["best_known"]
            gap = None if run["distance"] is None else 100 * (run["distance"] - best["distance"]) / best["distance"]
            reference = f"{best['vehicles']} / {_number(best['distance'])}"
            runs.append(BudgetRun(result["instance"], result["instance"][:-2], "100 customers", gap, reference))
        elif name == "bpp":
            run = _engine_only(what, result)
            runs.append(
                BudgetRun(
                    result["instance"],
                    result["instance"].split("_")[0],
                    f"{result['items']} items",
                    run.get("gap_to_best_known_percent"),
                    str(result["best_known"]),
                )
            )
        elif name == "qaplib":
            run = _engine_only(what, result)
            if result["qaplib_best_known"] is None:
                continue  # no reference solution in the archive: nothing to measure a gap to
            runs.append(
                BudgetRun(
                    result["instance"],
                    "",
                    f"{result['size']} facilities",
                    run.get("gap_to_qaplib_percent"),
                    f"{result['qaplib_best_known']:,}",
                )
            )
        elif name == "salbp":
            run = _engine_only(what, result)
            runs.append(
                BudgetRun(
                    result["instance"],
                    SALBP_SIZES[result["tasks"]],
                    f"{result['tasks']} tasks",
                    run.get("gap_to_best_known_percent"),
                    str(result["best_known"]),
                )
            )
    return runs, {"seed": found, "jobs": None, "unreferenced": len(data) - len(runs)}


def budget_stats(runs: list[BudgetRun]) -> dict:
    """Mean and median gap over the complete runs, and how many runs reach the best known or come
    within 1% and 2% of it (out of all runs: a run without a complete plan is within nothing)."""
    gaps = [run.gap for run in runs if run.gap is not None]
    # Floating-point noise is not a miss; a gap of a thousandth of a percent is.
    tolerance = 1e-9
    return {
        "instances": len(runs),
        "complete": len(gaps),
        "meanGap": round(statistics.fmean(gaps), 2) if gaps else None,
        "medianGap": round(statistics.median(gaps), 2) if gaps else None,
        "atBest": sum(gap <= tolerance for gap in gaps),
        "within1": sum(gap <= 1 + tolerance for gap in gaps),
        "within2": sum(gap <= 2 + tolerance for gap in gaps),
    }


def load_budgets(directory: Path) -> dict[str, dict]:
    """The budgets files in `directory`, by set: budgets (seconds -> runs and protocol) and spreads
    (seconds -> seed -> runs). Refused: a file name of no set, a spread without the main run of its
    budget, and main runs of one set made with different seeds."""
    found: dict[str, dict] = {}
    for path in sorted(directory.glob("*.json")):
        match = _BUDGET_FILE.fullmatch(path.name)
        if match is None or match["set"] not in BUDGET_SETS:
            raise SystemExit(
                f"budgets/{path.name}: expected <set>.<seconds>s[.seed<N>].json, <set> one of {list(BUDGET_SETS)}"
            )
        name, seconds = match["set"], float(match["seconds"])
        seed = None if match["seed"] is None else int(match["seed"])
        runs, protocol = budget_runs(name, json.loads(path.read_text()), seconds, seed)
        entry = found.setdefault(name, {"budgets": {}, "spread": {}})
        held = entry["budgets"] if seed is None else entry["spread"].setdefault(seconds, {})
        if (seconds if seed is None else seed) in held:
            raise SystemExit(f"budgets/{path.name}: another file holds the same set, budget and seed")
        if seed is None:
            held[seconds] = {"runs": runs, **protocol}
        else:
            held[seed] = runs
            entry.setdefault("spread_jobs", []).append(protocol["jobs"] or 1)
    for name, entry in found.items():
        instances = {frozenset(run.instance for run in budget["runs"]) for budget in entry["budgets"].values()}
        if len(instances) > 1:
            # A run cut short leaves a valid file: its budget would average other instances.
            raise SystemExit(f"budgets {name}: the budgets hold different instances")
        seeds = {budget["seed"] for budget in entry["budgets"].values()}
        if len(seeds) > 1:
            raise SystemExit(f"budgets {name}: the budgets were run with different seeds {sorted(seeds)}")
        for seconds, by_seed in entry["spread"].items():
            if seconds not in entry["budgets"]:
                raise SystemExit(f"budgets {name}: a spread at {seconds:g} s needs {name}.{seconds:g}s.json")
            if seeds & set(by_seed):
                raise SystemExit(f"budgets {name}: a spread file repeats the seed of the main run")
            known = {run.instance for run in entry["budgets"][seconds]["runs"]}
            for runs in by_seed.values():
                if not {run.instance for run in runs} <= known:
                    raise SystemExit(f"budgets {name}: a spread at {seconds:g} s has instances the main run has not")
        entry["budgets"] = dict(sorted(entry["budgets"].items()))
        entry["spread"] = dict(sorted(entry["spread"].items()))
    return {name: found[name] for name in BUDGET_SETS if name in found}


def _seconds(value: float) -> str:
    return f"{value:g} s"


def _gap_text(value: float | None) -> str:
    return "—" if value is None else f"{value:.2f}%"


def _budgets_footer(entry: dict, args: argparse.Namespace) -> str:
    budgets = list(entry["budgets"].values())
    seed, side = budgets[0]["seed"], args.side_by_side
    unreferenced = budgets[0]["unreferenced"]
    left_out = (
        f" {unreferenced} more instances of the run have no reference solution and no gap, so they are left out."
        if unreferenced
        else ""
    )
    return (
        f"Measured {args.date} on {args.machine} with {args.engine}: the engine alone, single-threaded, "
        f"one run per instance and budget (seed {seed}), at most {side} runs side by side.{left_out} "
        "One seed per row — a snapshot, not a statistical study."
    )


def _spread_lines(name: str, entry: dict) -> list[str]:
    """The table of the instances also run with other seeds: mean gap over the seeds (best–worst)."""
    spread = entry["spread"]
    if not spread:
        return []
    budgets = list(spread)
    main_seed = next(iter(entry["budgets"].values()))["seed"]
    seeds = sorted({main_seed, *(seed for by_seed in spread.values() for seed in by_seed)})
    instances: dict[str, BudgetRun] = {}
    for by_seed in spread.values():
        for runs in by_seed.values():
            for run in runs:
                instances.setdefault(run.instance, run)
    lines = [
        "",
        f"**Spread over seeds** ({_listed([str(seed) for seed in seeds])}) on {len(instances)} of the instances: "
        "mean gap over the seeds (best – worst).",
        "",
        f"| Instance | Size | {' | '.join(_seconds(seconds) for seconds in budgets)} |",
        "| --- | --- |" + " ---: |" * len(budgets),
    ]
    ranges: dict[float, list[float]] = {seconds: [] for seconds in budgets}
    for instance, first in instances.items():
        cells = []
        for seconds in budgets:
            main = {run.instance: run for run in entry["budgets"][seconds]["runs"]}
            gaps = [main[instance].gap] + [
                {run.instance: run for run in runs}[instance].gap
                for runs in spread[seconds].values()
                if instance in {run.instance for run in runs}
            ]
            if len(gaps) < len(seeds) or any(gap is None for gap in gaps):
                cells.append("—")
                continue
            ranges[seconds].append(max(gaps) - min(gaps))
            cells.append(f"{statistics.fmean(gaps):.2f}% ({min(gaps):.2f} – {max(gaps):.2f})")
        lines.append(f"| {instance} | {first.size} | {' | '.join(cells)} |")
    widths = [
        f"{statistics.fmean(values):.2f} points at {_seconds(seconds)}" for seconds, values in ranges.items() if values
    ]
    if widths:
        lines += ["", f"The gap of the worst seed exceeds that of the best by {_listed(widths)} on average."]
    return lines


def _moved_lines(budgets: dict[float, dict]) -> list[str]:
    """How many instances ended better or worse with the next budget than with the one before."""
    steps = []
    pairs = list(budgets.items())
    for (shorter, before), (longer, after) in zip(pairs, pairs[1:]):
        old = {run.instance: run.gap for run in before["runs"]}
        better = worse = 0
        for run in after["runs"]:
            gap, was = run.gap, old.get(run.instance)
            if gap == was or run.instance not in old:
                continue
            if was is None or (gap is not None and gap < was):
                better += 1
            else:
                worse += 1
        steps.append(
            f"from {_seconds(shorter)} to {_seconds(longer)} {better} instances ended better and {worse} worse"
            if better or worse
            else f"from {_seconds(shorter)} to {_seconds(longer)} no instance's result changed"
        )
    return ["", f"Between budgets, same seed: {'; '.join(steps)}."] if steps else []


def budgets_block(name: str, entry: dict, args: argparse.Namespace, *, heading: str = "###") -> str:
    """A set's `budgets` block: the summary per budget, the mean gap of each group, the spread."""
    spec = BUDGET_SETS[name]
    budgets = entry["budgets"]
    first_runs = next(iter(budgets.values()))["runs"]
    lines = [
        f"{heading} {spec.title}: gap to the best known by time budget",
        "",
        f"{len(first_runs)} instances. Gap = ({spec.gap_of}, over the runs with a complete plan; "
        "the counts are of all runs. Lower is better.",
        "",
        "| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for seconds, budget in budgets.items():
        stats = budget_stats(budget["runs"])
        n = stats["instances"]
        lines.append(
            f"| {_seconds(seconds)} | {stats['complete']}/{n} | {_gap_text(stats['meanGap'])} | "
            f"{_gap_text(stats['medianGap'])} | {stats['atBest']}/{n} | {stats['within1']}/{n} | {stats['within2']}/{n} |"
        )
    if spec.groups:
        lines += [
            "",
            f"| {spec.group_title} | Instances | {' | '.join(_seconds(seconds) for seconds in budgets)} |",
            "| --- | ---: |" + " ---: |" * len(budgets),
        ]
        for label in spec.groups:
            per_budget = [[run for run in budget["runs"] if run.group == label] for budget in budgets.values()]
            if not per_budget[0]:
                continue
            cells = [_gap_text(budget_stats(runs)["meanGap"]) for runs in per_budget]
            lines.append(f"| {label} | {len(per_budget[0])} | {' | '.join(cells)} |")
    lines += _moved_lines(budgets)
    lines += _spread_lines(name, entry)
    lines += ["", _budgets_footer(entry, args)]
    return "\n".join(lines)


def budgets_summary_block(timed: dict[str, dict], args: argparse.Namespace) -> str:
    """The table of benchmarks/README.md: every set's mean gap and share within 1% at each budget."""
    budgets = sorted({seconds for entry in timed.values() for seconds in entry["budgets"]})
    lines = [
        "| Set | Instances | " + " | ".join(f"{_seconds(seconds)}: mean gap · within 1%" for seconds in budgets) + " |",
        "| --- | ---: |" + " ---: |" * len(budgets),
    ]
    for name, entry in timed.items():
        cells = []
        for seconds in budgets:
            budget = entry["budgets"].get(seconds)
            if budget is None:
                cells.append("not run")
                continue
            stats = budget_stats(budget["runs"])
            share = round(100 * stats["within1"] / stats["instances"]) if stats["instances"] else 0
            cells.append(f"{_gap_text(stats['meanGap'])} · {share}%")
        count = len(next(iter(entry["budgets"].values()))["runs"])
        link = os.path.relpath(BUDGET_SETS[name].readme, BENCHMARKS)
        lines.append(f"| [{BUDGET_SETS[name].title}]({link}) | {count} | {' | '.join(cells)} |")
    unreferenced = [
        f"{entry['budgets'][next(iter(entry['budgets']))]['unreferenced']} of {BUDGET_SETS[name].title}"
        for name, entry in timed.items()
        if next(iter(entry["budgets"].values()))["unreferenced"]
    ]
    left_out = (
        f" Instances without a reference solution are left out ({_listed(unreferenced)})." if unreferenced else ""
    )
    lines += [
        "",
        f"Measured {args.date} on {args.machine} with {args.engine}: the engine alone, single-threaded, one run per "
        f"instance and budget, at most {args.side_by_side} runs side by side. Each set's README has the tables by size or class "
        "where the set has them, and the median, the runs at the best known and within 2%." + left_out,
    ]
    return "\n".join(lines)


def budgets_dataset(name: str, entry: dict, args: argparse.Namespace) -> dict:
    """The homepage entry of a set run at several budgets (`src/data/benchmarkBudgets.ts`)."""
    spec = BUDGET_SETS[name]
    budgets = entry["budgets"]
    groups = []
    for label in spec.groups:
        per_budget = [[run for run in budget["runs"] if run.group == label] for budget in budgets.values()]
        if per_budget[0]:
            groups.append(
                {
                    "label": label,
                    "instances": len(per_budget[0]),
                    "meanGaps": [budget_stats(runs)["meanGap"] for runs in per_budget],
                }
            )
    first = next(iter(budgets.values()))
    return {
        "slug": name,
        "useCase": spec.use_case,
        "title": spec.title,
        "seconds": [int(s) if float(s).is_integer() else s for s in budgets],
        "seed": first["seed"],
        "stats": [budget_stats(budget["runs"]) for budget in budgets.values()],
        "groupTitle": spec.group_title,
        "groups": groups,
        # Instances of the run without a reference solution, left out of `stats`.
        "leftOut": first["unreferenced"],
        "date": args.date,
        "machine": {"en": args.machine, "ko": args.machine_ko},
        "engine": args.engine,
    }


BUDGETS_HEADER = """// GENERATED by optimaru scripts/publish_benchmarks.py — do not edit by hand.
// The engine alone on public instance sets at several time budgets, against the best known.

export interface BudgetStats {
  instances: number;
  /** Runs with a complete plan; the gaps are over these. */
  complete: number;
  /** Percent; null when no run has a complete plan. */
  meanGap: number | null;
  medianGap: number | null;
  /** Runs at the best known (or better), within 1% and within 2% of it, out of `instances`. */
  atBest: number;
  within1: number;
  within2: number;
}

export interface BudgetGroup {
  /** A size bucket or an instance class. */
  label: string;
  instances: number;
  /** One per budget, in the order of `seconds`. */
  meanGaps: (number | null)[];
}

export interface BudgetSet {
  slug: string;
  useCase: string;
  title: string;
  /** The budgets, in seconds per run. */
  seconds: number[];
  seed: number;
  /** One per budget, in the order of `seconds`. */
  stats: BudgetStats[];
  groupTitle: string;
  groups: BudgetGroup[];
  /** Instances of the run without a reference solution, left out of the stats. */
  leftOut: number;
  date: string;
  machine: { en: string; ko: string };
  /** The engine version measured. */
  engine: string;
}

"""


def write_homepage_budgets(path: Path, sets: list[dict]) -> None:
    path.write_text(
        BUDGETS_HEADER + f"export const budgetSets: BudgetSet[] = {json.dumps(sets, indent=2, ensure_ascii=False)};\n"
    )


# ---------------------------------------------------------------------- homepage


def _level_label(name: str) -> str:
    return re.sub(r"(\D)(\d+)$", r"\1 \2", name)


def _penalty(value: float) -> float:
    return round(-float(value), 2) + 0.0  # + 0.0 turns -0.0 into 0.0


def _deciding_level(result: dict) -> tuple[int, list[str]]:
    """The level a row is decided on, and the names of the levels: the first level the solvers
    differ on; on a full tie, the objective (last) level; with one solution only, its first
    non-zero level."""
    scored = {solver: run for solver, run in _runs(result).items() if run.get("score") is not None}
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
    runs = _runs(result)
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


def _dataset(slug: str, use_case: str, kind: str, opponent: str, code: str, command: str, sections: list) -> dict:
    return {
        "slug": slug,
        "useCase": use_case,
        "kind": kind,
        "opponent": opponent,
        "code": code,
        "command": command,
        "sections": sections,
    }


def _section(section_id: str, metric: str, rows: list[dict], *, solvers=("engine", "ortools"), **extra) -> dict:
    return {"id": section_id, "metric": metric, "solvers": list(solvers), **extra, "rows": rows}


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
    dataset = _dataset(
        dataset_slug or slug,
        slug,
        "generated",
        "cp-sat",
        f"{slug}/cpsat",
        f"uv run {slug}-compare --seconds {seconds:g} --workers 8",
        [_section("instances", metric, rows)],
    )
    if caveats:
        dataset["caveats"] = caveats
    return dataset


def vrp_dataset(slug: str, data: dict) -> dict:
    by_instance = _vrp_instances(data)
    series = data["protocol"]["series"]
    rows = []
    for instance, runs in by_instance.items():
        first = next(iter(runs.values()))
        cells = {}
        for backend in ("engine", "ortools"):
            row = runs.get(backend)
            value, text = _vrp_cell(row)
            if row is None:
                cells[backend] = {"value": None, "status": "not run"}
            elif value is None:
                cells[backend] = {
                    "value": None,
                    "status": "incomplete" if row["unassigned"] else "infeasible",
                    "detail": text,
                }
            else:
                cells[backend] = {"value": round(value, 2), "detail": _vrp_distance(row["distance"], row)}
        rows.append(
            {
                "instance": instance,
                "size": f"{first['customer_count']} customers",
                "reference": _vrp_distance(first["best_known_distance"], first),
                "cells": cells,
                "best": _lowest(cells),
            }
        )
    section = _section("instances", "gap", rows, unit="%")
    if series != "a":
        chart = []
        for label in _vrp_groups(series):
            means = _vrp_means(by_instance, label, series)
            if not (means["engine"][2] or means["ortools"][2]):
                continue
            cells = {
                backend: (
                    {"value": None, "status": "incomplete"}
                    if mean is None
                    else {"value": round(mean, 2), "detail": f"{solved} of {runs} complete"}
                )
                for backend, (mean, solved, runs) in means.items()
            }
            chart.append(
                {
                    "instance": label if series == "solomon" else f"{_customers(label)} customers",
                    "size": _instances(max(m[2] for m in means.values())),
                    "cells": cells,
                    "best": _lowest(cells),
                }
            )
        section["chart"] = chart
    command = "uv run python -m vrp_benchmark --series {} --seconds {:g}".format(series, data["protocol"]["seconds"])
    if series == "x":
        command += " --catalog-source mirror"
    if data["protocol"].get("jobs", 1) > 1:
        command += f" --jobs {data['protocol']['jobs']}"
    return _dataset(slug, "vehicle-routing", "public", "routing", "vehicle-routing", command, [section])


def pdp_row(case: dict, *, size: str, reference: bool) -> dict:
    cells, _ = _pdp_cells(case)
    row = {"instance": case["instance"], "size": size, "cells": cells, "best": _lowest(cells)}
    best = case.get("best_known")
    if reference and best is not None:
        row["reference"] = f"{best['vehicles']} vehicles · {_number(best['distance'])}"
        row["ref"] = best["distance"]
    return row


def pdp_li_lim_dataset(cases: list[dict], seconds: float) -> dict:
    full, head = _pdp_split(cases)
    commands = []
    if full:
        commands.append(f"uv run pickup-delivery-public-bench --all --seconds {seconds:g} --backend engine")
    if head:
        # The head-to-head command of one instance, at the sizes the table has it.
        first = head[0]["instance"]
        sizes = [
            0 if case["requests"] == case["total_requests"] else case["requests"]
            for case in head
            if case["instance"] == first
        ]
        commands.append(
            f"uv run pickup-delivery-public-bench --instance {first} "
            + " ".join(f"--requests {size}" for size in sizes)
            + f" --seconds {seconds:g} --workers 8"
        )
    sections = []
    if full:
        rows = []
        for case in full:
            row = pdp_row(case, size=f"{case['requests']} requests", reference=True)
            row["cells"] = {"engine": row["cells"]["engine"]}
            row["best"] = []
            rows.append(row)
        sections.append(_section("all", "distance", rows, solvers=("engine",)))
    if head:
        sections.append(
            _section(
                "head-to-head", "distance", [pdp_row(case, size=_pdp_size(case), reference=False) for case in head]
            )
        )
    return _dataset(
        "li-lim-pdptw",
        "pickup-delivery",
        "public",
        "cp-sat",
        "pickup-delivery/cpsat",
        "\n".join(commands),
        sections,
    )


def _count_rows(results: list[dict], field: str, size) -> list[dict]:
    rows = []
    for result in results:
        cells, _ = _count_cells(result, field)
        row = {"instance": result["instance"], "size": size(result), "cells": cells, "best": _lowest(cells)}
        if result.get("best_known") is not None:
            row["reference"] = _number(result["best_known"])
            row["ref"] = result["best_known"]
        rows.append(row)
    return rows


def _rcpsp_size(result: dict) -> str:
    return f"{result['tasks'] - 2} activities / {result['resources']} resources"


def rcpsp_dataset(results: list[dict], seconds: float, workers: int = 8) -> dict:
    return _dataset(
        "rg30-rcpsp",
        "project-job-scheduling",
        "public",
        "cp-sat",
        "project-job-scheduling/cpsat",
        f"uv run project-job-scheduling-public-bench --all --seconds {seconds:g} --workers {workers}",
        [_section("instances", "makespan", _count_rows(results, "makespan", _rcpsp_size))],
    )


def rcpsp_synthetic_dataset(results: list[dict], seconds: float, workers: int = 8) -> dict:
    """The generated instances of the RG30 shape: a data set of their own, of kind generated,
    so that the public set's counts stay the five instances from the literature."""
    return _dataset(
        "rcpsp-synthetic",
        "project-job-scheduling",
        "generated",
        "cp-sat",
        "project-job-scheduling/cpsat",
        "\n".join(_synthetic_commands("project-job-scheduling-public-bench", results, seconds, workers)),
        [_section("instances", "makespan", _count_rows(results, "makespan", _rcpsp_size))],
    )


def bpp_dataset(results: list[dict], seconds: float) -> dict:
    rows = _count_rows(results, "bins", lambda result: f"{result['items']} items")
    # `--sample-per-class N` picks N evenly spread instances of the twenty a Falkenauer class has.
    # The same rounding as `sample_per_class` in benchmarks/bin-packing/cpsat/bin_packing_cpsat/public_benchmark.py: if the two
    # ever differ, the command below falls back to naming every instance, which is still correct.
    numbers = _shared_numbers([result["instance"] for result in results]) or []
    count = len(numbers)
    spread = [f"{(i * 19 + (count - 1) // 2) // (count - 1):02d}" for i in range(count)] if count > 1 else None
    selection = (
        f"--sample-per-class {count}"
        if numbers == spread
        else " ".join(f"--instance {result['instance']}" for result in results)
    )
    return _dataset(
        "falkenauer-bin-packing",
        "bin-packing",
        "public",
        "cp-sat",
        "bin-packing/cpsat",
        f"uv run bin-packing-public-bench {selection} --seconds {seconds:g}",
        [_section("instances", "bins", rows)],
    )


def qaplib_dataset(results: list[dict], seconds: float) -> dict:
    rows = []
    for result in results:
        objective, gap = _qap_gap(result)
        if gap is None:
            continue  # no reference solution in the archive: nothing to measure a gap to
        rows.append(
            {
                "instance": result["instance"],
                "size": f"{result['size']} facilities",
                "reference": f"{result['qaplib_best_known']:,}",
                "cells": {"engine": {"value": round(gap, 2), "detail": f"{objective:,}"}},
                "best": [],
            }
        )
    return _dataset(
        "qaplib",
        "quadratic-assignment",
        "public",
        "cp-sat",
        "quadratic-assignment/cpsat",
        f"uv run quadratic-assignment-public-bench --all --seconds {seconds:g}",
        [_section("instances", "gap", rows, solvers=("engine",), unit="%")],
    )


def salbp_dataset(sets: dict[str, list[dict]], seconds: float) -> dict:
    rows = []
    for name, _ in SALBP_SETS:
        rows += _count_rows(sets.get(name, []), "stations", lambda result: f"{result['tasks']} tasks")
    # The command of one data set, with the instances the table has from it.
    name, results = next((name, sets[name]) for name in ("large", *sets) if name in sets)
    picked = " ".join(f"--instance {result['instance']}" for result in results)
    return _dataset(
        "salbp-1",
        "assembly-line-balancing",
        "public",
        "cp-sat",
        "assembly-line-balancing/cpsat",
        f"uv run assembly-line-balancing-public-bench --dataset {name} {picked} --seconds {seconds:g}",
        [_section("instances", "stations", rows)],
    )


#: Order of the data sets on the homepage: public instance sets first.
ORDER = (
    "cvrplib-x",
    "cvrplib-a",
    "solomon-vrptw",
    "homberger-vrptw",
    "li-lim-pdptw",
    "rg30-rcpsp",
    "falkenauer-bin-packing",
    "qaplib",
    "salbp-1",
    "school-timetabling",
    "pickup-delivery-synthetic",
    "rcpsp-synthetic",
    *COMPARED,
)


def _current_datasets(path: Path) -> dict[str, dict]:
    """The data sets the homepage file holds, each with the machine it was measured on.

    A file written before data sets named their machine has one machine in `meta`, for all
    of them; it goes into each data set that has none, so a partial refresh keeps it.
    """
    text = path.read_text()
    marker = "export const datasets"
    if marker not in text:
        return {}
    # Reads to the end of the file: write_homepage() writes `datasets` last.
    start = text.index("= [", text.index(marker)) + 2
    current = {entry["slug"]: entry for entry in json.loads(text[start:].rstrip().rstrip(";"))}
    # write_homepage() writes `meta` as indented JSON followed by ";\n", which its JSON cannot contain.
    meta_start = text.find("export const meta = ")
    if meta_start >= 0:
        body = text[meta_start + len("export const meta = ") : text.index(";\n", meta_start)]
        machine = json.loads(body).get("machine")
        for entry in current.values():
            if machine and "machine" not in entry:
                entry["machine"] = machine
                # Keep the key order of the TypeScript interface: the tables last.
                entry["sections"] = entry.pop("sections")
    return current


HEADER = """// GENERATED by optimaru scripts/publish_benchmarks.py — do not edit by hand.
// The prose of each data set (names, descriptions, notes) is in benchmarkText.ts.

export type Solver = 'engine' | 'ortools';

export interface Cell {
  /** The number the row is decided on; null = no usable result. Lower is better, except for a 'reward'. */
  value: number | null;
  /** Why there is no value: 'no solution', 'incomplete', 'infeasible' or 'not run'. */
  status?: string;
  /** A second line under the value: the full score, the distance, the vehicles used. */
  detail?: string;
}

export interface Row {
  instance: string;
  /** Instance size as the harness describes it, e.g. '152 customers'. */
  size?: string;
  /** Best-known or optimal value, as shown beside the solvers. */
  reference?: string;
  /** The same reference as a number, when the cells are in its unit. */
  ref?: number;
  /** Score level the row is decided on ('hard', 'medium', 'soft'), for scored use cases. */
  level?: string;
  cells: Partial<Record<Solver, Cell>>;
  /** The solver(s) with the best value; empty when the solvers were not both run. */
  best: Solver[];
}

/** 'reward' is a score to maximise (a knapsack's value, a cut's weight); for every other metric lower is better. */
export type Metric = 'gap' | 'distance' | 'makespan' | 'bins' | 'stations' | 'penalty' | 'reward';

export interface Section {
  id: string;
  metric: Metric;
  /** Solvers with a column in this table. */
  solvers: Solver[];
  /** '%' for gaps. */
  unit?: string;
  /** Rows of the summary chart above the table, when there is one. */
  chart?: Row[];
  rows: Row[];
}

export interface Dataset {
  slug: string;
  /** Use-case slug, as in the docs and the solutions pages. */
  useCase: string;
  kind: 'public' | 'generated';
  /** The OR-Tools solver the engine is compared with. */
  opponent: 'routing' | 'cp-sat';
  /** Path of the harness under benchmarks/ in the engine repository. */
  code: string;
  /** A command of that harness that produces these tables. */
  command: string;
  /** What the harness says about how the two models differ, if anything. */
  caveats?: string[];
  date: string;
  seconds: number;
  /** The machine the data set was measured on (data sets are refreshed apart, on different machines). */
  machine: { en: string; ko: string };
  sections: Section[];
}

"""


def write_homepage(path: Path, meta: dict, datasets: list[dict]) -> None:
    def const(name: str, kind: str, value) -> str:
        return f"export const {name}{kind} = {json.dumps(value, indent=2, ensure_ascii=False)};\n"

    path.write_text(HEADER + const("meta", "", meta) + "\n" + const("datasets", ": Dataset[]", datasets))


def _load(results: Path, name: str):
    path = results / name
    return json.loads(path.read_text()) if path.exists() else None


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
            if "error" not in result and sorted(_runs(result)) != sorted(SOLVERS):
                raise SystemExit(
                    f"{slug}: {result['instance']} has runs of {sorted(_runs(result)) or 'no solver'}, not of both; "
                    f"a --solver run is published as {slug}.engine.json beside {slug}.cp-sat.json"
                )
    return whole


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("results", type=Path)
    parser.add_argument("--date", required=True)
    parser.add_argument(
        "--machine",
        required=True,
        help="English, e.g. 'one Apple M4 Max Mac (16 cores)'",
    )
    parser.add_argument("--machine-ko", required=True)
    parser.add_argument("--seconds", type=float, default=30.0)
    parser.add_argument("--workers", type=int, default=8)
    parser.add_argument("--ortools", default="9.15")
    parser.add_argument("--homepage", type=Path, default=None)
    parser.add_argument(
        "--engine",
        default=None,
        help="the engine the budgets/ files measured, e.g. 'optimaru 0.13.0 (main at 1122cd3)'; needed with budgets/",
    )
    parser.add_argument(
        "--side-by-side",
        type=int,
        default=None,
        help="the most budgets/ runs that shared the machine at once (each single-threaded), as the tables state it",
    )
    args = parser.parse_args()
    # The budgets/ files are checked first: a refusal must leave every README as it was.
    timed = load_budgets(args.results / "budgets") if (args.results / "budgets").is_dir() else {}
    if timed:
        missing = [name for name in BUDGET_SETS if name not in timed]
        if missing:
            # The summary in benchmarks/README.md and the vehicle-routing block hold several sets.
            raise SystemExit(f"the budgets sets are published together; budgets/ has none of {', '.join(missing)}")
        if not args.engine:
            raise SystemExit("--engine names the engine version the budgets/ files measured")
        if args.side_by_side is None:
            raise SystemExit("--side-by-side states how many budgets/ runs shared the machine at once")
        recorded = max(
            [b["jobs"] or 1 for entry in timed.values() for b in entry["budgets"].values()]
            + [jobs for entry in timed.values() for jobs in entry.get("spread_jobs", [])]
        )
        if recorded > args.side_by_side:
            raise SystemExit(f"budgets/: a file records {recorded} runs side by side, more than --side-by-side")

    datasets: dict[str, dict] = {}

    compare = load_compared(args.results / "compare")

    def compare_footer(results: list[dict]) -> str:
        return (
            f"Measured {args.date} on {args.machine}, {args.seconds:g} s per solver and instance, "
            f"seed {_seed(results, 1)}. The engine runs single-threaded; CP-SAT uses {args.workers} workers "
            "and its budget starts once its model is built. Single runs — treat small differences as noise. "
            "How the runs were made: [benchmarks/README.md](../README.md#publishing-results)."
        )

    for slug in (*COMPARED, *COMPARED_ELSEWHERE):
        if slug not in compare:
            continue
        measured = [result for result in compare[slug] if "error" not in result]
        _check_protocol(slug, measured, args)
        block = compare_block(compare[slug], compare_footer(measured), hard_is_incomplete=slug in HARD_IS_INCOMPLETE)
        place = COMPARED_ELSEWHERE.get(slug)
        if place is None:
            datasets[slug] = compare_dataset(slug, compare[slug], args.seconds)
            _replace_block(_readme_of(slug), block)
            continue
        datasets[place.dataset] = compare_dataset(slug, compare[slug], args.seconds, place.dataset)
        if not place.heading:
            block = block.removeprefix("## Results\n\n")
        _replace_block(place.path, block + (f"\n\n{place.after}" if place.after else ""))

    set_x, set_a = _load(args.results, "vrp-x.json"), _load(args.results, "vrp-a.json")
    for name, data in (("vehicle-routing (Set X)", set_x), ("vehicle-routing (Set A)", set_a)):
        if data:
            _check_vrp(name, data, args)
    if set_x or set_a:
        _replace_block(BENCHMARKS / "vehicle-routing" / "README.md", vrp_block(set_x, set_a, args))
    if set_x:
        datasets["cvrplib-x"] = vrp_dataset("cvrplib-x", set_x)
    if set_a:
        datasets["cvrplib-a"] = vrp_dataset("cvrplib-a", set_a)

    vrptw = {series: _load(args.results, f"vrptw-{series}.json") for series in VRPTW_SERIES}
    vrptw = {series: data for series, data in vrptw.items() if data}
    if vrptw and len(vrptw) < len(VRPTW_SERIES):
        # One results block holds both: publishing one alone would drop the other's tables.
        raise SystemExit("vrptw-solomon.json and vrptw-homberger.json are published together")
    for series, data in vrptw.items():
        _check_vrp(f"vehicle-routing ({series})", data, args)
        if data["protocol"]["series"] != series:
            raise SystemExit(f"vrptw-{series}.json holds the {data['protocol']['series']} series")
        datasets[VRPTW_SERIES[series][0]] = vrp_dataset(VRPTW_SERIES[series][0], data)
    if vrptw:
        _replace_block(BENCHMARKS / "vehicle-routing" / "README.md", vrptw_block(vrptw, args), "vrptw")

    if (args.results / "pdp-synthetic.json").exists():
        raise SystemExit(
            "pdp-synthetic.json is replaced by compare/pickup-delivery.json (pickup-delivery-compare --json)"
        )
    li_lim = _load(args.results, "pdp-li-lim.json")
    pdp = BENCHMARKS / "pickup-delivery"
    if li_lim:
        _check_protocol("pickup-delivery (Li & Lim)", li_lim, args)
        datasets["li-lim-pdptw"] = pdp_li_lim_dataset(li_lim, args.seconds)
        _replace_block(
            pdp / "cpsat" / "PUBLIC_BENCHMARKS.md",
            pdp_li_lim_block(li_lim, args) + "\n\n" + _footer(args, _seed(li_lim, 0)),
        )

    rcpsp, rcpsp_synthetic = _load(args.results, "rcpsp.json"), _load(args.results, "rcpsp-synthetic.json")
    if rcpsp_synthetic and not rcpsp:
        # One data set and one results block: the generated table alone would drop the RG30 one.
        raise SystemExit("rcpsp-synthetic.json is published together with rcpsp.json")
    if rcpsp:
        _check_protocol("project-job-scheduling (RG30)", rcpsp, args)
        if rcpsp_synthetic:
            _check_protocol("project-job-scheduling (generated)", rcpsp_synthetic, args)
        datasets["rg30-rcpsp"] = rcpsp_dataset(rcpsp, args.seconds, args.workers)
        if rcpsp_synthetic:
            datasets["rcpsp-synthetic"] = rcpsp_synthetic_dataset(rcpsp_synthetic, args.seconds, args.workers)
        _replace_block(
            BENCHMARKS / "project-job-scheduling" / "cpsat" / "PUBLIC_BENCHMARKS.md",
            rcpsp_block(rcpsp, args, rcpsp_synthetic),
        )

    bpp = _load(args.results, "bpp.json")
    if bpp:
        _check_protocol("bin-packing", bpp, args)
        datasets["falkenauer-bin-packing"] = bpp_dataset(bpp, args.seconds)
        _replace_block(BENCHMARKS / "bin-packing" / "README.md", bpp_block(bpp, args))

    qaplib = _load(args.results, "qaplib.json")
    if qaplib:
        _check_protocol("quadratic-assignment (QAPLIB)", qaplib, args)
        datasets["qaplib"] = qaplib_dataset(qaplib, args.seconds)
        body = qaplib_block(qaplib, args)
        _replace_block(BENCHMARKS / "quadratic-assignment" / "README.md", "## QAPLIB\n\n" + body, "qaplib")
        _replace_block(BENCHMARKS / "quadratic-assignment" / "cpsat" / "PUBLIC_BENCHMARKS.md", body)

    salbp = {name: _load(args.results, f"salbp-{name}.json") for name, _ in SALBP_SETS}
    salbp = {name: results for name, results in salbp.items() if results}
    if salbp:
        for name, results in salbp.items():
            _check_protocol(f"assembly-line-balancing ({name})", results, args)
        datasets["salbp-1"] = salbp_dataset(salbp, args.seconds)
        block = salbp_block(salbp, args)
        _replace_block(BENCHMARKS / "assembly-line-balancing" / "README.md", block)
        _replace_block(
            BENCHMARKS / "assembly-line-balancing" / "cpsat" / "PUBLIC_BENCHMARKS.md",
            block.removeprefix("## Results\n\n"),
        )

    for stale in ("extra.json", "timetabling.json"):
        if (args.results / stale).exists():
            raise SystemExit(
                f"{stale} is replaced by compare/school-timetabling.json (school-timetabling-compare --json)"
            )

    if timed:
        blocks: dict[Path, list[str]] = {}
        for name, entry in timed.items():
            blocks.setdefault(BUDGET_SETS[name].readme, []).append(budgets_block(name, entry, args))
        for path, texts in blocks.items():
            _replace_block(path, "## Results: time budgets\n\n" + "\n\n".join(texts), "budgets")
        _replace_block(BENCHMARKS / "README.md", budgets_summary_block(timed, args), "budgets")

    for dataset in datasets.values():
        dataset.setdefault("date", args.date)
        dataset.setdefault("seconds", int(args.seconds) if float(args.seconds).is_integer() else args.seconds)
        dataset["machine"] = {"en": args.machine, "ko": args.machine_ko}
        # Keep the key order of the TypeScript interface: the tables last.
        dataset["sections"] = dataset.pop("sections")

    if args.homepage is not None:
        target = args.homepage / "src" / "data" / "benchmarks.ts"
        merged = {**_current_datasets(target), **datasets}
        ordered = [merged[slug] for slug in ORDER if slug in merged]
        ordered += [entry for slug, entry in merged.items() if slug not in ORDER]
        meta = {"ortools": args.ortools, "workers": args.workers}
        write_homepage(target, meta, ordered)
        print(f"homepage: {len(ordered)} data sets ({len(datasets)} from this run)")
        if timed:
            write_homepage_budgets(
                args.homepage / "src" / "data" / "benchmarkBudgets.ts",
                [budgets_dataset(name, entry, args) for name, entry in timed.items()],
            )
            print(f"homepage: {len(timed)} sets run at several budgets")


if __name__ == "__main__":
    main()
