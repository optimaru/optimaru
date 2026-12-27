# Sports league scheduling benchmark

The [`sports-league-scheduling`](../../docs/use-cases/sports-league-scheduling) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `sports_league_scheduling_cpsat`). The CP-SAT model implements the
same constraints under the same names and units, so both answers are
rescored by the use case's own evaluator; external-solver's parity tests
(`tests/sports_league_scheduling/test_solve.py`) keep the two cost definitions identical.

```sh
cd benchmarks/sports-league-scheduling/cpsat
OPTIMARU_USE_CASES=sports_league_scheduling uv sync   # also builds this checkout's optimaru (sports_league_scheduling only)
uv run pytest -q                       # benchmark harness tests
uv run sports-league-scheduling-compare --seconds 10 --workers 8   # engine vs CP-SAT (--markdown, --json)
```

CP-SAT formulation notes: [`cpsat/README.md`](cpsat/README.md).

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

The engine searches in stages of growing late acceptance history, and which stage a
30 s solve reaches depends on the clock, so a busier machine can end it earlier. On
2026-11-24 `teams6` and `teams6-4` gave -45462 and -46846 in the published run and -44693
and -42239 in two later runs with fewer jobs beside them; the run below gave -44879 and
-42830, as the one before it did. Against that run, 11 rows of this table moved for the
better, 6 for the worse and 3 repeated ([how far the numbers repeat](../README.md#publishing-results)).

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| teams6 | 6 teams / 12 rounds / 30 matches | 0hard/-44879soft | **0hard/-44097soft** |
| teams6-2 | 6 teams / 12 rounds / 30 matches | **0hard/-32618soft** | 0hard/-33087soft |
| teams6-3 | 6 teams / 12 rounds / 30 matches | 0hard/-31032soft | **0hard/-30783soft** |
| teams6-4 | 6 teams / 12 rounds / 30 matches | 0hard/-42830soft | **0hard/-42537soft** |
| teams8 | 8 teams / 17 rounds / 56 matches | **0hard/-60878soft** | 0hard/-64064soft |
| teams8-2 | 8 teams / 17 rounds / 56 matches | **0hard/-60125soft** | 0hard/-60376soft |
| teams8-3 | 8 teams / 17 rounds / 56 matches | **0hard/-59203soft** | 0hard/-66477soft |
| teams8-4 | 8 teams / 17 rounds / 56 matches | **0hard/-65225soft** | 0hard/-71714soft |
| teams10 | 10 teams / 22 rounds / 90 matches | **0hard/-96048soft** | 0hard/-112466soft |
| teams10-2 | 10 teams / 22 rounds / 90 matches | **0hard/-74833soft** | 0hard/-84546soft |
| teams10-3 | 10 teams / 22 rounds / 90 matches | **0hard/-85848soft** | 0hard/-94303soft |
| teams10-4 | 10 teams / 22 rounds / 90 matches | **0hard/-89923soft** | 0hard/-98357soft |
| teams12 | 12 teams / 27 rounds / 132 matches | **0hard/-139471soft** | 0hard/-211359soft |
| teams12-2 | 12 teams / 27 rounds / 132 matches | **0hard/-110667soft** | 0hard/-183866soft |
| teams12-3 | 12 teams / 27 rounds / 132 matches | **0hard/-124360soft** | -1hard/-180012soft |
| teams12-4 | 12 teams / 27 rounds / 132 matches | **0hard/-148107soft** | 0hard/-193245soft |
| demo | 14 teams / 32 rounds / 182 matches | **0hard/-92091soft** | -12hard/-217492soft |
| teams18 | 18 teams / 42 rounds / 306 matches | **0hard/-264957soft** | -211hard/-377091soft |
| teams18-2 | 18 teams / 42 rounds / 306 matches | **0hard/-228745soft** | -205hard/-313981soft |
| teams18-3 | 18 teams / 42 rounds / 306 matches | **0hard/-256554soft** | -180hard/-366871soft |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
