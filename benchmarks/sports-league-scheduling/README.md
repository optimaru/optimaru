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
| teams6 | 6 teams / 12 rounds / 30 matches | 0hard/-44879soft | **0hard/-43819soft** |
| teams6-2 | 6 teams / 12 rounds / 30 matches | **0hard/-33135soft** | 0hard/-33233soft |
| teams6-3 | 6 teams / 12 rounds / 30 matches | **0hard/-29134soft** | 0hard/-29680soft |
| teams6-4 | 6 teams / 12 rounds / 30 matches | 0hard/-42830soft | **0hard/-41896soft** |
| teams8 | 8 teams / 17 rounds / 56 matches | **0hard/-59517soft** | 0hard/-63546soft |
| teams8-2 | 8 teams / 17 rounds / 56 matches | 0hard/-58785soft | **0hard/-54943soft** |
| teams8-3 | 8 teams / 17 rounds / 56 matches | **0hard/-62262soft** | 0hard/-63296soft |
| teams8-4 | 8 teams / 17 rounds / 56 matches | **0hard/-67081soft** | 0hard/-72296soft |
| teams10 | 10 teams / 22 rounds / 90 matches | **0hard/-92004soft** | 0hard/-107245soft |
| teams10-2 | 10 teams / 22 rounds / 90 matches | **0hard/-87501soft** | 0hard/-93193soft |
| teams10-3 | 10 teams / 22 rounds / 90 matches | **0hard/-92410soft** | 0hard/-107183soft |
| teams10-4 | 10 teams / 22 rounds / 90 matches | **0hard/-97348soft** | 0hard/-107414soft |
| teams12 | 12 teams / 27 rounds / 132 matches | **0hard/-142274soft** | 0hard/-196777soft |
| teams12-2 | 12 teams / 27 rounds / 132 matches | **0hard/-111117soft** | 0hard/-186444soft |
| teams12-3 | 12 teams / 27 rounds / 132 matches | **0hard/-124424soft** | 0hard/-168619soft |
| teams12-4 | 12 teams / 27 rounds / 132 matches | **0hard/-148107soft** | 0hard/-189675soft |
| demo | 14 teams / 32 rounds / 182 matches | **0hard/-100377soft** | -15hard/-194906soft |
| teams18 | 18 teams / 42 rounds / 306 matches | **0hard/-266455soft** | -208hard/-401092soft |
| teams18-2 | 18 teams / 42 rounds / 306 matches | **0hard/-225704soft** | -190hard/-311290soft |
| teams18-3 | 18 teams / 42 rounds / 306 matches | **0hard/-247139soft** | 0hard/-510943soft |

Measured 2026-12-17 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
