# Semiconductor scheduling benchmark

The [`semiconductor-scheduling`](../../docs/use-cases/semiconductor-scheduling) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `semiconductor_scheduling_cpsat`). The CP-SAT model implements the
same constraints under the same names and units, as external-solver plugins of the domain
specs, so both answers are rescored by the use case's own C++ evaluator; external-solver's
parity tests (`tests/semiconductor_scheduling/test_parity.py`) keep the two cost definitions
identical (formulation notes:
[`cpsat/README.md`](cpsat/README.md)).

```sh
cd benchmarks/semiconductor-scheduling/cpsat
OPTIMARU_USE_CASES=semiconductor_scheduling uv sync   # also builds this checkout's optimaru (semiconductor_scheduling only)
uv run pytest -q                       # benchmark harness tests
uv run semiconductor-scheduling-compare --seconds 10 --workers 8   # engine vs CP-SAT table (--markdown, --json)
```

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

The engine's result on the larger instances varies between runs of the same
build: four 30 s runs of the 18-lot instance on 2026-11-11 gave soft -839, -842,
-881 and -894 (the 6-lot instance repeats to the digit), the table of
2026-11-12 had -843, the one of 2026-11-24 -841, the one of 2026-12-17 -868, and the run in
the table below gave -884. CP-SAT's result on that instance moves too (-857 on 2026-11-11,
-838 on 2026-11-12, -834 on 2026-11-24, -876 on 2026-12-17, -843 here). Read a margin of a few percent in this
table as noise.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| lots6 | 6 lots / 6 machines | **0hard/-163soft** | **0hard/-163soft** |
| lots6-2 | 6 lots / 6 machines | **0hard/-166soft** | **0hard/-166soft** |
| lots6-3 | 6 lots / 6 machines | **0hard/-124soft** | **0hard/-124soft** |
| lots6-4 | 6 lots / 6 machines | **0hard/-151soft** | **0hard/-151soft** |
| lots12 | 12 lots / 6 machines | **0hard/-419soft** | 0hard/-428soft |
| lots12-2 | 12 lots / 6 machines | **0hard/-400soft** | 0hard/-413soft |
| lots12-3 | 12 lots / 6 machines | 0hard/-370soft | **0hard/-368soft** |
| lots12-4 | 12 lots / 6 machines | 0hard/-365soft | **0hard/-358soft** |
| lots18 | 18 lots / 6 machines | 0hard/-884soft | **0hard/-843soft** |
| lots18-2 | 18 lots / 6 machines | **0hard/-865soft** | 0hard/-877soft |
| lots18-3 | 18 lots / 6 machines | 0hard/-820soft | **0hard/-802soft** |
| lots18-4 | 18 lots / 6 machines | 0hard/-638soft | **0hard/-619soft** |
| lots24 | 24 lots / 6 machines | **0hard/-2120soft** | 0hard/-2236soft |
| lots24-2 | 24 lots / 6 machines | **0hard/-1739soft** | 0hard/-1842soft |
| lots24-3 | 24 lots / 6 machines | **0hard/-2960soft** | 0hard/-3164soft |
| lots36 | 36 lots / 6 machines | **0hard/-10593soft** | 0hard/-11733soft |
| lots36-2 | 36 lots / 6 machines | **0hard/-8697soft** | 0hard/-8877soft |
| lots36-3 | 36 lots / 6 machines | **0hard/-10336soft** | 0hard/-10338soft |
| lots48 | 48 lots / 6 machines | **0hard/-24691soft** | 0hard/-26622soft |
| lots48-2 | 48 lots / 6 machines | **0hard/-17980soft** | 0hard/-19769soft |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
