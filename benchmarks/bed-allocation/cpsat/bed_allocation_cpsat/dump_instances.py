"""Write the engine/CP-SAT comparison instances as plain text for the C++ bench.

The three instances of ``bed_allocation_cpsat.benchmark.instances`` go to ``<outdir>/<name>.batxt``, so
``benchmarks/bed-allocation/cpp/ba_quality_bench.cpp`` solves the same problems.

Run from the repo root:

    uv run --project benchmarks/bed-allocation/cpsat bed-allocation-dump-instances <outdir>

Format (tokens separated by whitespace; every name must be a single token, which this module asserts):

    BA1
    departments <n>
      <id> <name> <minAge|-> <maxAge|-> <nspec> {<specialty> <priority>}...
    rooms <n>
      <id> <name> <dept> <capacity> <genderLimitation-name> <nequip> {<equip>}...
    beds <n>
      <id> <room> <indexInRoom>
    stays <n>
      <id> <patientName> <gender-name> <age> <prefMaxCap|-> <arrival>
      <departure> <specialty> <nreq> {<equip>}... <npref> {<equip>}...
"""

from __future__ import annotations

import argparse
from pathlib import Path

from . import benchmark


def _token(text: str) -> str:
    if not text or any(ch.isspace() for ch in text):
        raise ValueError(f"not a single token: {text!r}")
    return text


def _opt(value) -> str:
    return "-" if value is None else str(value)


def dump(plan, path: Path) -> None:
    lines: list[str] = ["BA1"]
    lines.append(f"departments {len(plan.departments)}")
    for dept in plan.departments:
        spec = dept.specialty_to_priority
        parts = [
            _token(dept.id),
            _token(dept.name),
            _opt(dept.minimum_age),
            _opt(dept.maximum_age),
            str(len(spec)),
        ]
        for name in sorted(spec):
            parts += [_token(name), str(spec[name])]
        lines.append(" ".join(parts))
    lines.append(f"rooms {len(plan.rooms)}")
    for room in plan.rooms:
        parts = [
            _token(room.id),
            _token(room.name),
            str(room.department),
            str(room.capacity),
            _token(room.gender_limitation.name),
            str(len(room.equipment)),
        ]
        parts += [_token(e) for e in room.equipment]
        lines.append(" ".join(parts))
    lines.append(f"beds {len(plan.beds)}")
    for bed in plan.beds:
        lines.append(f"{_token(bed.id)} {bed.room} {bed.index_in_room}")
    lines.append(f"stays {len(plan.stays)}")
    for stay in plan.stays:
        parts = [
            _token(stay.id),
            _token(stay.patient_name),
            _token(stay.patient_gender.name),
            str(stay.patient_age),
            _opt(stay.patient_preferred_maximum_room_capacity),
            str(stay.arrival_day),
            str(stay.departure_day),
            _token(stay.specialty),
            str(len(stay.patient_required_equipment)),
        ]
        parts += [_token(e) for e in stay.patient_required_equipment]
        parts.append(str(len(stay.patient_preferred_equipment)))
        parts += [_token(e) for e in stay.patient_preferred_equipment]
        lines.append(" ".join(parts))
    path.write_text("\n".join(lines) + "\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Dump the comparison instances for the C++ bench.")
    parser.add_argument("outdir", nargs="?", default="out")
    outdir = Path(parser.parse_args(argv).outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    for name, factory in benchmark.instances().items():
        plan = factory()
        path = outdir / f"{name}.batxt"
        dump(plan, path)
        print(f"{name}: {benchmark.describe(plan)} -> {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
