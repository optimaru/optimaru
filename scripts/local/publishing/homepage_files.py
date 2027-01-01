"""The homepage's data file, `src/data/generated/benchmarks.json`."""

from __future__ import annotations

import json
from pathlib import Path

from .comparisons import COMPARED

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


def current_datasets(path: Path) -> dict[str, dict]:
    """The data sets the homepage file holds, by slug."""
    return {entry["slug"]: entry for entry in json.loads(path.read_text())["datasets"]}


def write_homepage(path: Path, meta: dict, datasets: list[dict]) -> None:
    path.write_text(json.dumps({"meta": meta, "datasets": datasets}, indent=2, ensure_ascii=False) + "\n")
