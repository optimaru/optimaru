# Task assigning benchmark

The [`task-assigning`](../../docs/use-cases/task-assigning) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `task_assigning_cpsat`). The CP-SAT model implements the
same constraints under the same names and units, so both answers are
rescored by the use case's own evaluator; external-solver's parity tests
(`tests/task_assigning/test_solve.py`) keep the two cost definitions identical.

```sh
cd benchmarks/task-assigning/cpsat
OPTIMARU_USE_CASES=task_assigning uv sync   # also builds this checkout's optimaru (task_assigning only)
uv run pytest -q                       # benchmark harness tests
uv run task-assigning-compare --seconds 10 --workers 8   # engine vs CP-SAT (--markdown, --json)
```

CP-SAT formulation notes: [`cpsat/README.md`](cpsat/README.md).

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

On every instance but the five of the smallest size (12 tasks), the CP-SAT
model of this use case is solved one score level at a time, hard first, within
the one budget
([how a CP-SAT run is timed](../README.md#how-a-cp-sat-run-is-timed)).

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| small | 12 tasks / 4 employees / 3 customers | **0hard/0medium/-5871880005292soft** | **0hard/0medium/-5871880005292soft** |
| small-2 | 12 tasks / 4 employees / 3 customers | **0hard/0medium/-4517290004625soft** | **0hard/0medium/-4517290004625soft** |
| small-3 | 12 tasks / 4 employees / 3 customers | **0hard/0medium/-11728890006790soft** | **0hard/0medium/-11728890006790soft** |
| small-4 | 12 tasks / 4 employees / 3 customers | **0hard/0medium/-8217280004479soft** | **0hard/0medium/-8217280004479soft** |
| small-5 | 12 tasks / 4 employees / 3 customers | **0hard/0medium/-27957920010104soft** | **0hard/0medium/-27957920010104soft** |
| demo | 28 tasks / 8 employees / 4 customers | **0hard/0medium/-10179610011509soft** | 0hard/0medium/-10194970012187soft |
| medium | 60 tasks / 12 employees / 6 customers | **0hard/0medium/-31575010024217soft** | 0hard/0medium/-32903280024122soft |
| medium-2 | 60 tasks / 12 employees / 6 customers | **0hard/0medium/-76601570038110soft** | **0hard/0medium/-76601570038110soft** |
| medium-3 | 60 tasks / 12 employees / 6 customers | **0hard/0medium/-37468660036037soft** | 0hard/0medium/-37468660036093soft |
| medium-4 | 60 tasks / 12 employees / 6 customers | **0hard/0medium/-16867500023600soft** | 0hard/0medium/-16871140023626soft |
| medium-5 | 60 tasks / 12 employees / 6 customers | **0hard/0medium/-70130690036292soft** | 0hard/0medium/-70256970036365soft |
| large | 120 tasks / 20 employees / 8 customers | **0hard/0medium/-118983530094906soft** | 0hard/0medium/-119684250098619soft |
| large-2 | 120 tasks / 20 employees / 8 customers | **0hard/0medium/-55322890057542soft** | 0hard/0medium/-57271640052593soft |
| large-3 | 120 tasks / 20 employees / 8 customers | **0hard/0medium/-80991870063432soft** | 0hard/0medium/-84479590066094soft |
| large-4 | 120 tasks / 20 employees / 8 customers | **0hard/0medium/-235128250100716soft** | 0hard/0medium/-235707220101541soft |
| large-5 | 120 tasks / 20 employees / 8 customers | **0hard/0medium/-179005790087256soft** | 0hard/0medium/-182012330089453soft |
| xlarge | 240 tasks / 32 employees / 12 customers | **0hard/0medium/-163071000160092soft** | 0hard/0medium/-180871770175388soft |
| xlarge-2 | 240 tasks / 32 employees / 12 customers | **0hard/0medium/-76522760112095soft** | 0hard/0medium/-104368600145140soft |
| xlarge-3 | 240 tasks / 32 employees / 12 customers | **0hard/0medium/-154932770179022soft** | 0hard/0medium/-192687370203624soft |
| xlarge-4 | 240 tasks / 32 employees / 12 customers | **0hard/0medium/-173815760184874soft** | 0hard/0medium/-204096580178787soft |

Measured 2026-12-17 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
