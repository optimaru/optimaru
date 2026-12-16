# Max cut benchmark

The [`max-cut`](../../docs/use-cases/max-cut) use case against **OR-Tools CP-SAT**
([`cpsat/`](cpsat), package `max_cut_cpsat`). The CP-SAT model implements the
same constraints under the same names and units — one external-solver
`ConstraintPlugin` per constraint ([`external_solver.max_cut.constraints`](https://github.com/optimaru/external-solver/blob/v0.3.1/src/external_solver/max_cut/constraints.py)), each a
subclass of the domain spec with its defaults read from
`max_cut.constraint_info()` — so both answers are rescored by the use case's
own evaluator. The model has one bool per vertex (its side) and one per edge
(crossed); every term is an exact function of the sides (equalities, not
one-sided bounds), and the first vertex is put on side 0 when nothing is fixed
(every constraint is symmetric under swapping the sides; `symmetry_breaking=False`
turns it off). External-solver's `tests/max_cut/test_constraint_parity.py` pins every partition of
small instances (and 60 seeded random instances) and checks that each
constraint's CP-SAT term equals the engine's `constraint_costs()` total (the sum
of its per-side costs; 0 exactly when the engine reports no violation, `-cut` for
the `cut_weight_cost` reward), and that the CP-SAT optimum equals the brute-force
optimum of the engine's score, per constraint and for the default set.
Exponents other than 1 and fractional weights are not supported on CP-SAT (they
raise `ValueError`); `level="soft"` / `level="hard"` moves a term to the soft / hard
level in both solvers, `level="medium"` is refused by both (`this use case has no medium
level`), and `cut_weight_cost` with `level="hard"` is refused as in the engine.

A constraint may be picked several times (as specs or as
`{"name", "weight", "level", "offset", "clip"}` mappings); each pick builds its own terms with
its own knobs, its level included. The four unit constraints add one term per side (side 0
and side 1, a side of raw 0 included) and the imbalance and the cut one term for their
total, so an integral `offset` shapes each side (or the total) exactly as the engine does
in both `clip` modes; a fractional offset is refused (`offset must be an integer for
CP-SAT`). `clip=False` with an offset on a hard pick is refused with the engine's message
when the objective is built.

```sh
cd benchmarks/max-cut/cpsat
OPTIMARU_USE_CASES=max_cut uv sync   # also builds this checkout's optimaru (max_cut only)
uv run pytest -q                       # comparison smoke tests (model tests: external-solver)
uv run max-cut-compare --seconds 10 --workers 8   # engine vs CP-SAT table (--markdown, --json)
```

The engine runs single-threaded. CP-SAT gets `--workers` search workers;
its budget starts once its model is built, and the time the runner reports
for it includes building the model.

<!-- results:start -->
## Results

Every cell is the score of that solver's final solution under the use case's own rules, re-scored by the comparison's evaluator. Higher is better; ties are all bold.

| Instance | Size | optimaru engine | OR-Tools CP-SAT |
| --- | --- | --- | --- |
| g30 | 30 vertices / 125 edges | **0hard/479soft** | **0hard/479soft** |
| g30-2 | 30 vertices / 124 edges | **0hard/486soft** | **0hard/486soft** |
| g30-3 | 30 vertices / 142 edges | **0hard/572soft** | **0hard/572soft** |
| g50 | 50 vertices / 257 edges | **0hard/1060soft** | **0hard/1060soft** |
| g50-2 | 50 vertices / 244 edges | **0hard/1012soft** | **0hard/1012soft** |
| g50-3 | 50 vertices / 236 edges | **0hard/987soft** | **0hard/987soft** |
| g80 | 80 vertices / 313 edges | **0hard/1327soft** | **0hard/1327soft** |
| g80-2 | 80 vertices / 322 edges | **0hard/1316soft** | **0hard/1316soft** |
| g80-3 | 80 vertices / 307 edges | **0hard/1291soft** | **0hard/1291soft** |
| g120 | 120 vertices / 567 edges | **0hard/2343soft** | 0hard/2341soft |
| g120-2 | 120 vertices / 563 edges | **0hard/2351soft** | **0hard/2351soft** |
| g120-3 | 120 vertices / 536 edges | **0hard/2268soft** | 0hard/2242soft |
| g200 | 200 vertices / 1067 edges | **0hard/4412soft** | 0hard/4353soft |
| g200-2 | 200 vertices / 977 edges | **0hard/3985soft** | 0hard/3920soft |
| g200-3 | 200 vertices / 988 edges | **0hard/4127soft** | **0hard/4127soft** |
| g400 | 400 vertices / 2392 edges | **0hard/9686soft** | 0hard/9421soft |
| g400-2 | 400 vertices / 2359 edges | **0hard/9558soft** | 0hard/9356soft |
| g800 | 800 vertices / 4691 edges | **0hard/19128soft** | 0hard/18560soft |
| g800-2 | 800 vertices / 4863 edges | **0hard/19749soft** | 0hard/19099soft |
| g1600 | 1600 vertices / 9516 edges | **0hard/38980soft** | 0hard/37297soft |

Measured 2026-12-17 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. The engine runs single-threaded; CP-SAT uses 8 workers and its budget starts once its model is built. Single runs — treat small differences as noise. How the runs were made: [benchmarks/README.md](../README.md#publishing-results).
<!-- results:end -->
