#!/usr/bin/env python3
"""Count a C++ function once per place in the source, not once per template instance.

    python3 scripts/lcov_merge_instances.py coverage/cpp.info   # rewrites the file in place

gcovr writes one LCOV function record (FN / FNDA) per compiled function, so a header-only
engine lists a template once for every type it was instantiated with, and an implicit copy
constructor nobody calls counts as a function of its own. This script merges the records that
start on the same line of the same file into one function, covered when any of them ran (the
"function alias" rule of lcov 2), and recounts the totals: FNF / FNH from the merged records,
LF / LH from the line records (gcovr 8 counts a template's lines once per instance there,
while its DA records are already one per line). Line (DA) and branch records are kept as they
are. Source paths are written relative to the repository root.

CI's coverage-cpp job runs it on gcovr's output before the summary (CONTRIBUTING.md, "Coverage").
"""

from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def merge(text: str, root: Path = ROOT) -> str:
    """Return the tracefile `text` with function records merged per source line."""
    out: list[str] = []
    record: list[str] = []
    for line in text.splitlines():
        if line == "end_of_record":
            out.extend(_merge_record(record, root))
            out.append(line)
            record = []
        else:
            record.append(line)
    out.extend(record)  # lines after the last record (none in a well-formed file)
    return "\n".join(out) + "\n"


def _merge_record(lines: list[str], root: Path) -> list[str]:
    start_of: dict[str, int] = {}  # function name -> its line
    first_name: dict[int, str] = {}  # line -> the name the merged function keeps
    hits: dict[int, int] = {}  # line -> executions of every function starting there
    covered_lines: dict[int, bool] = {}
    rest: list[str] = []
    for line in lines:
        tag, _, value = line.partition(":")
        if tag == "FN":
            number, name = value.split(",", 1)
            # lcov 2 writes FN:<start>,<end>,<name>; gcovr writes FN:<start>,<name>.
            start = int(number)
            start_of[name] = start
            first_name.setdefault(start, name)
            hits.setdefault(start, 0)
        elif tag == "FNDA":
            count, name = value.split(",", 1)
            start = start_of[name]
            hits[start] += int(count)
        elif tag == "DA":
            number, count = value.split(",")[:2]
            covered_lines[int(number)] = covered_lines.get(int(number), False) or int(count) > 0
            rest.append(line)
        elif tag == "SF":
            path = Path(value)
            if path.is_absolute() and path.is_relative_to(root):
                line = f"SF:{path.relative_to(root).as_posix()}"
            rest.append(line)
        elif tag in ("FNF", "FNH", "LF", "LH"):
            continue
        else:
            rest.append(line)
    functions = [f"FN:{start},{first_name[start]}" for start in sorted(first_name)]
    functions += [f"FNDA:{hits[start]},{first_name[start]}" for start in sorted(first_name)]
    functions += [f"FNF:{len(hits)}", f"FNH:{sum(1 for n in hits.values() if n > 0)}"]
    totals = [f"LF:{len(covered_lines)}", f"LH:{sum(covered_lines.values())}"]
    # The function records go right after the header lines (TN, SF, VER), as gcovr places them.
    header = 0
    while header < len(rest) and rest[header].partition(":")[0] in ("TN", "SF", "VER"):
        header += 1
    return rest[:header] + functions + rest[header:] + totals


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    path = Path(argv[1])
    path.write_text(merge(path.read_text()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
