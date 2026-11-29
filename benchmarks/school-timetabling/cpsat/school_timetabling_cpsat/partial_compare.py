"""Track 3 of the school-timetabling benchmark: partial timetabling.

A canonical instance of gen_canonical.py loses one weekday (--drop-day) so it cannot be
filled, and both backends solve with the unassigned lessons relaxed (CP-SAT solve_partial,
the engine with unassigned_lessons_cost level=soft); both are rescored with cpsat's
validate.py, with the weekly-period shortfall counted separately. The table goes to
``<out-dir>/RESULTS_track3.md``.

The comparison on the instances as generated (track 2) is ``school_timetabling_cpsat.benchmark``
(``school-timetabling-compare``).

Example (from benchmarks/school-timetabling/cpsat):
    uv run school-timetabling-partial-compare --sizes S,M --seconds 10
"""

from __future__ import annotations

import argparse
import json
import time
from collections import Counter
from pathlib import Path


def _drop_day(problem: dict, day: int) -> int:
    """Removes one weekday so the instance cannot be filled. Returns the cells lost per class.

    The periods stay and only cells go, so the shortfall is exact — no backend
    can place everything, and "how much was filled" becomes the comparison itself.

    Time references to that weekday (teacher/class unavailability, fixed and
    forbidden placements) are removed too — input validation rejects times not
    in the calendar.
    """
    per_day = problem["calendar"]["periods_per_day"]
    lost = int(per_day.get(str(day), 0))
    per_day[str(day)] = 0

    def prune(owner: dict, field: str) -> None:
        if field in owner:
            owner[field] = [slot for slot in owner[field] if slot["day"] != day]

    for teacher in problem["teachers"]:
        prune(teacher, "unavailable")
    for class_group in problem["class_groups"]:
        prune(class_group, "unavailable")
    for course in problem["courses"]:
        prune(course, "fixed_slots")
        prune(course, "forbidden_slots")
    return lost


