"""The public instance sets outside routing: RCPSP, Falkenauer bin packing, QAPLIB and SALBP-1."""

from __future__ import annotations

import argparse
import statistics

from .harness_results import (
    common_seed,
    exact_cap,
    runs_by_solver,
    shared_numbers,
    synthetic_commands,
    synthetic_size_and_seed,
)
from .tables import bold_lowest, count_cells, count_rows, homepage_dataset, homepage_section, listed, measured_footer

SALBP_SETS = (("small", 20), ("medium", 50), ("large", 100), ("very-large", 1000))


def _rcpsp_table(results: list[dict]) -> list[str]:
    lines = [
        "| Instance | Activities | Critical path | engine | CP-SAT |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for result in results:
        cells, texts = count_cells(result, "makespan")
        texts = bold_lowest(cells, texts)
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
        seeds = sorted({synthetic_size_and_seed(result)[1] for result in synthetic})
        seeded = "instance seed" if len(seeds) == 1 else "instance seeds"
        lines += [
            "",
            f"**Generated instances of the same shape** (`--synthetic N`, {seeded} {listed(map(str, seeds))}):",
            "four renewable resources of capacity 10, activities of 1 to 10 time units that each use three",
            "of them, and a wide, shallow precedence network (a layer per eight activities).",
            "",
            *_rcpsp_table(synthetic),
        ]
    lines += ["", measured_footer(args, common_seed([*results, *(synthetic or [])], 0))]
    return "\n".join(lines)


def _rcpsp_size(result: dict) -> str:
    return f"{result['tasks'] - 2} activities / {result['resources']} resources"


def rcpsp_dataset(results: list[dict], seconds: float, workers: int = 8) -> dict:
    return homepage_dataset(
        "rg30-rcpsp",
        "project-job-scheduling",
        "public",
        "cp-sat",
        "project-job-scheduling/cpsat",
        f"uv run project-job-scheduling-public-bench --all --seconds {seconds:g} --workers {workers}",
        [homepage_section("instances", "makespan", count_rows(results, "makespan", _rcpsp_size))],
    )


def rcpsp_synthetic_dataset(results: list[dict], seconds: float, workers: int = 8) -> dict:
    """The generated instances of the RG30 shape: a data set of their own, of kind generated,
    so that the public set's counts stay the five instances from the literature."""
    return homepage_dataset(
        "rcpsp-synthetic",
        "project-job-scheduling",
        "generated",
        "cp-sat",
        "project-job-scheduling/cpsat",
        "\n".join(synthetic_commands("project-job-scheduling-public-bench", results, seconds, workers)),
        [homepage_section("instances", "makespan", count_rows(results, "makespan", _rcpsp_size))],
    )


def bpp_block(results: list[dict], args: argparse.Namespace) -> str:
    numbers = shared_numbers([result["instance"] for result in results])
    sample = f"instances {listed(numbers)} of each class" if numbers else f"{len(results)} instances"
    cap = exact_cap(results, "items")
    lines = [
        "## Results",
        "",
        f"Falkenauer: {sample}. Bins used; lower is better and the best value is bold.",
        "",
        "| Instance | Items | Best known | optimaru engine | CP-SAT |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for result in results:
        cells, texts = count_cells(result, "bins")
        texts = bold_lowest(cells, texts)
        lines.append(
            f"| {result['instance']} | {result['items']} | {result['best_known']} | "
            f"{texts['engine']} | {texts['ortools']} |"
        )
    lines += [
        "",
        (f"CP-SAT runs only up to the exact-model size cap (`--exact-max-size`, {cap} items). " if cap else "")
        + measured_footer(args, common_seed(results, 1)),
    ]
    return "\n".join(lines)


def bpp_dataset(results: list[dict], seconds: float) -> dict:
    rows = count_rows(results, "bins", lambda result: f"{result['items']} items")
    # `--sample-per-class N` picks N evenly spread instances of the twenty a Falkenauer class has.
    # The same rounding as `sample_per_class` in benchmarks/bin-packing/cpsat/bin_packing_cpsat/public_benchmark.py: if the two
    # ever differ, the command below falls back to naming every instance, which is still correct.
    numbers = shared_numbers([result["instance"] for result in results]) or []
    count = len(numbers)
    spread = [f"{(i * 19 + (count - 1) // 2) // (count - 1):02d}" for i in range(count)] if count > 1 else None
    selection = (
        f"--sample-per-class {count}"
        if numbers == spread
        else " ".join(f"--instance {result['instance']}" for result in results)
    )
    return homepage_dataset(
        "falkenauer-bin-packing",
        "bin-packing",
        "public",
        "cp-sat",
        "bin-packing/cpsat",
        f"uv run bin-packing-public-bench {selection} --seconds {seconds:g}",
        [homepage_section("instances", "bins", rows)],
    )


def _qap_gap(result: dict) -> tuple[int | None, float | None]:
    run = runs_by_solver(result).get("engine") or {}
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
    lines += ["", summary + measured_footer(args, common_seed(results, 1), workers=False)]
    return "\n".join(lines)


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
    return homepage_dataset(
        "qaplib",
        "quadratic-assignment",
        "public",
        "cp-sat",
        "quadratic-assignment/cpsat",
        f"uv run quadratic-assignment-public-bench --all --seconds {seconds:g}",
        [homepage_section("instances", "gap", rows, solvers=("engine",), unit="%")],
    )


def salbp_block(sets: dict[str, list[dict]], args: argparse.Namespace) -> str:
    everything = [result for name, _ in SALBP_SETS for result in sets.get(name, [])]
    numbers = shared_numbers([result["instance"] for result in everything])
    sample = f"instances {listed(numbers)} of each data set" if numbers else f"{len(everything)} instances"
    cap = exact_cap(everything, "tasks")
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
            cells, texts = count_cells(result, "stations")
            texts = bold_lowest(cells, texts)
            lines.append(
                f"| {name} | {result['instance']} | {result['tasks']} | {result['best_known']} | "
                f"{texts['engine']} | {texts['ortools']} |"
            )
    lines += [
        "",
        (f"CP-SAT runs only up to the exact-model size cap (`--exact-max-size`, {cap} tasks). " if cap else "")
        + measured_footer(args, common_seed(everything, 1)),
    ]
    return "\n".join(lines)


def salbp_dataset(sets: dict[str, list[dict]], seconds: float) -> dict:
    rows = []
    for name, _ in SALBP_SETS:
        rows += count_rows(sets.get(name, []), "stations", lambda result: f"{result['tasks']} tasks")
    # The command of one data set, with the instances the table has from it.
    name, results = next((name, sets[name]) for name in ("large", *sets) if name in sets)
    picked = " ".join(f"--instance {result['instance']}" for result in results)
    return homepage_dataset(
        "salbp-1",
        "assembly-line-balancing",
        "public",
        "cp-sat",
        "assembly-line-balancing/cpsat",
        f"uv run assembly-line-balancing-public-bench --dataset {name} {picked} --seconds {seconds:g}",
        [homepage_section("instances", "stations", rows)],
    )
