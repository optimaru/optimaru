"""Vehicle routing on public instances: the CVRPLIB Sets X and A, and the VRPTW series."""

from __future__ import annotations

import argparse
import statistics

from .harness_results import lowest
from .tables import homepage_dataset, homepage_section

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


def check_vrp(what: str, data: dict, args: argparse.Namespace) -> None:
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


def vrp_cell(row: dict | None) -> tuple[float | None, str]:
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


def vrp_distance(value: int, row: dict) -> str:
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


def vrp_group(series: str, row: dict) -> str:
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
            if backend in runs and (label is None or vrp_group(series, runs[backend]) == label)
        ]
        gaps = [value for value, _ in map(vrp_cell, rows) if value is not None]
        means[backend] = (statistics.fmean(gaps) if gaps else None, len(gaps), len(rows))
    return means


def _mean_text(mean: tuple) -> str:
    value, solved, runs = mean
    return f"{'-' if value is None else f'{value:.2f}%'} ({solved}/{runs})"


def _vrp_table(by_instance: dict[str, dict[str, dict]]) -> list[str]:
    lines = [
        "| Instance | Customers | Best known | engine | ortools |",
        "|---|---:|---:|---:|---:|",
    ]
    for instance, runs in by_instance.items():
        cells = {name: vrp_cell(runs.get(name)) for name in ("engine", "ortools")}
        values = {name: value for name, (value, _) in cells.items() if value is not None}
        top = min(values.values()) if values else None
        texts = [f"**{text}**" if value is not None and value == top else text for value, text in cells.values()]
        first = next(iter(runs.values()))
        best = vrp_distance(first["best_known_distance"], first)
        lines.append(f"| {instance} | {first['customer_count']} | {best} | {texts[0]} | {texts[1]} |")
    return lines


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


def _vrp_footer(what: str, protocols: list[dict], args: argparse.Namespace) -> str:
    """The footer of a routing results block, whose files share one seed and one `--jobs`.

    `seconds` is checked per file against --seconds (check_vrp); seed and jobs have no flag to check against.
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


def vrp_dataset(slug: str, data: dict) -> dict:
    by_instance = _vrp_instances(data)
    series = data["protocol"]["series"]
    rows = []
    for instance, runs in by_instance.items():
        first = next(iter(runs.values()))
        cells = {}
        for backend in ("engine", "ortools"):
            row = runs.get(backend)
            value, text = vrp_cell(row)
            if row is None:
                cells[backend] = {"value": None, "status": "not run"}
            elif value is None:
                cells[backend] = {
                    "value": None,
                    "status": "incomplete" if row["unassigned"] else "infeasible",
                    "detail": text,
                }
            else:
                cells[backend] = {"value": round(value, 2), "detail": vrp_distance(row["distance"], row)}
        rows.append(
            {
                "instance": instance,
                "size": f"{first['customer_count']} customers",
                "reference": vrp_distance(first["best_known_distance"], first),
                "cells": cells,
                "best": lowest(cells),
            }
        )
    section = homepage_section("instances", "gap", rows, unit="%")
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
                    "best": lowest(cells),
                }
            )
        section["chart"] = chart
    command = "uv run python -m vrp_benchmark --series {} --seconds {:g}".format(series, data["protocol"]["seconds"])
    if series == "x":
        command += " --catalog-source mirror"
    if data["protocol"].get("jobs", 1) > 1:
        command += f" --jobs {data['protocol']['jobs']}"
    return homepage_dataset(slug, "vehicle-routing", "public", "routing", "vehicle-routing", command, [section])