def run(args) -> None:
    """Partial timetabling — how much of an unfillable instance each backend fills.

    A canonical instance loses one weekday so that periods > cells, and both sides
    solve with unassigned_lessons_cost (weekly periods) relaxed — CP-SAT with
    `solve_partial`, the engine with the equivalent assembly
    (`unassigned_lessons_cost` level=soft). Both
    follow the same contract, "unfilled periods are a penalty, not a hard
    violation", so the comparison is **how much was filled** (placed periods) and
    the soft quality of the result.

    Both results are rescored with cpsat's validate.py, with weekly-period violations counted
    separately — here they are the intended shortfall, not a defect, and the
    other hard violations must be 0.
    """
    from pydantic import ValidationError

    from cpsat_plugins.checkout import use_checkout_engine

    # This checkout's engine, solved here (an API key in the environment is set aside).
    use_checkout_engine("school_timetabling")
    import optimaru.school_timetabling as st
    from optimaru.school_timetabling.constraints import UnassignedLessonsCost, get_constraints
    from teacher_scheduling import SolverConfig, Timetable, TimetableProblem
    from teacher_scheduling.partial import UNASSIGNED_WEIGHT, solve_partial, unassigned_courses
    from teacher_scheduling.solver.config import ObjectiveWeights
    from teacher_scheduling.validate import compute_penalties, validate_timetable

    from . import gen_canonical

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    sizes = gen_canonical.expand_sizes(args.sizes)
    weights = ObjectiveWeights()

    def evaluate_result(problem, problem_dict, timetable) -> dict:
        """Shared rescoring. Separates the weekly-period shortfall from the other hard constraints.

        The other hard constraints are checked on **the placed part only** — the
        problem is re-validated with the weekly periods reduced to the placed counts,
        and courses with nothing placed are dropped. validate.py assumes a complete
        timetable and would report "no 2-period block" even for a block course
        dropped as a whole — in partial timetabling that is the intended shortfall,
        not a violation. Leaving only one cell of a 2-period block, on the other
        hand, is still caught as a violation here.
        """
        missing = sum(item.missing for item in unassigned_courses(problem, timetable))
        scheduled = Counter(lesson.course_id for lesson in timetable.lessons)
        shrunk = {
            **problem_dict,
            "courses": [
                course | {"periods_per_week": placed}
                for course in problem_dict["courses"]
                if (placed := scheduled.get(course["id"], 0))
            ],
        }
        try:
            others = validate_timetable(TimetableProblem.model_validate(shrunk), timetable)
        except ValidationError as exc:
            # The reduced problem itself does not hold = the placement shape is broken (e.g. a
            # 2-period block course with only one cell left). Surface it as a violation.
            others = [f"the partial assignment does not form a valid model: {exc}"]
        penalties = compute_penalties(problem, timetable)
        return {
            "placed": len(timetable.lessons),
            "missing": missing,
            "violations": others,
            "penalties": penalties,
            "weighted": sum(getattr(weights, k) * v for k, v in penalties.items()),
        }

    rows: list[dict] = []
    for size in sizes:
        problem_dict = gen_canonical.generate(size)
        required = sum(c["periods_per_week"] for c in problem_dict["courses"])
        lost = _drop_day(problem_dict, args.drop_day)
        with open(out_dir / f"partial_{size}.json", "w", encoding="utf-8") as f:
            json.dump(problem_dict, f, ensure_ascii=False, indent=2)
        problem = TimetableProblem.model_validate(problem_dict)
        capacity = sum(problem_dict["calendar"]["periods_per_day"].values()) * len(problem_dict["class_groups"])
        print(
            f"\n== partial_{size}: {required} periods, {capacity} cells (weekday {args.drop_day} removed: {lost} cells fewer per class) =="
        )

        print(f"== CP-SAT partial_{size} ({args.seconds}s) ==")
        timetable = solve_partial(
            problem,
            SolverConfig(
                time_limit_seconds=float(args.seconds),
                num_workers=args.workers,
                random_seed=args.seed,
                log_search_progress=False,
            ),
        )
        rows.append(
            {
                "size": size,
                "backend": "cpsat",
                "status": str(timetable.status),
                "wall": timetable.wall_time_seconds,
                "required": required,
                "capacity": capacity,
                **evaluate_result(problem, problem_dict, timetable),
            }
        )

        print(f"== engine partial_{size} ({args.seconds}s) ==")
        t0 = time.perf_counter()
        try:
            # Same contract as cpsat's relaxed mode: one unassigned period = UNASSIGNED_WEIGHT.
            picks = [
                UnassignedLessonsCost(level="soft", weight=UNASSIGNED_WEIGHT)
                if spec.name == "unassigned_lessons_cost"
                else spec
                for spec in get_constraints()
            ]
            converted = st.convert_problem(problem_dict)
            st.solve(converted.table, time_limit_seconds=float(args.seconds), random_seed=args.seed, constraints=picks)
            result = st.convert_solution(converted, wall_time_seconds=time.perf_counter() - t0, constraints=picks)
        except Exception as e:  # noqa: BLE001 — show backend failures in the table as they are
            rows.append(
                {
                    "size": size,
                    "backend": "engine",
                    "status": f"error: {e}",
                    "wall": None,
                    "required": required,
                    "capacity": capacity,
                    "placed": None,
                    "missing": None,
                    "violations": [],
                    "penalties": {},
                    "weighted": None,
                }
            )
            continue
        wall = time.perf_counter() - t0
        timetable = Timetable.model_validate(result)
        rows.append(
            {
                "size": size,
                "backend": "engine",
                "status": str(timetable.status),
                "wall": wall,
                "required": required,
                "capacity": capacity,
                **evaluate_result(problem, problem_dict, timetable),
            }
        )

    lines = [
        f"## Track 3: partial timetabling — C++ canonical vs CP-SAT ({args.seconds}s, seed {args.seed})",
        "",
        f"Instances made unfillable (periods > cells) by removing weekday {args.drop_day}. Both sides relax the"
        f" weekly periods (CP-SAT `solve_partial`, engine `unassigned_lessons_cost level=soft"
        f" weight={UNASSIGNED_WEIGHT}`).",
        "",
        "| instance | backend | status | placed/required | unassigned | hard left | soft penalty | total objective | wall |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for row in rows:
        placed = "-" if row["placed"] is None else f"{row['placed']}/{row['required']}"
        missing = "-" if row["missing"] is None else str(row["missing"])
        hard = str(len(row["violations"]))
        weighted = row["weighted"]
        wall = f"{row['wall']:.1f}s" if row["wall"] is not None else "-"
        # The value both solvers actually minimise: the unassigned penalty + the soft penalty.
        objective = "-" if weighted is None else str(row["missing"] * UNASSIGNED_WEIGHT + weighted)
        lines.append(
            f"| partial_{row['size']} | {row['backend']} | {row['status']} | {placed} "
            f"| {missing} | {hard} | {weighted if weighted is not None else '-'} | {objective} | {wall} |"
        )
    lines += [
        "",
        "- The **total objective** (unassigned×10000 + soft) is what both solvers actually minimise — lower is better.",
        "- **placed/required** dominates that objective: one more placed cell is worth 10000 soft points.",
        "- **hard left** are the hard violations besides unassigned lessons. Anything above 0 is a broken solution, not a partial one.",
        "- The weighted penalty is the six soft costs (default weights) over the placed part — it drops when less is placed, so read it with the placed count.",
        "- The two statuses use different axes: CP-SAT proves the relaxed model (OPTIMAL/FEASIBLE), the engine is FEASIBLE when the hard"
        " constraints besides unassigned lessons are 0.",
    ]
    for row in rows:
        if row["violations"]:
            lines += ["", f"### partial_{row['size']} / {row['backend']} remaining hard violations"]
            lines += [f"- {v}" for v in row["violations"][:20]]
    report = "\n".join(lines)
    print("\n" + report)
    (out_dir / "RESULTS_track3.md").write_text(report + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--drop-day",
        type=int,
        default=4,
        help="weekday removed (0=Mon). Periods stay and only cells go, so it cannot be filled",
    )
    parser.add_argument(
        "--sizes",
        default="S,M",
        help="comma-separated: the S,M,L presets, a class count (a multiple of 3), or `ladder`, "
        "the 20 schools of 3 to 60 classes",
    )
    parser.add_argument("--seconds", type=int, default=10)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--workers", type=int, default=8, help="CP-SAT worker count")
    parser.add_argument("--out-dir", default="out")
    run(parser.parse_args(argv))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
