# Conference scheduling benchmark

The [`conference-scheduling`](../../docs/use-cases/conference-scheduling) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `conference_scheduling_cpsat`). The CP-SAT model implements the
same constraints under the same names and units, so both answers are
rescored by the use case's own evaluator; parity tests in external-solver
(`tests/conference_scheduling/`) keep the two cost definitions identical.

```sh
cd benchmarks/conference-scheduling/cpsat
OPTIMARU_USE_CASES=conference_scheduling uv sync   # also builds this checkout's optimaru (conference_scheduling only)
uv run pytest -q                       # comparison smoke tests (model tests: external-solver)
uv run conference-scheduling-compare --seconds 10 --workers 8   # engine vs CP-SAT (--markdown, --json)
```

CP-SAT formulation notes: [`cpsat/README.md`](cpsat/README.md).

`dump_instances.py` writes the comparison instances for the engine-only
C++ bench ([`cpp/cs_quality_bench.cpp`](cpp/cs_quality_bench.cpp)), which has no
generator of its own:

```sh
# from the repository root
uv run --project benchmarks/conference-scheduling/cpsat \
    python benchmarks/conference-scheduling/dump_instances.py /tmp/cs     # <name>.cstxt, one per instance
cmake --build build --target cs_quality_bench
./build/conference_scheduling/cs_quality_bench crosscheck /tmp/cs/<name>.cstxt   # the score the dump printed
./build/conference_scheduling/cs_quality_bench /tmp/cs/<name>.cstxt 1 10    # seed, seconds
```

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| demo | 15 talks / 5 halls / 6 timeslots / 12 speakers | **0hard/-57990soft** | **0hard/-57990soft** |
| days2 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-285210soft** | 0hard/-482775soft |
| days2-2 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-329160soft** | 0hard/-515445soft |
| days2-3 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-312555soft** | 0hard/-543930soft |
| days2-4 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-320025soft** | 0hard/-556155soft |
| days2-5 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-277005soft** | 0hard/-494445soft |
| days2-6 | 30 talks / 5 halls / 12 timeslots / 24 speakers | **0hard/-260085soft** | 0hard/-477660soft |
| days3 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-2104545soft** | — (no solution in time) |
| days3-2 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-1949430soft** | — (no solution in time) |
| days3-3 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-1949310soft** | — (no solution in time) |
| days3-4 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-2079810soft** | — (no solution in time) |
| days3-5 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-1962435soft** | — (no solution in time) |
| days3-6 | 70 talks / 8 halls / 18 timeslots / 56 speakers | **0hard/-1848720soft** | — (no solution in time) |
| days4 | 118 talks / 10 halls / 24 timeslots / 94 speakers | **0hard/-5385765soft** | — (no solution in time) |
| days4-2 | 118 talks / 10 halls / 24 timeslots / 94 speakers | **0hard/-5579445soft** | — (no solution in time) |
| days4-3 | 118 talks / 10 halls / 24 timeslots / 94 speakers | **0hard/-5247585soft** | — (no solution in time) |
| days4-4 | 118 talks / 10 halls / 24 timeslots / 94 speakers | **0hard/-5456385soft** | — (no solution in time) |
| days5 | 190 talks / 13 halls / 30 timeslots / 152 speakers | **0hard/-14972475soft** | — (no solution in time) |
| days5-2 | 190 talks / 13 halls / 30 timeslots / 152 speakers | **0hard/-14719560soft** | — (no solution in time) |
| days5-3 | 190 talks / 13 halls / 30 timeslots / 152 speakers | **0hard/-14369280soft** | — (no solution in time) |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
