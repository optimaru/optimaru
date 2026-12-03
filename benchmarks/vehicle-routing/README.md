# Vehicle routing benchmark (CVRP and VRPTW)

The [`vehicle-routing`](../../docs/use-cases/vehicle-routing) use case against a
widely used open-source solver on the classic capacitated VRP and on the VRP
with time windows:

| Backend | Solver | Setup |
| --- | --- | --- |
| `engine` | optimaru, `optimaru.vehicle_routing` | default configuration, 1 worker |
| `ortools` | [Google OR-Tools](https://developers.google.com/optimization/routing) Routing solver (`pywrapcp`) | PATH_CHEAPEST_ARC + guided local search, the library's recommended VRP setup; on VRPTW a time dimension carries the windows, as in the library's VRPTW example |

OR-Tools lives here only; it is not part of the use case.

## Protocol (CVRP)

- **Instances**: [CVRPLIB Set X](https://galgos.inf.puc-rio.br/cvrplib/index.php/en/instances/1)
  (Uchoa et al. 2017, 100 instances, 100–1000 customers) with the current
  best-known solutions (BKS), read from the official catalog or its
  [GitHub mirror](https://github.com/PyVRP/Instances), and Augerat's Set A
  (27 instances, 31–79 customers, each file carrying its optimum), downloaded
  from CVRPLIB one file at a time, each SHA-256 pinned.
- **Same inputs**: every backend gets the same fleet, the vehicle capacity,
  and the same rounded integer distance matrix (CVRPLIB's EUC_2D rule). Routes
  are round trips from the depot.
- **Fleet**: Set A fixes the number of routes, so its fleet is the `-kN` of
  the instance name. Set X leaves it open: `-kN` there is the fewest vehicles
  that can carry the demand, and the best-known solutions of 22 of the 100
  instances use more routes than that (the mirror's solution files on
  2026-11-10). On Set X every backend therefore gets
  a fleet that cannot bind — 30% above the capacity lower bound
  (total demand / capacity), plus three (`instance.free_fleet`) — and may leave
  vehicles unused. With the fleet held at `-kN` the BKS of those 22 instances
  is out of reach for any solver.
- **Same budget**: wall-clock seconds per run (`--seconds`), same seed,
  single-threaded.
- **Independent rescoring**: the harness rebuilds each plan's distance from
  the matrix, checks capacity and that no customer appears twice, and refuses
  a backend whose own reported distance disagrees.
- **Gap** = (distance − BKS) / BKS, counted only for complete runs (every
  customer served, no route over capacity). An incomplete run is reported as
  `n unassigned` (OR-Tools may drop a customer at a penalty when it cannot
  fit it in time) or `infeasible` (a route ends over capacity).

## Protocol (VRPTW)

- **Instances**: the two instance families the VRPTW literature compares on.
  Solomon (1987, *Operations Research* 35(2)): 56 instances of 100 customers
  in six classes, clustered (C), random (R) and mixed (RC) customers, each
  with a short horizon and small vehicles (C1, R1, RC1) and with a long
  horizon and large vehicles (C2, R2, RC2). Gehring and Homberger (1999)
  extended the same six classes to 200, 400, 600, 800 and 1000 customers, ten
  instances per class and size (300 instances).
- **Scoring: the DIMACS convention**, which the 12th DIMACS Implementation
  Challenge (2021, VRPTW track) set and under which CVRPLIB lists its
  best-known solutions: the objective is total distance alone, and every
  distance, which is also the travel time, is the Euclidean distance truncated
  to one decimal. The harness keeps distances and times in tenths, so they are
  integers. The older convention of the SINTEF tables, the fewest vehicles
  first and then distance on unrounded distances, ranks other solutions first
  and is not what these gaps measure.
- **Files and best-known solutions**: read from the
  [PyVRP/Instances](https://github.com/PyVRP/Instances) GitHub repository,
  which carries all 356 instances in VRPLIB form with the CVRPLIB best-known
  solution of each, and downloaded at one pinned commit
  (`vrptw.MIRROR_COMMIT`), so an instance and its reference cannot change
  under a run. Every one of the 356 best-known solutions, rescored by the
  harness, came to its listed cost and met every window and capacity (checked
  on 2026-11-19; `VRPTW_BKS_CHECK=1 uv run pytest tests/test_vrptw.py -k every_best_known`
  downloads them all and checks it again).
- **Same inputs**: every backend gets the fleet of the file (25 vehicles on
  Solomon, 50 to 250 on Gehring & Homberger; a plan may leave vehicles
  unused), the capacity, the same integer distance matrix and the windows. A
  route leaves the depot when it opens, may wait at a customer it reaches
  early, must start each service by the end of its window and be back at the
  depot by its closing time. The engine's `max_end_time` bounds arrival plus
  service rather than the start of service, so the harness passes the end of
  each window plus the service time, which is the same condition. The engine
  counts lateness in whole minutes, rounded up, of the harness's time unit
  (a tenth): any lateness costs a hard point, so feasibility is exact, but
  being 0.1 or 6.0 late costs the same, a coarser signal toward feasibility
  than OR-Tools' exact time bounds.
- **Same budget, rescoring, gap**: as for CVRP. The rescoring also replays the
  schedule of every route, and a run that misses a window is reported as
  `infeasible`, with no gap.

## Running

Requires [uv](https://docs.astral.sh/uv/).

```sh
cd benchmarks/vehicle-routing
uv sync                                      # builds the engine's pybind extension

# one Augerat instance, all backends
uv run python -m vrp_benchmark --instance A-n32-k5 --seconds 10

# all 27 Set A instances
uv run python -m vrp_benchmark --series a --seconds 30 --out bench/set-a.json

# Set X, one median instance per size bucket
uv run python -m vrp_benchmark --series x --limit-per-bucket 1 --seconds 60 \
  --catalog-source mirror --out bench/set-x.json --summary-markdown bench/set-x.md

# all 100 Set X instances, a subset of backends
uv run python -m vrp_benchmark --series x --seconds 30 --backend engine,ortools

# chosen instances of a series
uv run python -m vrp_benchmark --series x --only X-n101-k25 --only X-n153-k22 --seconds 30

# VRPTW: all 56 Solomon instances, four runs side by side (as published)
uv run python -m vrp_benchmark --series solomon --seconds 30 --jobs 4 --out bench/vrptw-solomon.json

# Gehring & Homberger: one instance per class and size (30), or all 300
uv run python -m vrp_benchmark --series homberger --limit-per-bucket 1 --seconds 30 --jobs 4
uv run python -m vrp_benchmark --series homberger --seconds 30 --jobs 4 --out bench/vrptw-homberger.json
```

`--jobs N` runs N single-threaded runs at a time in separate processes. Keep
it below the number of cores, since a run that waits for a core loses search
time; the JSON records it (`protocol.jobs`). The runs of both backends share one queue, so
the engine's and OR-Tools' runs are interleaved and meet the same load.

### Time budgets

The tables at the end of this file (`budgets` block) measure the engine alone against the
best-known solutions at several budgets: Set X at 10, 60 and 300 s, Solomon and Gehring &
Homberger at 10 and 60 s, one run per instance and budget with seed 0, four runs side by side.
Ten Set X instances (two per size bucket, `--limit-per-bucket 2`) are also run with seeds 1 and 2,
the two seeds at once with two runs each, to show how far one run moves with its seed. The publisher reads
the files from `budgets/` (see [benchmarks/README.md](../README.md#gap-to-the-best-known-by-time-budget)):

```sh
for s in 10 60 300; do
  uv run python -m vrp_benchmark --series x --backend engine --seconds $s --jobs 4 \
    --catalog-source mirror --out budgets/vrp-x.${s}s.json
done
for s in 10 60 300; do  # the two seeds at once, two runs each
  for seed in 1 2; do
    uv run python -m vrp_benchmark --series x --limit-per-bucket 2 --backend engine --seconds $s \
      --seed $seed --jobs 2 --catalog-source mirror --out budgets/vrp-x.${s}s.seed$seed.json &
  done
  wait
done
for s in 10 60; do
  for series in solomon homberger; do
    uv run python -m vrp_benchmark --series $series --backend engine --seconds $s --jobs 4 \
      --out budgets/vrptw-$series.${s}s.json
  done
done
```

`uv run pytest` checks the parsers, the rescoring (time windows included) and
that every backend finds the optimum of a tiny CVRP and a tiny VRPTW instance.

The [`vrp-public-bench`](../../.github/workflows/vrp-public-bench.yml)
workflow, run by hand (Actions > vrp-public-bench > Run workflow, 15 to 20
minutes), runs the one-per-bucket sample at 60 s by default. It
posts the Markdown table as the job summary and keeps the JSON as an
artifact. It is a report, not a quality gate — gaps move with the runner —
except that an incomplete engine plan fails the job (`--fail-on-incomplete`).

## Layout

```
vrp_benchmark/
├── run.py              CLI, series runner, summaries (python -m vrp_benchmark)
├── instance.py         CVRPLIB parser, Augerat Set A download, rescore()
├── cvrplib.py          Set X catalog + BKS download and cache
├── vrptw.py            Solomon and Gehring & Homberger: VRPLIB parser, DIMACS distances, download
└── solvers/
    ├── engine.py           optimaru via optimaru.vehicle_routing
    └── ortools_routing.py  OR-Tools Routing solver
tests/
```

<!-- results:start -->
## Results

Gap to the best-known solution; every route is re-verified by the harness. Lower is better; the best complete run is bold (a run that leaves a customer out has no gap). A mean gap counts the complete runs only (complete runs / runs).

### CVRPLIB Set X

| Customers | Instances | engine | ortools |
|---|---:|---:|---:|
| 100-200 | 22 | 1.04% (22/22) | 4.07% (22/22) |
| 200-400 | 36 | 1.35% (36/36) | 6.86% (36/36) |
| 400-600 | 19 | 1.46% (19/19) | 7.00% (19/19) |
| 600-800 | 12 | 2.10% (12/12) | 7.90% (12/12) |
| 800-1000 | 11 | 1.87% (11/11) | 5.46% (11/11) |
| all | 100 | 1.45% (100/100) | 6.24% (100/100) |

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| X-n101-k25 | 100 | 27,591 | **1.04%** | 4.80% |
| X-n106-k14 | 105 | 26,362 | **0.89%** | 2.39% |
| X-n110-k13 | 109 | 14,971 | **0.48%** | 2.30% |
| X-n115-k10 | 114 | 12,747 | **0.07%** | 0.09% |
| X-n120-k6 | 119 | 13,332 | **2.93%** | 3.48% |
| X-n125-k30 | 124 | 55,539 | **0.97%** | 3.19% |
| X-n129-k18 | 128 | 28,940 | **0.26%** | 4.24% |
| X-n134-k13 | 133 | 10,916 | **0.85%** | 4.24% |
| X-n139-k10 | 138 | 13,590 | **0.16%** | 3.08% |
| X-n143-k7 | 142 | 15,700 | **1.08%** | 3.38% |
| X-n148-k46 | 147 | 43,448 | **0.00%** | 4.22% |
| X-n153-k22 | 152 | 21,220 | **0.69%** | 3.92% |
| X-n157-k13 | 156 | 16,876 | **0.30%** | 2.92% |
| X-n162-k11 | 161 | 14,138 | **1.53%** | 3.16% |
| X-n167-k10 | 166 | 20,557 | **2.79%** | 8.32% |
| X-n172-k51 | 171 | 45,607 | **0.74%** | 6.01% |
| X-n176-k26 | 175 | 47,812 | **2.19%** | 4.89% |
| X-n181-k23 | 180 | 25,569 | **0.09%** | 2.45% |
| X-n186-k15 | 185 | 24,145 | **1.65%** | 7.61% |
| X-n190-k8 | 189 | 16,980 | **1.64%** | 4.89% |
| X-n195-k51 | 194 | 44,225 | **0.54%** | 6.84% |
| X-n200-k36 | 199 | 58,578 | **1.93%** | 3.08% |
| X-n204-k19 | 203 | 19,565 | **0.68%** | 7.73% |
| X-n209-k16 | 208 | 30,656 | **1.35%** | 5.91% |
| X-n214-k11 | 213 | 10,856 | **1.68%** | 10.84% |
| X-n219-k73 | 218 | 117,595 | **0.01%** | 0.69% |
| X-n223-k34 | 222 | 40,437 | **0.99%** | 7.74% |
| X-n228-k23 | 227 | 25,742 | **0.52%** | 4.16% |
| X-n233-k16 | 232 | 19,230 | **1.73%** | 6.86% |
| X-n237-k14 | 236 | 27,042 | **0.90%** | 6.03% |
| X-n242-k48 | 241 | 82,751 | **0.58%** | 4.62% |
| X-n247-k50 | 246 | 37,274 | **2.51%** | 5.24% |
| X-n251-k28 | 250 | 38,684 | **0.95%** | 4.52% |
| X-n256-k16 | 255 | 18,839 | **1.82%** | 7.40% |
| X-n261-k13 | 260 | 26,558 | **2.36%** | 7.81% |
| X-n266-k58 | 265 | 75,478 | **1.12%** | 4.51% |
| X-n270-k35 | 269 | 35,291 | **0.53%** | 4.68% |
| X-n275-k28 | 274 | 21,245 | **0.21%** | 4.73% |
| X-n280-k17 | 279 | 33,503 | **1.70%** | 11.25% |
| X-n284-k15 | 283 | 20,226 | **1.98%** | 7.96% |
| X-n289-k60 | 288 | 95,151 | **0.86%** | 5.25% |
| X-n294-k50 | 293 | 47,161 | **0.79%** | 7.85% |
| X-n298-k31 | 297 | 34,231 | **2.83%** | 11.49% |
| X-n303-k21 | 302 | 21,736 | **1.07%** | 8.25% |
| X-n308-k13 | 307 | 25,859 | **3.19%** | 15.27% |
| X-n313-k71 | 312 | 94,043 | **0.87%** | 9.31% |
| X-n317-k53 | 316 | 78,355 | **0.33%** | 1.07% |
| X-n322-k28 | 321 | 29,834 | **0.75%** | 7.40% |
| X-n327-k20 | 326 | 27,532 | **2.34%** | 7.46% |
| X-n331-k15 | 330 | 31,102 | **1.13%** | 6.80% |
| X-n336-k84 | 335 | 139,111 | **0.98%** | 5.10% |
| X-n344-k43 | 343 | 42,050 | **1.13%** | 6.68% |
| X-n351-k40 | 350 | 25,896 | **1.93%** | 11.11% |
| X-n359-k29 | 358 | 51,505 | **1.35%** | 6.85% |
| X-n367-k17 | 366 | 22,814 | **3.50%** | 10.08% |
| X-n376-k94 | 375 | 147,713 | **0.09%** | 0.73% |
| X-n384-k52 | 383 | 65,940 | **1.25%** | 5.80% |
| X-n393-k38 | 392 | 38,260 | **2.62%** | 7.61% |
| X-n401-k29 | 400 | 66,154 | **1.22%** | 3.02% |
| X-n411-k19 | 410 | 19,712 | **2.55%** | 14.42% |
| X-n420-k130 | 419 | 107,798 | **0.55%** | 5.01% |
| X-n429-k61 | 428 | 65,449 | **0.78%** | 5.81% |
| X-n439-k37 | 438 | 36,391 | **1.11%** | 5.64% |
| X-n449-k29 | 448 | 55,233 | **2.98%** | 7.97% |
| X-n459-k26 | 458 | 24,139 | **2.14%** | 14.13% |
| X-n469-k138 | 468 | 221,824 | **1.52%** | 5.29% |
| X-n480-k70 | 479 | 89,449 | **1.20%** | 5.14% |
| X-n491-k59 | 490 | 66,483 | **1.77%** | 9.44% |
| X-n502-k39 | 501 | 69,226 | **0.38%** | 1.45% |
| X-n513-k21 | 512 | 24,201 | **2.18%** | 12.33% |
| X-n524-k153 | 523 | 154,593 | **1.27%** | 1.97% |
| X-n536-k96 | 535 | 94,846 | **1.11%** | 10.89% |
| X-n548-k50 | 547 | 86,700 | **0.86%** | 3.15% |
| X-n561-k42 | 560 | 42,717 | **2.21%** | 12.61% |
| X-n573-k30 | 572 | 50,673 | **1.45%** | 5.35% |
| X-n586-k159 | 585 | 190,316 | **0.93%** | 4.73% |
| X-n599-k92 | 598 | 108,451 | **1.48%** | 4.67% |
| X-n613-k62 | 612 | 59,535 | **2.35%** | 9.32% |
| X-n627-k43 | 626 | 62,164 | **2.53%** | 5.11% |
| X-n641-k35 | 640 | 63,684 | **2.44%** | 6.13% |
| X-n655-k131 | 654 | 106,780 | **0.09%** | 1.16% |
| X-n670-k130 | 669 | 146,332 | **3.05%** | 4.68% |
| X-n685-k75 | 684 | 68,205 | **1.66%** | 16.23% |
| X-n701-k44 | 700 | 81,923 | **1.94%** | 8.94% |
| X-n716-k35 | 715 | 43,373 | **3.87%** | 7.59% |
| X-n733-k159 | 732 | 136,187 | **0.68%** | 7.20% |
| X-n749-k98 | 748 | 77,269 | **1.68%** | 7.80% |
| X-n766-k71 | 765 | 114,417 | **2.65%** | 10.82% |
| X-n783-k48 | 782 | 72,386 | **2.28%** | 9.86% |
| X-n801-k40 | 800 | 73,311 | **1.26%** | 4.15% |
| X-n819-k171 | 818 | 158,121 | **1.43%** | 4.49% |
| X-n837-k142 | 836 | 193,737 | **0.99%** | 4.27% |
| X-n856-k95 | 855 | 88,965 | **0.67%** | 2.98% |
| X-n876-k59 | 875 | 99,299 | **1.77%** | 4.50% |
| X-n895-k37 | 894 | 53,860 | **3.55%** | 8.97% |
| X-n916-k207 | 915 | 329,179 | **1.19%** | 4.30% |
| X-n936-k151 | 935 | 132,715 | **2.07%** | 8.49% |
| X-n957-k87 | 956 | 85,465 | **1.01%** | 4.02% |
| X-n979-k58 | 978 | 118,976 | **3.56%** | 4.20% |
| X-n1001-k43 | 1000 | 72,355 | **3.11%** | 9.74% |

### CVRPLIB Set A (Augerat)

Mean gap over the 27 instances: engine 0.11% (27/27), ortools 0.49% (27/27).

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| A-n32-k5 | 31 | 784 | **0.00%** | **0.00%** |
| A-n33-k5 | 32 | 661 | **0.00%** | **0.00%** |
| A-n33-k6 | 32 | 742 | **0.00%** | **0.00%** |
| A-n34-k5 | 33 | 778 | **0.00%** | **0.00%** |
| A-n36-k5 | 35 | 799 | **0.00%** | **0.00%** |
| A-n37-k5 | 36 | 669 | **0.00%** | **0.00%** |
| A-n37-k6 | 36 | 949 | **0.00%** | **0.00%** |
| A-n38-k5 | 37 | 730 | **0.00%** | **0.00%** |
| A-n39-k5 | 38 | 822 | **0.00%** | 0.36% |
| A-n39-k6 | 38 | 831 | **0.24%** | **0.24%** |
| A-n44-k6 | 43 | 937 | **0.00%** | 0.43% |
| A-n45-k6 | 44 | 944 | **0.00%** | 0.74% |
| A-n45-k7 | 44 | 1,146 | **0.00%** | **0.00%** |
| A-n46-k7 | 45 | 914 | **0.00%** | **0.00%** |
| A-n48-k7 | 47 | 1,073 | **0.00%** | **0.00%** |
| A-n53-k7 | 52 | 1,010 | **0.69%** | **0.69%** |
| A-n54-k7 | 53 | 1,167 | **0.00%** | 0.26% |
| A-n55-k9 | 54 | 1,073 | **0.00%** | 0.09% |
| A-n60-k9 | 59 | 1,354 | **0.00%** | **0.00%** |
| A-n61-k9 | 60 | 1,034 | **0.29%** | 0.68% |
| A-n62-k8 | 61 | 1,288 | **0.00%** | 2.95% |
| A-n63-k9 | 62 | 1,616 | **0.00%** | 1.55% |
| A-n63-k10 | 62 | 1,314 | **0.38%** | 0.53% |
| A-n64-k9 | 63 | 1,401 | **0.71%** | 1.36% |
| A-n65-k9 | 64 | 1,174 | **0.00%** | 0.85% |
| A-n69-k9 | 68 | 1,159 | **0.52%** | 0.95% |
| A-n80-k10 | 79 | 1,763 | **0.00%** | 1.59% |

Measured 2026-11-30 on one Apple M4 Max Mac (16 cores), 30 s per run, seed 0, single-threaded. Single runs — a snapshot, not a statistical study.
<!-- results:end -->

The VRPTW tables below were measured four runs side by side, with one more single-threaded
run beside the Solomon runs and two beside the last 25 minutes of the Gehring & Homberger runs
(the session is described in [benchmarks/README.md](../README.md#publishing-results)); a rerun
on an idle machine at `--jobs 4` can differ.

<!-- vrptw:start -->
## Results: VRPTW

Gap to the CVRPLIB best-known solution under the DIMACS convention (distance alone, every distance truncated to one decimal); every route is re-verified by the harness, time windows included. Lower is better; the best complete run is bold (a run that leaves a customer out or misses a window has no gap). A mean gap counts the complete runs only (complete runs / runs).

### Solomon (100 customers)

| Class | Instances | engine | ortools |
|---|---:|---:|---:|
| C1 | 9 | 0.00% (9/9) | 1.00% (9/9) |
| C2 | 8 | 0.00% (8/8) | 0.32% (8/8) |
| R1 | 12 | 1.03% (12/12) | 2.19% (12/12) |
| R2 | 11 | 0.89% (11/11) | 1.85% (11/11) |
| RC1 | 8 | 2.38% (8/8) | 3.63% (8/8) |
| RC2 | 8 | 1.35% (8/8) | 1.79% (8/8) |
| all | 56 | 0.93% (56/56) | 1.81% (56/56) |

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| C101 | 100 | 827.3 | **0.00%** | **0.00%** |
| C102 | 100 | 827.3 | **0.00%** | **0.00%** |
| C103 | 100 | 826.3 | **0.00%** | **0.00%** |
| C104 | 100 | 822.9 | **0.00%** | 5.92% |
| C105 | 100 | 827.3 | **0.00%** | **0.00%** |
| C106 | 100 | 827.3 | **0.00%** | **0.00%** |
| C107 | 100 | 827.3 | **0.00%** | **0.00%** |
| C108 | 100 | 827.3 | **0.00%** | **0.00%** |
| C109 | 100 | 827.3 | **0.00%** | 3.12% |
| C201 | 100 | 589.1 | **0.00%** | **0.00%** |
| C202 | 100 | 589.1 | **0.00%** | **0.00%** |
| C203 | 100 | 588.7 | **0.00%** | 1.53% |
| C204 | 100 | 588.1 | **0.00%** | 1.00% |
| C205 | 100 | 586.4 | **0.00%** | **0.00%** |
| C206 | 100 | 586.0 | **0.00%** | **0.00%** |
| C207 | 100 | 585.8 | **0.00%** | **0.00%** |
| C208 | 100 | 585.8 | **0.00%** | **0.00%** |
| R101 | 100 | 1,637.7 | **0.00%** | 0.02% |
| R102 | 100 | 1,466.6 | **0.00%** | 0.80% |
| R103 | 100 | 1,208.7 | 0.41% | **0.00%** |
| R104 | 100 | 971.5 | **1.48%** | 3.12% |
| R105 | 100 | 1,355.3 | **0.72%** | 1.09% |
| R106 | 100 | 1,234.6 | 1.91% | **1.45%** |
| R107 | 100 | 1,064.6 | **1.42%** | 2.42% |
| R108 | 100 | 932.1 | **2.62%** | 3.47% |
| R109 | 100 | 1,146.9 | **0.00%** | 3.28% |
| R110 | 100 | 1,068.0 | **0.61%** | 4.30% |
| R111 | 100 | 1,048.7 | **1.16%** | 2.99% |
| R112 | 100 | 948.6 | **2.03%** | 3.31% |
| R201 | 100 | 1,143.2 | 1.13% | **0.44%** |
| R202 | 100 | 1,029.6 | **0.65%** | 1.27% |
| R203 | 100 | 870.8 | **0.29%** | 1.21% |
| R204 | 100 | 731.3 | **0.34%** | 1.50% |
| R205 | 100 | 949.8 | **0.00%** | 1.88% |
| R206 | 100 | 875.9 | **0.64%** | 2.02% |
| R207 | 100 | 794.0 | **0.77%** | 1.99% |
| R208 | 100 | 701.0 | **1.64%** | 4.41% |
| R209 | 100 | 854.8 | **0.11%** | 0.60% |
| R210 | 100 | 900.5 | **1.69%** | 1.75% |
| R211 | 100 | 746.7 | **2.50%** | 3.28% |
| RC101 | 100 | 1,619.8 | **2.05%** | 2.59% |
| RC102 | 100 | 1,457.4 | **1.10%** | 4.23% |
| RC103 | 100 | 1,258.0 | **4.62%** | 5.71% |
| RC104 | 100 | 1,132.3 | **0.04%** | 3.39% |
| RC105 | 100 | 1,513.7 | **2.25%** | 2.71% |
| RC106 | 100 | 1,372.7 | **2.74%** | 3.29% |
| RC107 | 100 | 1,207.8 | 4.36% | **3.97%** |
| RC108 | 100 | 1,114.2 | **1.88%** | 3.14% |
| RC201 | 100 | 1,261.8 | 1.38% | **1.36%** |
| RC202 | 100 | 1,092.3 | **0.37%** | 1.68% |
| RC203 | 100 | 923.7 | 1.50% | **1.40%** |
| RC204 | 100 | 783.5 | 0.68% | **0.54%** |
| RC205 | 100 | 1,154.0 | **0.00%** | 2.01% |
| RC206 | 100 | 1,051.1 | 4.74% | **3.52%** |
| RC207 | 100 | 962.9 | **0.98%** | 3.06% |
| RC208 | 100 | 776.1 | 1.20% | **0.73%** |

### Gehring & Homberger (200 to 1000 customers)

| Customers | Instances | engine | ortools |
|---|---:|---:|---:|
| 200 | 60 | 1.94% (60/60) | 5.22% (60/60) |
| 400 | 60 | 4.98% (60/60) | 10.99% (60/60) |
| 600 | 60 | 6.48% (60/60) | 13.28% (60/60) |
| 800 | 60 | 8.30% (60/60) | 13.96% (60/60) |
| 1000 | 60 | 9.69% (60/60) | 22.58% (60/60) |
| all | 300 | 6.28% (300/300) | 13.21% (300/300) |

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| C1_2_1 | 200 | 2,698.6 | **0.00%** | 3.22% |
| C1_2_2 | 200 | 2,694.3 | **0.00%** | 2.79% |
| C1_2_3 | 200 | 2,675.8 | **0.00%** | 3.35% |
| C1_2_4 | 200 | 2,625.6 | **0.21%** | 6.19% |
| C1_2_5 | 200 | 2,694.9 | **0.00%** | 1.10% |
| C1_2_6 | 200 | 2,694.9 | **0.00%** | **0.00%** |
| C1_2_7 | 200 | 2,694.9 | **0.00%** | 1.95% |
| C1_2_8 | 200 | 2,684.0 | **0.00%** | 3.84% |
| C1_2_9 | 200 | 2,639.6 | **1.05%** | 5.33% |
| C1_2_10 | 200 | 2,624.7 | **1.03%** | 6.47% |
| C2_2_1 | 200 | 1,922.1 | 0.10% | **0.09%** |
| C2_2_2 | 200 | 1,851.4 | **2.83%** | 4.67% |
| C2_2_3 | 200 | 1,763.4 | **2.29%** | 4.72% |
| C2_2_4 | 200 | 1,695.0 | 4.26% | **3.30%** |
| C2_2_5 | 200 | 1,869.6 | 3.14% | **1.74%** |
| C2_2_6 | 200 | 1,844.8 | 2.43% | **1.11%** |
| C2_2_7 | 200 | 1,842.2 | 3.35% | **2.04%** |
| C2_2_8 | 200 | 1,813.7 | 4.49% | **0.18%** |
| C2_2_9 | 200 | 1,815.0 | **1.74%** | 5.67% |
| C2_2_10 | 200 | 1,791.2 | **0.00%** | 4.57% |
| R1_2_1 | 200 | 4,667.2 | **0.65%** | 2.58% |
| R1_2_2 | 200 | 3,919.9 | **2.06%** | 6.49% |
| R1_2_3 | 200 | 3,373.9 | **1.55%** | 6.77% |
| R1_2_4 | 200 | 3,047.6 | **1.19%** | 7.64% |
| R1_2_5 | 200 | 4,053.2 | **1.16%** | 5.20% |
| R1_2_6 | 200 | 3,559.1 | **3.62%** | 8.46% |
| R1_2_7 | 200 | 3,141.9 | **1.64%** | 6.52% |
| R1_2_8 | 200 | 2,938.4 | **0.69%** | 11.88% |
| R1_2_9 | 200 | 3,734.7 | **2.42%** | 6.50% |
| R1_2_10 | 200 | 3,293.1 | **3.01%** | 5.93% |
| R2_2_1 | 200 | 3,468.0 | **1.43%** | 4.39% |
| R2_2_2 | 200 | 3,008.2 | 1.91% | **1.57%** |
| R2_2_3 | 200 | 2,537.5 | **1.60%** | 1.67% |
| R2_2_4 | 200 | 1,928.5 | **2.98%** | 7.15% |
| R2_2_5 | 200 | 3,061.1 | **1.85%** | 4.76% |
| R2_2_6 | 200 | 2,675.4 | 3.90% | **2.93%** |
| R2_2_7 | 200 | 2,304.7 | **2.66%** | 12.49% |
| R2_2_8 | 200 | 1,842.4 | **6.40%** | 6.42% |
| R2_2_9 | 200 | 2,843.3 | **2.20%** | 5.28% |
| R2_2_10 | 200 | 2,549.4 | **2.27%** | 5.15% |
| RC1_2_1 | 200 | 3,516.9 | **2.85%** | 6.86% |
| RC1_2_2 | 200 | 3,221.6 | **2.66%** | 7.83% |
| RC1_2_3 | 200 | 3,001.4 | **2.10%** | 7.13% |
| RC1_2_4 | 200 | 2,845.2 | **2.63%** | 14.69% |
| RC1_2_5 | 200 | 3,325.6 | **0.97%** | 7.92% |
| RC1_2_6 | 200 | 3,300.7 | **0.42%** | 5.09% |
| RC1_2_7 | 200 | 3,177.8 | **2.14%** | 5.94% |
| RC1_2_8 | 200 | 3,060.0 | **2.49%** | 7.53% |
| RC1_2_9 | 200 | 3,073.3 | **2.52%** | 8.13% |
| RC1_2_10 | 200 | 2,990.5 | **1.54%** | 8.52% |
| RC2_2_1 | 200 | 2,797.4 | **1.23%** | 4.93% |
| RC2_2_2 | 200 | 2,481.6 | **2.94%** | 3.67% |
| RC2_2_3 | 200 | 2,227.7 | **2.80%** | 4.35% |
| RC2_2_4 | 200 | 1,854.8 | **6.69%** | 9.85% |
| RC2_2_5 | 200 | 2,491.4 | **1.78%** | 5.79% |
| RC2_2_6 | 200 | 2,495.1 | **1.49%** | 5.76% |
| RC2_2_7 | 200 | 2,287.7 | **2.19%** | 3.28% |
| RC2_2_8 | 200 | 2,151.2 | **2.53%** | 6.48% |
| RC2_2_9 | 200 | 2,086.6 | **0.55%** | 4.14% |
| RC2_2_10 | 200 | 1,989.2 | **1.83%** | 3.01% |
| C1_4_1 | 400 | 7,138.8 | **0.00%** | **0.00%** |
| C1_4_2 | 400 | 7,113.3 | **0.02%** | 11.33% |
| C1_4_3 | 400 | 6,929.9 | **1.74%** | 17.01% |
| C1_4_4 | 400 | 6,777.7 | **0.92%** | 21.70% |
| C1_4_5 | 400 | 7,138.8 | **0.00%** | 6.01% |
| C1_4_6 | 400 | 7,140.1 | **0.00%** | 4.12% |
| C1_4_7 | 400 | 7,136.2 | **0.00%** | 10.47% |
| C1_4_8 | 400 | 7,083.0 | **0.40%** | 13.29% |
| C1_4_9 | 400 | 6,927.8 | **2.19%** | 21.87% |
| C1_4_10 | 400 | 6,825.4 | **2.45%** | 22.07% |
| C2_4_1 | 400 | 4,100.3 | **3.05%** | 5.25% |
| C2_4_2 | 400 | 3,914.1 | **4.43%** | 7.36% |
| C2_4_3 | 400 | 3,755.2 | **7.57%** | 11.08% |
| C2_4_4 | 400 | 3,523.7 | **13.32%** | 14.44% |
| C2_4_5 | 400 | 3,923.2 | **5.70%** | 6.34% |
| C2_4_6 | 400 | 3,860.1 | **8.03%** | 9.84% |
| C2_4_7 | 400 | 3,870.9 | **7.83%** | 14.20% |
| C2_4_8 | 400 | 3,773.7 | **8.24%** | 9.20% |
| C2_4_9 | 400 | 3,842.1 | **4.03%** | 9.93% |
| C2_4_10 | 400 | 3,665.1 | 12.38% | **9.19%** |
| R1_4_1 | 400 | 10,305.8 | **3.34%** | 5.77% |
| R1_4_2 | 400 | 8,873.3 | **4.82%** | 10.28% |
| R1_4_3 | 400 | 7,784.3 | **3.83%** | 11.81% |
| R1_4_4 | 400 | 7,266.2 | **3.36%** | 15.12% |
| R1_4_5 | 400 | 9,184.6 | **2.51%** | 9.17% |
| R1_4_6 | 400 | 8,340.4 | **4.91%** | 9.57% |
| R1_4_7 | 400 | 7,599.8 | **4.72%** | 12.73% |
| R1_4_8 | 400 | 7,240.5 | **3.73%** | 13.53% |
| R1_4_9 | 400 | 8,677.5 | **3.42%** | 9.55% |
| R1_4_10 | 400 | 8,077.8 | **4.07%** | 12.91% |
| R2_4_1 | 400 | 7,520.7 | **3.00%** | 5.71% |
| R2_4_2 | 400 | 6,482.8 | **5.60%** | 7.84% |
| R2_4_3 | 400 | 5,372.9 | **7.07%** | 11.98% |
| R2_4_4 | 400 | 4,211.2 | **7.09%** | 10.02% |
| R2_4_5 | 400 | 6,567.9 | **7.84%** | 9.30% |
| R2_4_6 | 400 | 5,813.5 | **7.09%** | 11.16% |
| R2_4_7 | 400 | 4,893.5 | 9.57% | **6.94%** |
| R2_4_8 | 400 | 4,000.1 | **7.28%** | 17.81% |
| R2_4_9 | 400 | 6,067.8 | **7.41%** | 10.02% |
| R2_4_10 | 400 | 5,645.9 | **7.57%** | 13.94% |
| RC1_4_1 | 400 | 8,522.9 | **4.62%** | 12.05% |
| RC1_4_2 | 400 | 7,878.2 | **5.12%** | 10.81% |
| RC1_4_3 | 400 | 7,516.9 | **2.36%** | 15.02% |
| RC1_4_4 | 400 | 7,292.9 | **2.31%** | 11.83% |
| RC1_4_5 | 400 | 8,152.3 | **4.42%** | 9.48% |
| RC1_4_6 | 400 | 8,148.0 | **4.58%** | 10.80% |
| RC1_4_7 | 400 | 7,932.5 | **4.94%** | 11.40% |
| RC1_4_8 | 400 | 7,757.2 | **3.07%** | 14.45% |
| RC1_4_9 | 400 | 7,717.7 | **4.31%** | 13.01% |
| RC1_4_10 | 400 | 7,581.2 | **4.01%** | 13.06% |
| RC2_4_1 | 400 | 6,147.3 | **4.30%** | 6.09% |
| RC2_4_2 | 400 | 5,407.5 | **6.85%** | 7.03% |
| RC2_4_3 | 400 | 4,573.0 | **6.99%** | 9.63% |
| RC2_4_4 | 400 | 3,597.9 | **10.42%** | 10.78% |
| RC2_4_5 | 400 | 5,392.3 | **4.09%** | 11.53% |
| RC2_4_6 | 400 | 5,324.6 | **3.50%** | 9.81% |
| RC2_4_7 | 400 | 4,987.8 | 7.98% | **7.89%** |
| RC2_4_8 | 400 | 4,693.3 | **8.67%** | 12.62% |
| RC2_4_9 | 400 | 4,510.4 | **9.01%** | 11.13% |
| RC2_4_10 | 400 | 4,252.3 | **6.88%** | 11.38% |
| C1_6_1 | 600 | 14,076.6 | **0.00%** | 3.45% |
| C1_6_2 | 600 | 13,948.3 | **0.60%** | 15.21% |
| C1_6_3 | 600 | 13,756.5 | **1.15%** | 15.14% |
| C1_6_4 | 600 | 13,538.6 | **4.10%** | 14.81% |
| C1_6_5 | 600 | 14,066.8 | **0.00%** | 6.85% |
| C1_6_6 | 600 | 14,070.9 | **0.00%** | 13.32% |
| C1_6_7 | 600 | 14,066.8 | **0.00%** | 13.20% |
| C1_6_8 | 600 | 13,991.2 | **0.49%** | 16.55% |
| C1_6_9 | 600 | 13,664.5 | **2.28%** | 16.23% |
| C1_6_10 | 600 | 13,617.5 | **2.26%** | 15.97% |
| C2_6_1 | 600 | 7,752.2 | 11.57% | **6.20%** |
| C2_6_2 | 600 | 7,471.5 | 11.41% | **8.90%** |
| C2_6_3 | 600 | 7,215.0 | **14.08%** | 15.81% |
| C2_6_4 | 600 | 6,877.0 | **13.71%** | 16.89% |
| C2_6_5 | 600 | 7,553.8 | 12.43% | **8.99%** |
| C2_6_6 | 600 | 7,449.8 | **13.74%** | 16.41% |
| C2_6_7 | 600 | 7,491.3 | **11.30%** | 15.05% |
| C2_6_8 | 600 | 7,303.7 | **10.74%** | 17.05% |
| C2_6_9 | 600 | 7,303.2 | **12.88%** | 19.12% |
| C2_6_10 | 600 | 7,123.9 | **13.72%** | 14.39% |
| R1_6_1 | 600 | 21,274.2 | **4.33%** | 9.04% |
| R1_6_2 | 600 | 18,558.7 | **5.83%** | 16.33% |
| R1_6_3 | 600 | 16,874.9 | **5.17%** | 18.23% |
| R1_6_4 | 600 | 15,721.4 | **3.07%** | 15.92% |
| R1_6_5 | 600 | 19,294.9 | **5.25%** | 13.63% |
| R1_6_6 | 600 | 17,763.7 | **5.74%** | 17.09% |
| R1_6_7 | 600 | 16,496.2 | **5.60%** | 15.96% |
| R1_6_8 | 600 | 15,584.3 | **4.17%** | 15.76% |
| R1_6_9 | 600 | 18,474.1 | **5.30%** | 13.84% |
| R1_6_10 | 600 | 17,583.7 | **6.35%** | 16.88% |
| R2_6_1 | 600 | 15,145.3 | **3.53%** | 7.14% |
| R2_6_2 | 600 | 12,976.3 | **4.67%** | 6.81% |
| R2_6_3 | 600 | 10,455.3 | **7.24%** | 11.52% |
| R2_6_4 | 600 | 7,915.1 | **8.64%** | 14.16% |
| R2_6_5 | 600 | 13,790.2 | **6.93%** | 8.72% |
| R2_6_6 | 600 | 11,847.8 | **5.16%** | 9.48% |
| R2_6_7 | 600 | 9,777.9 | **6.25%** | 13.74% |
| R2_6_8 | 600 | 7,512.3 | **13.62%** | 17.89% |
| R2_6_9 | 600 | 12,736.8 | **6.35%** | 9.04% |
| R2_6_10 | 600 | 11,837.0 | **8.61%** | 11.46% |
| RC1_6_1 | 600 | 16,960.1 | **4.02%** | 11.53% |
| RC1_6_2 | 600 | 15,890.6 | **5.45%** | 16.21% |
| RC1_6_3 | 600 | 15,181.3 | **3.22%** | 16.57% |
| RC1_6_4 | 600 | 14,753.2 | **3.71%** | 15.45% |
| RC1_6_5 | 600 | 16,536.3 | **5.00%** | 11.38% |
| RC1_6_6 | 600 | 16,473.3 | **6.32%** | 14.65% |
| RC1_6_7 | 600 | 16,055.3 | **5.75%** | 15.61% |
| RC1_6_8 | 600 | 15,891.8 | **6.24%** | 22.12% |
| RC1_6_9 | 600 | 15,803.5 | **4.46%** | 15.90% |
| RC1_6_10 | 600 | 15,651.3 | **4.95%** | 19.70% |
| RC2_6_1 | 600 | 11,966.1 | **4.70%** | 7.99% |
| RC2_6_2 | 600 | 10,336.9 | **5.57%** | 8.79% |
| RC2_6_3 | 600 | 8,894.9 | **7.21%** | 10.79% |
| RC2_6_4 | 600 | 6,967.5 | **13.69%** | 16.65% |
| RC2_6_5 | 600 | 11,080.7 | **5.15%** | 7.52% |
| RC2_6_6 | 600 | 10,830.5 | 8.72% | **8.48%** |
| RC2_6_7 | 600 | 10,289.4 | **9.69%** | 9.86% |
| RC2_6_8 | 600 | 9,779.0 | **7.56%** | 9.25% |
| RC2_6_9 | 600 | 9,436.0 | **10.99%** | 11.46% |
| RC2_6_10 | 600 | 8,974.7 | **7.92%** | 14.76% |
| C1_8_1 | 800 | 25,156.9 | **0.01%** | 3.34% |
| C1_8_2 | 800 | 24,974.1 | **0.40%** | 9.21% |
| C1_8_3 | 800 | 24,156.1 | **4.19%** | 15.48% |
| C1_8_4 | 800 | 23,797.3 | **3.73%** | 13.60% |
| C1_8_5 | 800 | 25,138.6 | **0.01%** | 7.12% |
| C1_8_6 | 800 | 25,133.3 | **0.01%** | 9.50% |
| C1_8_7 | 800 | 25,127.3 | **0.00%** | 12.89% |
| C1_8_8 | 800 | 24,809.7 | **1.08%** | 15.70% |
| C1_8_9 | 800 | 24,200.4 | **2.90%** | 13.47% |
| C1_8_10 | 800 | 24,026.7 | **4.02%** | 16.15% |
| C2_8_1 | 800 | 11,631.9 | **4.65%** | 8.29% |
| C2_8_2 | 800 | 11,394.5 | **14.42%** | 18.89% |
| C2_8_3 | 800 | 11,138.1 | **13.19%** | 15.49% |
| C2_8_4 | 800 | 10,650.0 | **12.61%** | 20.12% |
| C2_8_5 | 800 | 11,395.6 | **16.42%** | 16.78% |
| C2_8_6 | 800 | 11,316.3 | **13.07%** | 24.28% |
| C2_8_7 | 800 | 11,332.9 | **19.30%** | 19.55% |
| C2_8_8 | 800 | 11,133.9 | **17.26%** | 21.34% |
| C2_8_9 | 800 | 11,140.4 | **17.27%** | 20.95% |
| C2_8_10 | 800 | 10,946.0 | **17.44%** | 18.02% |
| R1_8_1 | 800 | 36,345.0 | **6.01%** | 9.44% |
| R1_8_2 | 800 | 32,277.6 | **6.70%** | 13.45% |
| R1_8_3 | 800 | 29,304.5 | **6.12%** | 15.08% |
| R1_8_4 | 800 | 27,734.7 | **3.95%** | 18.68% |
| R1_8_5 | 800 | 33,494.2 | **5.23%** | 11.08% |
| R1_8_6 | 800 | 30,872.4 | **6.30%** | 18.95% |
| R1_8_7 | 800 | 28,789.0 | **6.40%** | 18.66% |
| R1_8_8 | 800 | 27,609.4 | **4.44%** | 16.28% |
| R1_8_9 | 800 | 32,257.3 | **6.04%** | 13.52% |
| R1_8_10 | 800 | 30,918.4 | **7.30%** | 16.46% |
| R2_8_1 | 800 | 24,969.8 | 8.24% | **7.95%** |
| R2_8_2 | 800 | 21,312.2 | 10.05% | **7.81%** |
| R2_8_3 | 800 | 17,234.8 | **8.18%** | 11.36% |
| R2_8_4 | 800 | 13,160.8 | 14.25% | **13.25%** |
| R2_8_5 | 800 | 22,801.6 | **9.50%** | 10.09% |
| R2_8_6 | 800 | 19,740.5 | 10.95% | **9.78%** |
| R2_8_7 | 800 | 16,357.5 | **13.75%** | 13.77% |
| R2_8_8 | 800 | 12,611.7 | **14.37%** | 24.37% |
| R2_8_9 | 800 | 21,282.7 | **8.11%** | 13.94% |
| R2_8_10 | 800 | 19,984.8 | **10.47%** | 13.04% |
| RC1_8_1 | 800 | 29,978.9 | **6.73%** | 11.43% |
| RC1_8_2 | 800 | 28,290.1 | **6.18%** | 14.98% |
| RC1_8_3 | 800 | 27,447.7 | **5.37%** | 16.53% |
| RC1_8_4 | 800 | 26,557.2 | **4.76%** | 13.49% |
| RC1_8_5 | 800 | 29,219.9 | **6.36%** | 13.44% |
| RC1_8_6 | 800 | 29,194.2 | **5.59%** | 12.55% |
| RC1_8_7 | 800 | 28,788.6 | **4.46%** | 15.65% |
| RC1_8_8 | 800 | 28,418.1 | **5.13%** | 13.45% |
| RC1_8_9 | 800 | 28,347.1 | **5.83%** | 12.18% |
| RC1_8_10 | 800 | 28,168.5 | **3.93%** | 14.29% |
| RC2_8_1 | 800 | 19,201.3 | 10.03% | **7.09%** |
| RC2_8_2 | 800 | 16,709.5 | 9.20% | **8.88%** |
| RC2_8_3 | 800 | 14,013.6 | **10.97%** | 15.48% |
| RC2_8_4 | 800 | 10,969.4 | **16.24%** | 17.29% |
| RC2_8_5 | 800 | 17,466.1 | 8.91% | **8.60%** |
| RC2_8_6 | 800 | 17,195.1 | **9.72%** | 11.68% |
| RC2_8_7 | 800 | 16,362.2 | 12.52% | **10.84%** |
| RC2_8_8 | 800 | 15,528.8 | 11.09% | **10.70%** |
| RC2_8_9 | 800 | 15,183.0 | **14.05%** | 15.92% |
| RC2_8_10 | 800 | 14,370.9 | **12.33%** | 16.02% |
| C1_10_1 | 1000 | 42,444.8 | **0.01%** | 7.85% |
| C1_10_2 | 1000 | 41,337.8 | **2.37%** | 13.59% |
| C1_10_3 | 1000 | 40,060.0 | **5.92%** | 15.09% |
| C1_10_4 | 1000 | 39,434.1 | **4.60%** | 15.43% |
| C1_10_5 | 1000 | 42,434.8 | **0.01%** | 3.96% |
| C1_10_6 | 1000 | 42,437.0 | **0.00%** | 9.37% |
| C1_10_7 | 1000 | 42,420.4 | **0.02%** | 9.26% |
| C1_10_8 | 1000 | 41,648.0 | **1.75%** | 13.66% |
| C1_10_9 | 1000 | 40,288.4 | **5.24%** | 14.04% |
| C1_10_10 | 1000 | 39,816.8 | **5.55%** | 15.17% |
| C2_10_1 | 1000 | 16,841.1 | **9.97%** | 36.31% |
| C2_10_2 | 1000 | 16,462.6 | **12.10%** | 51.96% |
| C2_10_3 | 1000 | 16,036.5 | **17.15%** | 52.79% |
| C2_10_4 | 1000 | 15,459.5 | **16.50%** | 35.80% |
| C2_10_5 | 1000 | 16,521.3 | **16.22%** | 35.87% |
| C2_10_6 | 1000 | 16,290.7 | **13.15%** | 38.07% |
| C2_10_7 | 1000 | 16,378.4 | **16.06%** | 36.08% |
| C2_10_8 | 1000 | 16,029.1 | **20.18%** | 29.44% |
| C2_10_9 | 1000 | 16,075.4 | **20.47%** | 36.22% |
| C2_10_10 | 1000 | 15,728.6 | **20.52%** | 28.03% |
| R1_10_1 | 1000 | 53,026.1 | **7.76%** | 12.06% |
| R1_10_2 | 1000 | 48,261.6 | **7.84%** | 16.11% |
| R1_10_3 | 1000 | 44,673.3 | **5.76%** | 19.22% |
| R1_10_4 | 1000 | 42,440.7 | **4.18%** | 16.22% |
| R1_10_5 | 1000 | 50,406.7 | **6.73%** | 13.41% |
| R1_10_6 | 1000 | 46,928.2 | **6.12%** | 17.94% |
| R1_10_7 | 1000 | 43,997.4 | **6.87%** | 17.42% |
| R1_10_8 | 1000 | 42,279.3 | **4.66%** | 13.58% |
| R1_10_9 | 1000 | 49,162.8 | **6.50%** | 12.91% |
| R1_10_10 | 1000 | 47,364.6 | **7.08%** | 15.55% |
| R2_10_1 | 1000 | 36,881.0 | **9.83%** | 16.48% |
| R2_10_2 | 1000 | 31,241.9 | **11.54%** | 33.40% |
| R2_10_3 | 1000 | 24,399.0 | **12.18%** | 44.42% |
| R2_10_4 | 1000 | 17,811.4 | **17.97%** | 36.03% |
| R2_10_5 | 1000 | 34,132.8 | **9.50%** | 21.47% |
| R2_10_6 | 1000 | 29,124.7 | **11.29%** | 32.93% |
| R2_10_7 | 1000 | 23,102.2 | **17.74%** | 40.87% |
| R2_10_8 | 1000 | 17,403.7 | **16.06%** | 32.12% |
| R2_10_9 | 1000 | 31,990.6 | **10.13%** | 24.34% |
| R2_10_10 | 1000 | 29,840.5 | **11.51%** | 19.30% |
| RC1_10_1 | 1000 | 45,790.7 | **8.30%** | 13.35% |
| RC1_10_2 | 1000 | 43,678.3 | **6.87%** | 17.38% |
| RC1_10_3 | 1000 | 42,121.9 | **6.76%** | 15.36% |
| RC1_10_4 | 1000 | 41,357.4 | **4.51%** | 13.47% |
| RC1_10_5 | 1000 | 45,028.1 | **7.27%** | 13.35% |
| RC1_10_6 | 1000 | 44,898.2 | **6.49%** | 13.18% |
| RC1_10_7 | 1000 | 44,409.0 | **6.08%** | 15.14% |
| RC1_10_8 | 1000 | 43,916.5 | **6.32%** | 16.82% |
| RC1_10_9 | 1000 | 43,858.0 | **5.93%** | 13.60% |
| RC1_10_10 | 1000 | 43,533.7 | **5.53%** | 15.37% |
| RC2_10_1 | 1000 | 28,122.6 | **9.52%** | 24.22% |
| RC2_10_2 | 1000 | 24,248.6 | **12.67%** | 24.42% |
| RC2_10_3 | 1000 | 19,618.1 | **12.04%** | 39.08% |
| RC2_10_4 | 1000 | 15,654.7 | **19.29%** | 48.95% |
| RC2_10_5 | 1000 | 25,797.5 | **12.65%** | 23.07% |
| RC2_10_6 | 1000 | 25,782.5 | **16.07%** | 19.95% |
| RC2_10_7 | 1000 | 24,391.4 | **12.28%** | 22.86% |
| RC2_10_8 | 1000 | 23,279.8 | **12.17%** | 18.18% |
| RC2_10_9 | 1000 | 22,731.6 | 16.41% | **14.91%** |
| RC2_10_10 | 1000 | 21,731.2 | **15.25%** | 18.58% |

Measured 2026-11-30 on one Apple M4 Max Mac (16 cores), 30 s per run, seed 0, single-threaded, 4 runs side by side. Single runs — a snapshot, not a statistical study.
<!-- vrptw:end -->

<!-- budgets:start -->
## Results: time budgets

### CVRPLIB Set X: gap to the best known by time budget

100 instances. Gap = (distance − best known) / best known, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 100/100 | 1.63% | 1.41% | 1/100 | 29/100 | 68/100 |
| 60 s | 100/100 | 1.32% | 1.13% | 1/100 | 40/100 | 80/100 |
| 300 s | 100/100 | 1.09% | 0.95% | 2/100 | 56/100 | 87/100 |

| Customers | Instances | 10 s | 60 s | 300 s |
| --- | ---: | ---: | ---: | ---: |
| 100-200 | 22 | 1.11% | 0.90% | 0.65% |
| 200-400 | 36 | 1.46% | 1.27% | 1.05% |
| 400-600 | 19 | 1.67% | 1.29% | 1.05% |
| 600-800 | 12 | 2.40% | 1.96% | 1.78% |
| 800-1000 | 11 | 2.31% | 1.68% | 1.41% |

Between budgets, same seed: from 10 s to 60 s 89 instances ended better and 0 worse; from 60 s to 300 s 81 instances ended better and 0 worse.

**Spread over seeds** (0, 1 and 2) on 10 of the instances: mean gap over the seeds (best – worst).

| Instance | Size | 10 s | 60 s | 300 s |
| --- | --- | ---: | ---: | ---: |
| X-n101-k25 | 100 customers | 0.51% (0.25 – 1.04) | 0.51% (0.25 – 1.04) | 0.16% (0.00 – 0.25) |
| X-n200-k36 | 199 customers | 1.61% (0.93 – 1.96) | 1.52% (0.66 – 1.96) | 1.50% (0.66 – 1.93) |
| X-n204-k19 | 203 customers | 0.94% (0.69 – 1.11) | 0.89% (0.56 – 1.11) | 0.89% (0.56 – 1.11) |
| X-n393-k38 | 392 customers | 1.94% (1.53 – 2.66) | 1.65% (1.22 – 2.31) | 1.50% (1.20 – 2.00) |
| X-n401-k29 | 400 customers | 1.63% (1.07 – 2.45) | 1.12% (0.92 – 1.26) | 0.99% (0.86 – 1.13) |
| X-n599-k92 | 598 customers | 1.66% (1.59 – 1.76) | 1.36% (1.30 – 1.42) | 1.19% (1.10 – 1.24) |
| X-n613-k62 | 612 customers | 2.41% (2.24 – 2.68) | 2.06% (1.90 – 2.34) | 1.69% (1.30 – 2.05) |
| X-n783-k48 | 782 customers | 3.30% (2.80 – 3.62) | 2.72% (2.25 – 2.97) | 2.28% (1.97 – 2.43) |
| X-n801-k40 | 800 customers | 1.75% (1.46 – 2.11) | 1.20% (1.11 – 1.30) | 1.04% (0.90 – 1.11) |
| X-n1001-k43 | 1000 customers | 3.94% (3.53 – 4.42) | 3.29% (2.98 – 3.84) | 2.84% (2.42 – 3.30) |

The gap of the worst seed exceeds that of the best by 0.77 points at 10 s, 0.64 points at 60 s and 0.56 points at 300 s on average.

Measured 2026-12-03 on one Apple M4 Max Mac (16 cores) with optimaru main at 1122cd3 (after 0.13.0, before 0.14.0): the engine alone, single-threaded, one run per instance and budget (seed 0), at most 4 runs side by side. One seed per row — a snapshot, not a statistical study.

### Solomon VRPTW (100 customers): gap to the best known by time budget

56 instances. Gap = (distance − best known) / best known, DIMACS convention, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 56/56 | 1.01% | 0.72% | 21/56 | 33/56 | 47/56 |
| 60 s | 56/56 | 0.87% | 0.35% | 23/56 | 36/56 | 48/56 |

| Class | Instances | 10 s | 60 s |
| --- | ---: | ---: | ---: |
| C1 | 9 | 0.00% | 0.00% |
| C2 | 8 | 0.00% | 0.00% |
| R1 | 12 | 1.15% | 0.91% |
| R2 | 11 | 1.02% | 0.77% |
| RC1 | 8 | 2.57% | 2.33% |
| RC2 | 8 | 1.35% | 1.35% |

Between budgets, same seed: from 10 s to 60 s 14 instances ended better and 0 worse.

Measured 2026-12-03 on one Apple M4 Max Mac (16 cores) with optimaru main at 1122cd3 (after 0.13.0, before 0.14.0): the engine alone, single-threaded, one run per instance and budget (seed 0), at most 4 runs side by side. One seed per row — a snapshot, not a statistical study.

### Gehring & Homberger VRPTW (200 to 1000 customers): gap to the best known by time budget

300 instances. Gap = (distance − best known) / best known, DIMACS convention, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 300/300 | 7.79% | 6.55% | 14/300 | 33/300 | 52/300 |
| 60 s | 300/300 | 5.73% | 4.69% | 17/300 | 42/300 | 61/300 |

| Customers | Instances | 10 s | 60 s |
| --- | ---: | ---: | ---: |
| 200 | 60 | 2.25% | 1.79% |
| 400 | 60 | 5.86% | 4.62% |
| 600 | 60 | 7.91% | 6.02% |
| 800 | 60 | 10.31% | 7.37% |
| 1000 | 60 | 12.63% | 8.82% |

Between budgets, same seed: from 10 s to 60 s 262 instances ended better and 0 worse.

Measured 2026-12-03 on one Apple M4 Max Mac (16 cores) with optimaru main at 1122cd3 (after 0.13.0, before 0.14.0): the engine alone, single-threaded, one run per instance and budget (seed 0), at most 4 runs side by side. One seed per row — a snapshot, not a statistical study.
<!-- budgets:end -->
