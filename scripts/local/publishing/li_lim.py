"""Pickup and delivery on the public Li & Lim instances."""

from __future__ import annotations

from .harness_results import SOLVERS, lowest, runs_by_solver
from .tables import bold_lowest, homepage_dataset, homepage_section, listed, number_text, signed_percent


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
        f"{run['vehicles']} / {number_text(distance)}",
    )


def _pdp_cells(case: dict) -> tuple[dict[str, dict], dict[str, str]]:
    runs = runs_by_solver(case)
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
        (case for case in cases if "cp-sat" in runs_by_solver(case)),
        key=lambda case: (case["instance"], case["requests"]),
    )
    return full, head


def pdp_li_lim_block(cases: list[dict]) -> str:
    full, head = _pdp_split(cases)
    lines = [
        "Each plan is re-verified independently: every request served, pickup before dropoff on the",
        "same vehicle, capacity and every time window. Distance is the Li & Lim round trip, with every",
        "leg rounded to a tenth of a unit; lower is better. Cells are vehicles / distance.",
    ]
    if head:
        names = list(dict.fromkeys(case["instance"] for case in head))
        partial = sorted({case["requests"] for case in head if case["requests"] < case["total_requests"]})
        sizes = [f"their first {listed([str(count) for count in partial])} requests"] if partial else []
        if any(case["requests"] == case["total_requests"] for case in head):
            sizes.append("whole")
        lines += [
            "",
            f"**Engine and CP-SAT** on {listed(names)}, at {' and '.join(sizes)}:",
            "",
            "| Instance | Requests | engine | CP-SAT |",
            "| --- | --- | --- | --- |",
        ]
        for case in head:
            cells, texts = _pdp_cells(case)
            texts = bold_lowest(cells, texts)
            lines.append(f"| {case['instance']} | {_pdp_size(case)} | {texts['engine']} | {texts['ortools']} |")
    if full:
        lines += [
            "",
            f"**Engine on {len(full)} whole instances**, beside the best-known solution, which ranks by",
            "fewest vehicles first, then distance, on unrounded distances. It is a reference, not",
            "this harness's objective.",
            "",
            "| Instance | Requests | Best known | engine | Distance vs best known |",
            "| --- | ---: | --- | --- | ---: |",
        ]
        for case in full:
            cell, text = _pdp_cell(runs_by_solver(case).get("engine"))
            best = case.get("best_known")
            reference = "—" if best is None else f"{best['vehicles']} / {number_text(best['distance'])}"
            delta = (
                "—"
                if best is None or cell["value"] is None
                else signed_percent(100 * (cell["value"] - best["distance"]) / best["distance"])
            )
            lines.append(f"| {case['instance']} | {case['requests']} | {reference} | {text} | {delta} |")
    return "\n".join(lines)


def pdp_row(case: dict, *, size: str, reference: bool) -> dict:
    cells, _ = _pdp_cells(case)
    row = {"instance": case["instance"], "size": size, "cells": cells, "best": lowest(cells)}
    best = case.get("best_known")
    if reference and best is not None:
        row["reference"] = f"{best['vehicles']} vehicles · {number_text(best['distance'])}"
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
        sections.append(homepage_section("all", "distance", rows, solvers=("engine",)))
    if head:
        sections.append(
            homepage_section(
                "head-to-head", "distance", [pdp_row(case, size=_pdp_size(case), reference=False) for case in head]
            )
        )
    return homepage_dataset(
        "li-lim-pdptw",
        "pickup-delivery",
        "public",
        "cp-sat",
        "pickup-delivery/cpsat",
        "\n".join(commands),
        sections,
    )
