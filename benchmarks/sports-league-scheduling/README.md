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
and -42239 in two later runs with fewer jobs beside them; the run below gave -43787 and
-40756. Every row of this table moved against the one before it, 11 for the better and 9
for the worse ([how far the numbers repeat](../README.md#publishing-results)).

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| teams6 | 6 teams / 12 rounds / 30 matches | 0hard/-43787soft | **0hard/-42264soft** |
| teams6-2 | 6 teams / 12 rounds / 30 matches | **0hard/-31804soft** | 0hard/-32116soft |
| teams6-3 | 6 teams / 12 rounds / 30 matches | **0hard/-30501soft** | 0hard/-30933soft |
| teams6-4 | 6 teams / 12 rounds / 30 matches | **0hard/-40756soft** | 0hard/-43146soft |
| teams8 | 8 teams / 17 rounds / 56 matches | **0hard/-61952soft** | 0hard/-67879soft |
| teams8-2 | 8 teams / 17 rounds / 56 matches | **0hard/-62261soft** | 0hard/-66764soft |
| teams8-3 | 8 teams / 17 rounds / 56 matches | **0hard/-61294soft** | 0hard/-67716soft |
| teams8-4 | 8 teams / 17 rounds / 56 matches | **0hard/-65083soft** | 0hard/-73769soft |
| teams10 | 10 teams / 22 rounds / 90 matches | **0hard/-97682soft** | 0hard/-104294soft |
| teams10-2 | 10 teams / 22 rounds / 90 matches | **0hard/-73997soft** | 0hard/-91902soft |
| teams10-3 | 10 teams / 22 rounds / 90 matches | **0hard/-93502soft** | 0hard/-110128soft |
| teams10-4 | 10 teams / 22 rounds / 90 matches | **0hard/-94651soft** | 0hard/-103909soft |
| teams12 | 12 teams / 27 rounds / 132 matches | **0hard/-139609soft** | 0hard/-209571soft |
| teams12-2 | 12 teams / 27 rounds / 132 matches | **0hard/-106717soft** | -1hard/-193128soft |
| teams12-3 | 12 teams / 27 rounds / 132 matches | **0hard/-118875soft** | 0hard/-166651soft |
| teams12-4 | 12 teams / 27 rounds / 132 matches | **0hard/-140917soft** | 0hard/-184250soft |
| demo | 14 teams / 32 rounds / 182 matches | **0hard/-97801soft** | -11hard/-209906soft |
| teams18 | 18 teams / 42 rounds / 306 matches | **0hard/-257485soft** | -208hard/-401092soft |
| teams18-2 | 18 teams / 42 rounds / 306 matches | **0hard/-235382soft** | -190hard/-311290soft |
| teams18-3 | 18 teams / 42 rounds / 306 matches | **0hard/-258674soft** | 0hard/-510943soft |

Measured 2026-11-30 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
