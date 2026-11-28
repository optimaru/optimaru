"""Track 1 of the school-timetabling benchmark: the quickstart model's six constraints.

gen_quickstart.py generates the instances, and the same instances are solved by
  (1) this repository's C++ engine (`st_quality_bench`),
  (2) OR-Tools CP-SAT (`cpsat_quickstart.py`),
and compared in a Markdown table (hard/soft, first-feasible time, moves/s), written to
``<out-dir>/RESULTS_track1.md``. Cross-check gate first: the C++ score of gen_quickstart's
fixed instance must match evaluate.py before the benchmark proceeds. Every solution is
rescored with evaluate.py and compared with its self-report.

The engine vs CP-SAT comparison of the canonical model (track 2) is
``school_timetabling_cpsat.benchmark`` (``school-timetabling-compare``), and partial
timetabling (track 3) is ``school_timetabling_cpsat.partial_compare``.

Example (from benchmarks/school-timetabling/cpsat):
    uv run school-timetabling-quickstart-compare --sizes S,M --seconds 10
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
from pathlib import Path

from . import gen_quickstart
from .evaluate import assignment_from_solution, format_score, load_json, score_assignment

# The repository root (this file is benchmarks/school-timetabling/cpsat/school_timetabling_cpsat/quickstart_compare.py).
REPO_ROOT = Path(__file__).resolve().parents[4]

# Track-1 size presets: (classes, teachers, rooms).
PRESETS = gen_quickstart.PRESETS


def _run(cmd: list[str], **kwargs) -> subprocess.CompletedProcess:
    print(f"$ {' '.join(str(c) for c in cmd)}", flush=True)
    return subprocess.run([str(c) for c in cmd], check=True, text=True, **kwargs)


def _run_bench(cmd: list, pattern: str, **kwargs) -> tuple[subprocess.CompletedProcess, re.Match]:
    """Runs the C++ bench and returns its output with the first match of ``pattern``; on a
    non-zero exit or a missing line, stops with what the bench wrote to stderr (its readers
    say which index or line of the instance file is wrong)."""
    print(f"$ {' '.join(str(c) for c in cmd)}", flush=True)
    proc = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kwargs)
    found = re.search(pattern, proc.stdout)
    if proc.returncode != 0 or found is None:
        raise SystemExit(
            f"{cmd[0]} failed (exit {proc.returncode}, no line matching {pattern!r}):\n{proc.stderr or proc.stdout}"
        )
    return proc, found


def ensure_cpp_bin(explicit: str | None) -> Path:
    """Finds the st_quality_bench binary or builds it with cmake."""
    if explicit:
        return Path(explicit)
    build_dir = REPO_ROOT / "build" / "st-bench"
    binary = build_dir / "school_timetabling" / "st_quality_bench"
    configure = ["cmake", "-S", REPO_ROOT, "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release"]
    configure += ["-DOPTIMARU_USE_CASES=school_timetabling", "-DOPTIMARU_ENGINE_TESTS=OFF"]
    _run(configure, stdout=subprocess.DEVNULL)
    _run(["cmake", "--build", build_dir, "--target", "st_quality_bench", "-j"], stdout=subprocess.DEVNULL)
    return binary


# ---------------------------------------------------------------- cross-check


def crosscheck_gate(cpp_bin: Path, out_dir: Path) -> None:
    """Parity gate between the C++ score calculator and evaluate.py: both score the fixed
    assignment of gen_quickstart's cross-check instance. The two scores go to
    ``<out_dir>/crosscheck.txt`` as well."""
    instance = gen_quickstart.crosscheck()
    crosscheck_text = gen_quickstart.write(instance, out_dir / "crosscheck.json")
    _, found = _run_bench([cpp_bin, "crosscheck", crosscheck_text], r"CROSSCHECK_SCORE=\S+")
    cpp_score = found.group(0)
    print(f"C++ : {cpp_score}")

    eval_score = format_score(score_assignment(instance, [(l["timeslot"], l["room"]) for l in instance["lessons"]]))
    print(f"eval: CROSSCHECK_SCORE={eval_score}")
    (out_dir / "crosscheck.txt").write_text(
        f"C++ : {cpp_score}\neval: CROSSCHECK_SCORE={eval_score}\n", encoding="utf-8"
    )
    if cpp_score != f"CROSSCHECK_SCORE={eval_score}":
        raise SystemExit(f"evaluate.py disagrees: {eval_score}")
    print("cross-check gate: OK")


# ---------------------------------------------------------------- track-1 runners


def run_cpp(cpp_bin: Path, size: str, seed: int, seconds: int, out_dir: Path) -> dict:
    instance = out_dir / f"instance_{size}.sttxt"
    proc, final = _run_bench(
        [cpp_bin, instance, seed, seconds],
        r"QBENCH_CPP_FINAL score=(\S+) feasible=\S+ moves_per_sec=(\d+)",
        timeout=seconds + 120,
    )
    feasible = re.search(r"QBENCH_CPP first_feasible t=(\d+)ms", proc.stdout)
    return {
        "score": final.group(1),
        "moves_per_sec": int(final.group(2)),
        "first_feasible_ms": int(feasible.group(1)) if feasible else None,
        "solution": out_dir / f"instance_{size}.solution_cpp.json",
    }


def run_cpsat(size: str, seed: int, seconds: int, out_dir: Path, workers: int) -> dict:
    from . import cpsat_quickstart

    instance_path = out_dir / f"instance_{size}.json"
    instance = load_json(instance_path)
    assignment, status, meta = cpsat_quickstart.solve_instance(instance, float(seconds), seed=seed, workers=workers)
    solution_path = out_dir / f"instance_{size}.solution_cpsat.json"
    if assignment is None:
        return {"score": f"n/a ({status})", "moves_per_sec": None, "first_feasible_ms": None, "solution": None}
    result = score_assignment(instance, assignment)
    with open(solution_path, "w", encoding="utf-8") as f:
        json.dump(
            {
                "solver": "cpsat",
                "score": format_score(result),
                "status": status,
                "assignment": [
                    {"id": lesson["id"], "timeslot": int(ts), "room": int(r)}
                    for lesson, (ts, r) in zip(instance["lessons"], assignment)
                ],
            },
            f,
            indent=2,
        )
    return {
        "score": format_score(result),
        "moves_per_sec": None,  # CP-SAT has no notion of moves
        "first_feasible_ms": meta["first_feasible_ms"],
        "solution": solution_path,
    }


def rescore(out_dir: Path, size: str, row: dict) -> str:
    """Rescores with the shared evaluator and compares with the self-report."""
    if not row.get("solution") or not Path(row["solution"]).exists():
        return "n/a"
    instance = load_json(out_dir / f"instance_{size}.json")
    solution = load_json(row["solution"])
    rescored = format_score(score_assignment(instance, assignment_from_solution(instance, solution)))
    if rescored != row["score"]:
        rescored += " (self-report mismatch!)"
    return rescored


def run(args) -> None:
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    sizes = [s.strip().upper() for s in args.sizes.split(",")]
    if unknown := [size for size in sizes if size not in PRESETS]:
        raise SystemExit(f"--sizes: unknown preset(s) {unknown}; track 1 has {sorted(PRESETS)}")
    cpp_bin = ensure_cpp_bin(args.cpp_bin)

    print("\n== cross-check gate ==")
    crosscheck_gate(cpp_bin, out_dir)

    rows: dict[tuple[str, str], dict] = {}
    for size in sizes:
        # The seed draws the school and seeds both solvers.
        gen_quickstart.write(gen_quickstart.generate(*PRESETS[size], args.seed), out_dir / f"instance_{size}.json")
        print(f"\n== C++ engine: instance_{size} ({args.seconds}s) ==")
        rows[size, "cpp"] = run_cpp(cpp_bin, size, args.seed, args.seconds, out_dir)
        print(f"== CP-SAT: instance_{size} ({args.seconds}s, workers={args.workers}) ==")
        rows[size, "cpsat"] = run_cpsat(size, args.seed, args.seconds, out_dir, args.workers)

    lines = [
        f"## Track 1: quickstart six constraints ({args.seconds}s, seed {args.seed}, single seed — indicative only)",
        "",
        "| instance | solver | final (self-report) | final (rescored) | first feasible | moves/s |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for size in sizes:
        classes, teachers, rooms = PRESETS[size]
        label = f"{size}: {classes} classes/{teachers} teachers/{rooms} rooms"
        for solver in ("cpp", "cpsat"):
            row = rows.get((size, solver))
            if row is None:
                continue
            feasible_ms = row.get("first_feasible_ms")
            moves = row.get("moves_per_sec")
            lines.append(
                f"| {label} | {solver} | {row.get('score', 'n/a')} | {rescore(out_dir, size, row)} "
                f"| {f'{feasible_ms}ms' if feasible_ms is not None else 'n/a'} "
                f"| {f'{moves:,}' if moves else 'n/a'} |"
            )
    lines += [
        "",
        "- moves/s: C++ estimated from the improvement trajectory (one move per step). Not applicable to CP-SAT.",
        f"- CP-SAT runs {args.workers} parallel workers (portfolio); C++ runs single-threaded.",
        "- Rescoring: evaluate.py (the shared evaluator of the quickstart's six constraints).",
    ]
    report = "\n".join(lines)
    print("\n" + report)
    (out_dir / "RESULTS_track1.md").write_text(report + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sizes", default="S,M", help=f"comma-separated presets of {sorted(PRESETS)}")
    parser.add_argument("--seconds", type=int, default=10)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--workers", type=int, default=8, help="CP-SAT worker count")
    parser.add_argument("--out-dir", default="out")
    parser.add_argument("--cpp-bin", help="path of st_quality_bench (default: built with cmake)")
    run(parser.parse_args(argv))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
