# Knapsack benchmark

The [`knapsack`](../../docs/use-cases/knapsack) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `knapsack_cpsat`). The CP-SAT model implements the
same constraints under the same names and units — one external-solver
`ConstraintPlugin` per constraint ([`external_solver.knapsack.constraints`](https://github.com/optimaru/external-solver/blob/v0.3.1/src/external_solver/knapsack/constraints.py)), each a
subclass of the domain spec with its defaults read from
`knapsack.constraint_info()` — so both answers are rescored by the use case's
own evaluator. External-solver's `tests/knapsack/test_constraint_parity.py` pins every selection of
small instances (and 200 random ones of a 10-item instance) and checks that each
constraint's CP-SAT term equals the engine's `constraint_costs()` total (0 exactly
when the engine reports no violation), and that the CP-SAT optimum equals the
brute-force optimum of the engine's score, per constraint and for the default
set. Exponents other than 1 and fractional weights are not supported on CP-SAT
(they raise `ValueError`); `level="soft"` moves a hard term to soft in both solvers,
`level="medium"` is refused by both (`this use case has no medium level`), and
`selected_value_cost` with `level="hard"` is refused as in the engine.

A constraint may be picked several times (as specs or as
`{"name", "weight", "level", "offset", "clip"}` mappings); each pick builds its own term with
its own knobs, its level included. Every knapsack constraint is global and adds its single
total as one term, so an integral `offset` shapes that total exactly as the engine does in
both `clip` modes; a fractional offset is refused (`offset must be an integer for CP-SAT`).
`clip=False` with an offset on a hard pick is refused with the engine's message when the
objective is built.

```sh
cd benchmarks/knapsack/cpsat
OPTIMARU_USE_CASES=knapsack uv sync   # also builds this checkout's optimaru (knapsack only)
uv run pytest -q                       # comparison smoke tests (model tests: external-solver)
uv run knapsack-compare --seconds 10 --workers 8   # engine vs CP-SAT table (--markdown, --json)
```

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| n50 | 50 items | **0hard/1569soft** | **0hard/1569soft** |
| n50-2 | 50 items | **0hard/1595soft** | **0hard/1595soft** |
| n50-3 | 50 items | **0hard/1790soft** | **0hard/1790soft** |
| n100 | 100 items | **0hard/3714soft** | **0hard/3714soft** |
| n100-2 | 100 items | **0hard/3261soft** | **0hard/3261soft** |
| n100-3 | 100 items | **0hard/3213soft** | **0hard/3213soft** |
| n200 | 200 items | **0hard/6899soft** | **0hard/6899soft** |
| n200-2 | 200 items | **0hard/6592soft** | **0hard/6592soft** |
| n200-3 | 200 items | **0hard/6890soft** | **0hard/6890soft** |
| n500 | 500 items | **0hard/17472soft** | **0hard/17472soft** |
| n500-2 | 500 items | **0hard/17356soft** | **0hard/17356soft** |
| n500-3 | 500 items | **0hard/16563soft** | **0hard/16563soft** |
| n1000 | 1000 items | **0hard/34336soft** | **0hard/34336soft** |
| n1000-2 | 1000 items | **0hard/33706soft** | **0hard/33706soft** |
| n1000-3 | 1000 items | **0hard/34532soft** | **0hard/34532soft** |
| n2000 | 2000 items | **0hard/68262soft** | **0hard/68262soft** |
| n2000-2 | 2000 items | **0hard/68888soft** | **0hard/68888soft** |
| n2000-3 | 2000 items | **0hard/67138soft** | **0hard/67138soft** |
| n5000 | 5000 items | **0hard/170341soft** | **0hard/170341soft** |
| n5000-2 | 5000 items | **0hard/168536soft** | **0hard/168536soft** |

Measured 2026-12-17 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
