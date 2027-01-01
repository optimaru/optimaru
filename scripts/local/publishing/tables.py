"""What the tables of several data sets share: number texts, cells, footers, README blocks and homepage entries."""

from __future__ import annotations

import argparse
from pathlib import Path

from .harness_results import SOLVERS, lowest, runs_by_solver

ROOT = Path(__file__).resolve().parents[3]
BENCHMARKS = ROOT / "benchmarks"


def number_text(value: float) -> str:
    """1234.5 -> '1,234.5'; whole numbers lose the decimals."""
    return f"{value:,.2f}".rstrip("0").rstrip(".")


def signed_percent(percent: float) -> str:
    """+5.1% / -0.3%; a difference that rounds to nothing has no sign."""
    text = f"{percent:+.1f}%"
    return "0.0%" if text in ("+0.0%", "-0.0%") else text


def listed(items: list[str]) -> str:
    """'a', 'a and b', 'a, b and c'."""
    items = list(items)
    return items[0] if len(items) == 1 else f"{', '.join(items[:-1])} and {items[-1]}"


def bold_lowest(cells: dict[str, dict], texts: dict[str, str]) -> dict[str, str]:
    best = lowest(cells)
    return {name: f"**{text}**" if name in best else text for name, text in texts.items()}


def count_cells(result: dict, field: str) -> tuple[dict[str, dict], dict[str, str]]:
    """Cells of a bin-count / station-count / makespan result; a missing CP-SAT run is 'not run'."""
    runs = runs_by_solver(result)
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
            cells[key], texts[key] = {"value": run[field]}, number_text(run[field])
    return cells, texts


def measured_footer(args: argparse.Namespace, seed: int, *, workers: bool = True) -> str:
    text = f"Measured {args.date} on {args.machine}, {args.seconds:g} s per solver and instance, seed {seed}. "
    if workers:
        text += (
            f"The engine runs single-threaded; CP-SAT uses {args.workers} workers and its budget starts once "
            "its model is built. "
        )
    return text + "Single runs, so a snapshot and not a statistical study."


def replace_block(path: Path, body: str, tag: str = "results") -> None:
    text = path.read_text()
    opening, closing = f"<!-- {tag}:start -->", f"<!-- {tag}:end -->"
    start, end = text.index(opening), text.index(closing)
    path.write_text(text[:start] + opening + "\n" + body.strip() + "\n" + text[end:])


def homepage_dataset(
    slug: str, use_case: str, kind: str, opponent: str, code: str, command: str, sections: list
) -> dict:
    return {
        "slug": slug,
        "useCase": use_case,
        "kind": kind,
        "opponent": opponent,
        "code": code,
        "command": command,
        "sections": sections,
    }


def homepage_section(section_id: str, metric: str, rows: list[dict], *, solvers=("engine", "ortools"), **extra) -> dict:
    return {"id": section_id, "metric": metric, "solvers": list(solvers), **extra, "rows": rows}


def count_rows(results: list[dict], field: str, size) -> list[dict]:
    rows = []
    for result in results:
        cells, _ = count_cells(result, field)
        row = {"instance": result["instance"], "size": size(result), "cells": cells, "best": lowest(cells)}
        if result.get("best_known") is not None:
            row["reference"] = number_text(result["best_known"])
            row["ref"] = result["best_known"]
        rows.append(row)
    return rows
