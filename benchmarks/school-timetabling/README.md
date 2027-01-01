# School timetabling benchmark

Transcribes the Timefold Quickstarts `school-timetabling` example's constraint scoring (Apache-2.0),
with modifications; see the repository [NOTICE](../../NOTICE).

A harness that solves the same instances with the engine and OR-Tools CP-SAT
and compares them, in three tracks:

- Track 1: the six constraints of the quickstart model, which measures search speed.
- Track 2: the canonical model with every constraint. This is the comparison every benchmark has,
  and the [Results](#results) below are its table.
- Track 3: track 2's schools with one weekday removed, which measures how much each solver places.

It is the package `school_timetabling_cpsat` of the `uv` project [`cpsat/`](cpsat) and runs from
that directory:

```sh
cd benchmarks/school-timetabling/cpsat
OPTIMARU_USE_CASES=school_timetabling uv sync   # also builds this checkout's optimaru (school_timetabling only)
uv run pytest -q                                # the CP-SAT model's tests and its parity with the engine
uv run school-timetabling-compare --help        # the engine vs CP-SAT comparison (track 2)
uv run school-timetabling-quickstart-compare --help   # track 1
uv run school-timetabling-partial-compare --help      # track 3
```

The helper modules also run on their own, as
`uv run python -m school_timetabling_cpsat.<module>` (`evaluate`, `cpsat_quickstart`,
`gen_quickstart`, `gen_canonical`). Tracks 1 and 3 and the generators write to `out/` in the
working directory (`--out-dir`); the comparison prints its table, or JSON with `--json`.

| File (`cpsat/school_timetabling_cpsat/`) | Role |
| --- | --- |
| `benchmark.py` | `school-timetabling-compare`: track 2, the engine vs CP-SAT comparison on the canonical model, in the shape every benchmark's `benchmark.py` has (the shared runner `cpsat_plugins.benchmark.run_cli`) |
| `model/` | The CP-SAT reference: the canonical model, its solver and its checks ([below](#cp-sat-reference-model)) |
| `validator/` | Track-2 rescoring for that runner: `model/validate.py`'s hard-violation count and soft penalty at the default weights, as a `hard/soft` score |
| `quickstart_compare.py` | `school-timetabling-quickstart-compare`: track 1 (cross-check gate, C++ bench vs CP-SAT, rescoring) |
| `partial_compare.py` | `school-timetabling-partial-compare`: track 3, partial timetabling |
| `evaluate.py` | Track-1 shared evaluator: recomputes the quickstart model's six-constraint score from a solution (checked against each solver's self-report); its per-term keys are the `*_cost` names below, each holding the raw cost (the reward `teacher_time_efficiency_cost` is <= 0) |
| `cpsat_quickstart.py` | Track-1 CP-SAT solver (six constraints: hard as constraints, the three soft ones as the objective) |
| `gen_quickstart.py` | Track-1 generator: the S/M/L schools (seeded) and the fixed cross-check instance, each written as `<name>.json` (for the two modules above) and `<name>.sttxt` (the same data as plain tokens, for the C++ bench) |
| `gen_canonical.py` | Track-2 generator of canonical `TimetableProblem`s (blocks / parallel sections / team teaching / unavailability, with a load check): the presets S/M/L, any class count that is a multiple of 3, and `ladder`, the 20 schools of 3 to 60 classes |
| `../cpp/st_quality_bench.cpp` | Track-1 C++ side: reads a `.sttxt` instance, solves it and dumps the solution; cross-check mode. It generates nothing |

## Track 1: the quickstart model's six constraints

The shared logic is the six constraints of the quickstart model (`optimaru.school_timetabling.quickstart`)
(`room_conflict_cost` / `teacher_conflict_cost` / `class_conflict_cost` hard,
`teacher_room_change_cost` / `teacher_time_efficiency_cost` (a reward) /
`class_subject_repeat_cost` soft). The model's seventh term, `teacher_unavailability_cost`,
gets empty data (`teacherUnavailable`) in these
instances, so it contributes 0.

Size presets (classes / teachers / rooms, `PRESETS` in `gen_quickstart.py`):
`S: 6/12/7 (204 lessons)`, `M: 12/20/13 (408 lessons)`, `L: 24/40/25 (816 lessons)`.
The grid is 5 days × 8 periods = 40 slots. `gen_quickstart.py` draws each school from
`random.Random(seed)` alone, so a seed is the same school on every platform; `--seed`
(default 1) draws the school and seeds both solvers.

```sh
# C++ build, cross-check gate, S and M at 10 s each, rescoring, Markdown table
uv run school-timetabling-quickstart-compare --sizes S,M --seconds 10
```

The result is `out/RESULTS_track1.md`. The cross-check gate passes only when
the C++ score of `gen_quickstart.py`'s fixed instance matches `evaluate.py`
(`CROSSCHECK_SCORE=-3hard/-3soft`); the two scores are also written to
`out/crosscheck.txt`.

To run the C++ side alone (a tuning sweep), write the instances once and pass a file to the bench
the track built:

```sh
uv run python -m school_timetabling_cpsat.gen_quickstart --sizes S,M,L --seed 1 --out-dir out
../../../build/st-bench/school_timetabling/st_quality_bench out/instance_L.sttxt 1 10   # instance, seed, seconds
```

`--school CLASSES TEACHERS ROOMS` (repeatable) writes a school of any other shape, as
`instance_<classes>x<teachers>x<rooms>`; `--sizes ""` leaves the presets out.

Measured 2026-11-30 on one Apple M4 Max Mac (16 cores) with optimaru 0.12.1 and OR-Tools 9.15:
30 s per solver and instance, seed 1, one run, beside two single-threaded jobs. The engine runs
single-threaded, CP-SAT with 8 workers. Higher is better; every rescored score equals the
solver's own.

| instance | solver | final (rescored) | first feasible | moves/s |
| --- | --- | --- | --- | --- |
| S: 6 classes/12 teachers/7 rooms | **cpp** | **0hard/175soft** | 0 ms | 16,404,328 |
| S | cpsat (8 workers) | 0hard/163soft | 1790 ms | n/a |
| M: 12 classes/20 teachers/13 rooms | **cpp** | **0hard/345soft** | 3 ms | 16,114,951 |
| M | cpsat (8 workers) | 0hard/-80soft | 4949 ms | n/a |
| L: 24 classes/40 teachers/25 rooms | **cpp** | **0hard/678soft** | 16 ms | 11,578,706 |
| L | cpsat (8 workers) | n/a (no feasible solution within 30 s, UNKNOWN) | n/a | n/a |

## Track 2: full canonical constraints, C++ canonical vs CP-SAT

The canonical `TimetableProblem` ([its JSON](../../docs/use-cases/school-timetabling/json.md)),
with every hard and soft canonical constraint, is solved under the same time limit by CP-SAT
(`model.solve`) and the C++ canonical engine (`optimaru.school_timetabling.solve`,
single-threaded; the CP-SAT model imports the engine's constraint specs, so both need the
extension built); both results are rescored with `model/validate.py`.

This is the comparison every benchmark has: `benchmark.py` follows the same contract as the
other use cases' (`instances()`, `solve_engine`, `solve_cpsat`, ...) and runs on the shared runner
(`cpsat_plugins.benchmark`), with the same flags (`--instance`, `--seconds`, `--seed`,
`--workers`, `--solver`, `--json`, `--markdown`; see [`benchmarks/README.md`](../README.md)).

```sh
uv run school-timetabling-compare --seconds 10
uv run school-timetabling-compare --instance canonical_6 --instance canonical_12 --instance canonical_24 --seconds 10
uv run school-timetabling-compare --seconds 30 --json > compare/school-timetabling.json
```

The instances are the 20 schools of `gen_canonical.LADDER`, 3 to 60 classes in steps of 3,
named `canonical_<classes>`. Every class has 34 periods a week.
The S, M and L presets are `canonical_6`, `canonical_12` and `canonical_24`. The score of a
timetable is `validate.py`'s, as `<-hard violations>hard/<-weighted penalty>soft` (higher is
better, so `0hard/-1737soft` is a timetable without a hard violation and a penalty of 1,737 at
the default weights); the runner also compares the engine's own score with it (`crosscheck`),
when the engine reports a feasible timetable (it reports no count of hard violations).
A CP-SAT run that ends without a timetable is shown with its status (`UNKNOWN`: no solution in
time). [`scripts/local/publish_benchmarks.py`](../../scripts/local/publish_benchmarks.py) reads the JSON as
`compare/school-timetabling.json`, like every other comparison's, and writes the
[Results](#results) table from it.

## Track 3: partial timetabling (unassigned lessons allowed)

A canonical instance (`--sizes`: the presets S, M and L, a class count that is a multiple of
3, or `ladder`) loses one weekday (`--drop-day`, default 4 = Friday) so
that **periods > cells**, and both sides solve with `unassigned_lessons_cost`
(weekly periods) relaxed: CP-SAT with `solve_partial`, the engine with the
equivalent assembly (`unassigned_lessons_cost level=soft weight=10000`, the
documented soft weight `UNASSIGNED_LESSONS_SOFT_WEIGHT`). Placing everything is
impossible from the start, so the comparison is **how much gets filled**.

```sh
uv run school-timetabling-partial-compare --sizes S,M --seconds 10
```

The result is `out/RESULTS_track3.md` (placed/required · unassigned · hard
left · weighted penalty).

How to read it:

- **placed/required** is the score. Placing less also lowers the weighted
  penalty, so read the two together.
- **hard left** counts hard violations other than unassigned lessons. A valid
  partial solution has a value of 0 in this column.
- Time references (teacher/class unavailability, fixed and forbidden
  placements) pointing at the removed weekday are removed too, because input
  validation rejects times that are not in the calendar.

## Fairness notes

- `st_quality_bench` accepts environment overrides for tuning sweeps
  (`ST_BENCH_ASMOVE_WEIGHT` / `ST_BENCH_ASMOVE_MAXRUIN` /
  `ST_BENCH_NEARBY_PROB` / `ST_BENCH_LA_SIZE`). **Unset, the solver defaults
  apply**. CI and the published tables always run without them. They change
  search knobs only, never the scoring semantics.
- Both solvers get the same instance (one dict, written as JSON for CP-SAT and as tokens
  for C++) and the same wall-clock budget.
- C++ runs single-threaded, CP-SAT as an 8-worker portfolio by default (`--workers`).
- moves/s: C++ is estimated from the improvement trajectory (one move per
  step); CP-SAT has none.
- Every solution enters the table through the shared evaluator's rescoring
  (`evaluate.py`, or `validate.py` for track 2), never through its self-reported score.

## CI

[`school-timetabling-bench.yml`](../../.github/workflows/school-timetabling-bench.yml), run by hand
(Actions > school-timetabling-bench > Run workflow, `seconds` per instance, default 10), runs the C++
tests, the cross-check gate and the three tracks, and publishes the tables in the job summary.
It runs on a machine with 4 vCPUs, so its numbers differ from the tables here.

`ci.yml` runs the C++ tests on every pull request. Once a week, and when a pull request touches
school timetabling, its benchmark, the engine or the shared Python and build files, it also runs the
cross-check gate, track 1 at size S and every school of track 2, for one second each.

## CP-SAT reference (`model/`)

Its constraint registry (`model/solver/registry.py`) subclasses the
engine's specs (`optimaru.school_timetabling.constraints`): the same 17 names, the same
`(weight=None, level=None, exponent=1.0, *, offset=0.0, clip=True)` knobs and the engine's defaults from
`optimaru.school_timetabling.constraint_info()`; nothing is restated. The hard constraints
are CP-SAT model constraints, so on this path:

- `unassigned_lessons_cost` with `level="soft"` is partial timetabling (`solve_partial`).
  `weight=None` there is the engine default, 1, so a lesson would be dropped to save a single
  teacher gap (20): pass `weight=UNASSIGNED_WEIGHT` (10000, the engine's
  `UNASSIGNED_LESSONS_SOFT_WEIGHT`) for partial timetabling, as `solve_partial` does;
- every other hard constraint refuses `level="soft"`, and a weight 0 leaves it out.
  `fixed_slots_cost` / `parallel_groups_cost` are not flippable in the engine either; the
  other eight (`class_conflict_cost` ... `teacher_max_consecutive_periods_cost`) are model
  constraints here without a penalty form, so they are structural on CP-SAT only, although the
  engine lists them as flippable;
- a soft constraint with `level="hard"` forbids every violation (`model.add(expr == 0)`);
  `level="medium"` is refused, as by the engine (this use case has no medium level);
- weights must be integers and `exponent` must be 1 (a linear CP-SAT objective);
- an integral `offset` / `clip` is shaped as the engine shapes it on a soft constraint: the
  one total of a global constraint, or each calendar slot of `avoided_period_cost` /
  `non_preferred_period_cost` (an empty slot included); a hard constraint (a model
  constraint here) and a fractional offset refuse a non-zero offset, and `clip=False` with
  an offset on hard is refused first, with the engine's message (hard 0 must mean no
  violation);
- a constraint listed several times in `solve(constraints=...)` adds one objective term per
  entry, each with its own knobs, its level included (`avoided_period_cost` once hard
  and once soft forbids the avoided periods and still prices its soft repeat);
  `Timetable.penalties` reports each name's raw count once, and `registry.merge` keeps its
  replace-by-name semantics.

`Timetable.penalties`, `validate.compute_penalties` and `SolverConfig.weights` are keyed by
the soft constraint names (`teacher_gap_cost`, ...), the same keys as the engine.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| canonical_3 | 3 classes / 11 teachers / 39 courses | 0hard/-135soft | **0hard/-114soft** |
| canonical_6 | 6 classes / 15 teachers / 72 courses | 0hard/-348soft | **0hard/-343soft** |
| canonical_9 | 9 classes / 20 teachers / 105 courses | 0hard/-607soft | **0hard/-571soft** |
| canonical_12 | 12 classes / 23 teachers / 138 courses | **0hard/-1116soft** | 0hard/-1301soft |
| canonical_15 | 15 classes / 28 teachers / 171 courses | **0hard/-1507soft** | 0hard/-1645soft |
| canonical_18 | 18 classes / 34 teachers / 204 courses | **0hard/-1710soft** | 0hard/-1846soft |
| canonical_21 | 21 classes / 42 teachers / 237 courses | **0hard/-1735soft** | 0hard/-2211soft |
| canonical_24 | 24 classes / 42 teachers / 270 courses | **0hard/-2700soft** | 0hard/-3210soft |
| canonical_27 | 27 classes / 49 teachers / 303 courses | **0hard/-2768soft** | 0hard/-3673soft |
| canonical_30 | 30 classes / 53 teachers / 336 courses | **0hard/-3105soft** | 0hard/-4212soft |
| canonical_33 | 33 classes / 62 teachers / 369 courses | **0hard/-3235soft** | 0hard/-4173soft |
| canonical_36 | 36 classes / 63 teachers / 402 courses | **0hard/-4089soft** | 0hard/-5380soft |
| canonical_39 | 39 classes / 68 teachers / 435 courses | **0hard/-4273soft** | 0hard/-5815soft |
| canonical_42 | 42 classes / 76 teachers / 468 courses | **0hard/-4510soft** | 0hard/-6436soft |
| canonical_45 | 45 classes / 81 teachers / 501 courses | **0hard/-4742soft** | 0hard/-6963soft |
| canonical_48 | 48 classes / 82 teachers / 534 courses | **0hard/-5743soft** | — (no solution in time) |
| canonical_51 | 51 classes / 91 teachers / 567 courses | **0hard/-5760soft** | 0hard/-8451soft |
| canonical_54 | 54 classes / 95 teachers / 600 courses | **0hard/-5910soft** | 0hard/-9024soft |
| canonical_57 | 57 classes / 102 teachers / 633 courses | **0hard/-6068soft** | 0hard/-9289soft |
| canonical_60 | 60 classes / 102 teachers / 666 courses | **0hard/-7072soft** | 0hard/-10819soft |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs: treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
