"""The engine alone on the public sets at several time budgets (`budgets/`), against the best known."""

from __future__ import annotations

import argparse
import json
import os
import re
import statistics
from pathlib import Path
from typing import NamedTuple

from .harness_results import common_seed
from .public_sets import SALBP_SETS
from .routing import VRP_BUCKETS, VRPTW_CLASSES, VRPTW_SIZES, vrp_cell, vrp_distance, vrp_group
from .tables import BENCHMARKS, listed, number_text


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
    found = common_seed(results, 0)
    if seed is not None and found != seed:
        raise SystemExit(f"{what}: the file name says seed {seed}, its results seed {found}")
    return found


def _routing_budget_runs(
    name: str, what: str, data: dict, seconds: float, seed: int | None
) -> tuple[list[BudgetRun], dict]:
    """`budget_runs` of a file of `vrp_benchmark`, which states its protocol once."""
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
    runs = [
        BudgetRun(
            row["instance"],
            vrp_group(series, row),
            f"{row['customer_count']} customers",
            vrp_cell(row)[0],
            vrp_distance(row["best_known_distance"], row),
        )
        for row in data["results"]
    ]
    return runs, {"seed": protocol["seed"], "jobs": protocol.get("jobs", 1), "unreferenced": 0}


def _budget_run(name: str, what: str, result: dict) -> BudgetRun | None:
    """One result of a public runner's budgets file; None for an instance without a reference solution."""
    instance = result["instance"]
    if name == "pdp-li-lim":
        if result["requests"] != result["total_requests"]:
            raise SystemExit(f"{what}: {instance} is cut to {result['requests']} requests")
        run, best = _engine_only(what, result), result["best_known"]
        gap = None if run["distance"] is None else 100 * (run["distance"] - best["distance"]) / best["distance"]
        reference = f"{best['vehicles']} / {number_text(best['distance'])}"
        return BudgetRun(instance, instance[:-2], "100 customers", gap, reference)
    run = _engine_only(what, result)
    if name == "qaplib":
        best = result["qaplib_best_known"]
        if best is None:
            return None  # no reference solution in the archive: nothing to measure a gap to
        return BudgetRun(instance, "", f"{result['size']} facilities", run.get("gap_to_qaplib_percent"), f"{best:,}")
    if name == "bpp":
        group, size = instance.split("_")[0], f"{result['items']} items"
    else:  # salbp
        group, size = SALBP_SIZES[result["tasks"]], f"{result['tasks']} tasks"
    return BudgetRun(instance, group, size, run.get("gap_to_best_known_percent"), str(result["best_known"]))


def budget_runs(name: str, data, seconds: float, seed: int | None = None) -> tuple[list[BudgetRun], dict]:
    """The runs of one budgets file and what it was run with (`seed`, `jobs`)."""
    what = f"budgets {name} {seconds:g} s"
    if name.startswith("vrp"):
        return _routing_budget_runs(name, what, data, seconds, seed)
    found = _check_budget_file(what, seconds, seed, data)
    runs = [run for result in data if (run := _budget_run(name, what, result)) is not None]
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
    return "—" if value is None else f"{round(value, 2) + 0.0:.2f}%"  # + 0.0: no "-0.00%"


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
        f"**Spread over seeds** ({listed([str(seed) for seed in seeds])}) on {len(instances)} of the instances: "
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
        lines += ["", f"The gap of the worst seed exceeds that of the best by {listed(widths)} on average."]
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
            f"from {_seconds(shorter)} to {_seconds(longer)} {better} {'instance' if better == 1 else 'instances'} "
            f"ended better and {worse} worse"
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
    left_out = f" Instances without a reference solution are left out ({listed(unreferenced)})." if unreferenced else ""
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
