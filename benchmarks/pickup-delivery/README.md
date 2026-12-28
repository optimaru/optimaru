# Pickup delivery benchmark

The [`pickup-delivery`](../../docs/use-cases/pickup-delivery) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `pickup_delivery_cpsat`). The CP-SAT model implements the
same constraints under the same names and units. Every plan of both solvers is rechecked by
an independent scorer (`cpsat/pickup_delivery_cpsat/evaluator`: pairing, precedence, capacity,
every time window), never by a solver's own score. The model is kept here
(`cpsat/pickup_delivery_cpsat/model`, external-solver v0.3.0's ported to the 0.6 input), and
the parity tests in `cpsat/tests/` (external-solver v0.3.0's `test_constraint_parity.py` and
`test_solve.py`, ported, and `test_model.py` for the 0.6 input) keep the two cost definitions identical.

```sh
cd benchmarks/pickup-delivery/cpsat
OPTIMARU_USE_CASES=pickup_delivery uv sync   # also builds this checkout's optimaru (pickup_delivery only)
uv run pytest -q                       # model parity and comparison smoke tests
uv run pickup-delivery-compare --seconds 10                # engine vs CP-SAT on the generated ladder
uv run pickup-delivery-public-bench --help              # Li & Lim PDPTW (SINTEF TOP archive)
```

`pickup-delivery-compare` (`pickup_delivery_cpsat/benchmark.py`) is the comparison every
benchmark has, on the shared runner and its flags (`--instance`, `--seconds`, `--seed`,
`--workers`, `--solver`, `--json`, `--markdown`; see [`benchmarks/README.md`](../README.md)). Its
instances are seeded Li & Lim-shaped ones (`synthetic_instance` in `public_benchmark.py`):
customers in a 100 x 100 square, half in six clusters, service time 90, one vehicle per three
requests, at 10, 15, 20, 25, 30, 40, 50, 75, 100 and 200 requests on instance seeds 0 and 1,
named `r<requests>` (seed 0) and `r<requests>-2` (seed 1). A cell is the independent score,
`<-requests left out>hard/<-distance>soft`: every request served first, then the least
distance (Li & Lim units, every leg rounded to a tenth); the runner also compares the engine's
own unassigned requests and driving time with it (`crosscheck`). `--json` is what
[`scripts/local/publish_benchmarks.py`](../../scripts/local/publish_benchmarks.py) reads, as
`compare/pickup-delivery.json`.

At 400 requests the CP-SAT model was still being built after 10 minutes at 11 GB
(2026-10-29), so the ladder stops at 200; the public runner still runs a generated instance of
any size, one per size and seed (`--synthetic N` repeats, `--synthetic-seeds` is
comma-separated and defaults to `--seed`):

```sh
uv run pickup-delivery-public-bench --synthetic 400 --synthetic-seeds 0 --seconds 30 --backend engine
```

Public-instance protocol and results: [`cpsat/PUBLIC_BENCHMARKS.md`](cpsat/PUBLIC_BENCHMARKS.md).

CP-SAT formulation notes: [`cpsat/README.md`](cpsat/README.md).

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

CP-SAT's 30 s result on these instances moves from run to run, both ways: at 40 requests
on instance seed 0 the table of 2026-11-12 had 14 vehicles / 3,229.4, the one of 2026-11-24 left
stops unserved, and the one below serves every request (`0hard/-3346.3soft`). Read a CP-SAT
row here as one draw.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| r10 | 10 requests / 4 vehicles | **0hard/-846.3soft** | **0hard/-846.3soft** |
| r10-2 | 10 requests / 4 vehicles | **0hard/-945.8soft** | **0hard/-945.8soft** |
| r15 | 15 requests / 5 vehicles | **0hard/-1085.2soft** | **0hard/-1085.2soft** |
| r15-2 | 15 requests / 5 vehicles | **0hard/-1180soft** | **0hard/-1180soft** |
| r20 | 20 requests / 7 vehicles | **0hard/-1477.6soft** | **0hard/-1477.6soft** |
| r20-2 | 20 requests / 7 vehicles | **0hard/-1512.1soft** | **0hard/-1512.1soft** |
| r25 | 25 requests / 9 vehicles | **0hard/-1636.5soft** | **0hard/-1636.5soft** |
| r25-2 | 25 requests / 9 vehicles | **0hard/-1775.2soft** | **0hard/-1775.2soft** |
| r30 | 30 requests / 10 vehicles | **0hard/-1996.9soft** | 0hard/-2000.2soft |
| r30-2 | 30 requests / 10 vehicles | **0hard/-2383soft** | 0hard/-2455.8soft |
| r40 | 40 requests / 14 vehicles | **0hard/-2776soft** | 0hard/-3346.3soft |
| r40-2 | 40 requests / 14 vehicles | **0hard/-2722.4soft** | -1hard/-3311.2soft (incomplete: leaves requests unserved) |
| r50 | 50 requests / 17 vehicles | **0hard/-3369.6soft** | -41hard/-629.3soft (incomplete: leaves requests unserved) |
| r50-2 | 50 requests / 17 vehicles | **0hard/-3409soft** | -45hard/-517.8soft (incomplete: leaves requests unserved) |
| r75 | 75 requests / 25 vehicles | **0hard/-4564.2soft** | — (no solution in time) |
| r75-2 | 75 requests / 25 vehicles | **0hard/-4590.9soft** | — (no solution in time) |
| r100 | 100 requests / 34 vehicles | **0hard/-5616.4soft** | — (no solution in time) |
| r100-2 | 100 requests / 34 vehicles | **0hard/-5777.2soft** | — (no solution in time) |
| r200 | 200 requests / 67 vehicles | **0hard/-10498.4soft** | — (no solution in time) |
| r200-2 | 200 requests / 67 vehicles | **0hard/-11629.1soft** | — (no solution in time) |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).

The Li & Lim results are in [`cpsat/PUBLIC_BENCHMARKS.md`](cpsat/PUBLIC_BENCHMARKS.md).
<!-- results:end -->
