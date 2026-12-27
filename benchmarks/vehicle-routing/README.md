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
Homberger at 10 and 60 s, one run per instance and budget with seed 0.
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
| 100-200 | 22 | 0.91% (22/22) | 4.07% (22/22) |
| 200-400 | 36 | 1.31% (36/36) | 6.80% (36/36) |
| 400-600 | 19 | 1.49% (19/19) | 7.00% (19/19) |
| 600-800 | 12 | 2.07% (12/12) | 7.90% (12/12) |
| 800-1000 | 11 | 1.94% (11/11) | 5.47% (11/11) |
| all | 100 | 1.42% (100/100) | 6.22% (100/100) |

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| X-n101-k25 | 100 | 27,591 | **0.22%** | 4.80% |
| X-n106-k14 | 105 | 26,362 | **0.82%** | 2.39% |
| X-n110-k13 | 109 | 14,971 | **1.13%** | 2.30% |
| X-n115-k10 | 114 | 12,747 | **0.00%** | 0.09% |
| X-n120-k6 | 119 | 13,332 | **0.62%** | 3.48% |
| X-n125-k30 | 124 | 55,539 | **1.34%** | 3.19% |
| X-n129-k18 | 128 | 28,940 | **0.27%** | 4.24% |
| X-n134-k13 | 133 | 10,916 | **1.76%** | 4.24% |
| X-n139-k10 | 138 | 13,590 | **0.78%** | 3.08% |
| X-n143-k7 | 142 | 15,700 | **1.41%** | 3.38% |
| X-n148-k46 | 147 | 43,448 | **0.88%** | 4.22% |
| X-n153-k22 | 152 | 21,220 | **1.27%** | 3.92% |
| X-n157-k13 | 156 | 16,876 | **0.28%** | 2.92% |
| X-n162-k11 | 161 | 14,138 | **0.78%** | 3.16% |
| X-n167-k10 | 166 | 20,557 | **1.83%** | 8.32% |
| X-n172-k51 | 171 | 45,607 | **0.70%** | 6.01% |
| X-n176-k26 | 175 | 47,812 | **2.18%** | 4.89% |
| X-n181-k23 | 180 | 25,569 | **0.10%** | 2.45% |
| X-n186-k15 | 185 | 24,145 | **0.34%** | 7.61% |
| X-n190-k8 | 189 | 16,980 | **1.81%** | 4.89% |
| X-n195-k51 | 194 | 44,225 | **0.06%** | 6.84% |
| X-n200-k36 | 199 | 58,578 | **1.44%** | 3.08% |
| X-n204-k19 | 203 | 19,565 | **0.85%** | 7.56% |
| X-n209-k16 | 208 | 30,656 | **1.27%** | 5.91% |
| X-n214-k11 | 213 | 10,856 | **3.16%** | 10.84% |
| X-n219-k73 | 218 | 117,595 | **0.07%** | 0.69% |
| X-n223-k34 | 222 | 40,437 | **0.59%** | 7.70% |
| X-n228-k23 | 227 | 25,742 | **4.01%** | 4.16% |
| X-n233-k16 | 232 | 19,230 | **1.72%** | 6.86% |
| X-n237-k14 | 236 | 27,042 | **1.19%** | 6.03% |
| X-n242-k48 | 241 | 82,751 | **0.87%** | 4.62% |
| X-n247-k50 | 246 | 37,274 | **2.01%** | 5.24% |
| X-n251-k28 | 250 | 38,684 | **1.02%** | 4.52% |
| X-n256-k16 | 255 | 18,839 | **0.64%** | 7.40% |
| X-n261-k13 | 260 | 26,558 | **1.41%** | 7.81% |
| X-n266-k58 | 265 | 75,478 | **0.95%** | 4.51% |
| X-n270-k35 | 269 | 35,291 | **1.03%** | 4.68% |
| X-n275-k28 | 274 | 21,245 | **0.91%** | 4.64% |
| X-n280-k17 | 279 | 33,503 | **1.20%** | 11.25% |
| X-n284-k15 | 283 | 20,226 | **1.18%** | 8.15% |
| X-n289-k60 | 288 | 95,151 | **1.10%** | 5.25% |
| X-n294-k50 | 293 | 47,161 | **0.60%** | 7.85% |
| X-n298-k31 | 297 | 34,231 | **0.72%** | 11.36% |
| X-n303-k21 | 302 | 21,736 | **1.21%** | 8.22% |
| X-n308-k13 | 307 | 25,859 | **1.11%** | 15.27% |
| X-n313-k71 | 312 | 94,043 | **1.28%** | 9.31% |
| X-n317-k53 | 316 | 78,355 | **0.47%** | 1.07% |
| X-n322-k28 | 321 | 29,834 | **1.71%** | 7.40% |
| X-n327-k20 | 326 | 27,532 | **1.80%** | 7.46% |
| X-n331-k15 | 330 | 31,102 | **0.77%** | 6.80% |
| X-n336-k84 | 335 | 139,111 | **1.09%** | 5.00% |
| X-n344-k43 | 343 | 42,050 | **1.15%** | 5.93% |
| X-n351-k40 | 350 | 25,896 | **2.05%** | 11.11% |
| X-n359-k29 | 358 | 51,505 | **2.49%** | 6.85% |
| X-n367-k17 | 366 | 22,814 | **2.81%** | 9.22% |
| X-n376-k94 | 375 | 147,713 | **0.11%** | 0.73% |
| X-n384-k52 | 383 | 65,940 | **1.18%** | 5.80% |
| X-n393-k38 | 392 | 38,260 | **1.57%** | 7.61% |
| X-n401-k29 | 400 | 66,154 | **1.78%** | 3.02% |
| X-n411-k19 | 410 | 19,712 | **3.67%** | 14.42% |
| X-n420-k130 | 419 | 107,798 | **0.47%** | 5.01% |
| X-n429-k61 | 428 | 65,449 | **1.21%** | 5.81% |
| X-n439-k37 | 438 | 36,391 | **0.65%** | 5.64% |
| X-n449-k29 | 448 | 55,233 | **2.28%** | 7.97% |
| X-n459-k26 | 458 | 24,139 | **2.70%** | 14.13% |
| X-n469-k138 | 468 | 221,824 | **1.52%** | 5.29% |
| X-n480-k70 | 479 | 89,449 | **0.91%** | 5.14% |
| X-n491-k59 | 490 | 66,483 | **1.62%** | 9.44% |
| X-n502-k39 | 501 | 69,226 | **0.20%** | 1.45% |
| X-n513-k21 | 512 | 24,201 | **2.85%** | 12.33% |
| X-n524-k153 | 523 | 154,593 | **1.16%** | 1.97% |
| X-n536-k96 | 535 | 94,846 | **1.21%** | 10.89% |
| X-n548-k50 | 547 | 86,700 | **0.61%** | 3.15% |
| X-n561-k42 | 560 | 42,717 | **1.64%** | 12.61% |
| X-n573-k30 | 572 | 50,673 | **1.42%** | 5.35% |
| X-n586-k159 | 585 | 190,316 | **1.10%** | 4.73% |
| X-n599-k92 | 598 | 108,451 | **1.32%** | 4.67% |
| X-n613-k62 | 612 | 59,535 | **1.95%** | 9.32% |
| X-n627-k43 | 626 | 62,164 | **2.76%** | 5.11% |
| X-n641-k35 | 640 | 63,684 | **2.06%** | 6.13% |
| X-n655-k131 | 654 | 106,780 | **0.19%** | 1.16% |
| X-n670-k130 | 669 | 146,332 | **2.96%** | 4.66% |
| X-n685-k75 | 684 | 68,205 | **1.49%** | 16.23% |
| X-n701-k44 | 700 | 81,923 | **2.20%** | 8.94% |
| X-n716-k35 | 715 | 43,373 | **3.39%** | 7.59% |
| X-n733-k159 | 732 | 136,187 | **0.77%** | 7.20% |
| X-n749-k98 | 748 | 77,269 | **2.15%** | 7.80% |
| X-n766-k71 | 765 | 114,417 | **2.46%** | 10.82% |
| X-n783-k48 | 782 | 72,386 | **2.51%** | 9.86% |
| X-n801-k40 | 800 | 73,311 | **1.68%** | 4.15% |
| X-n819-k171 | 818 | 158,121 | **1.40%** | 4.49% |
| X-n837-k142 | 836 | 193,737 | **1.19%** | 4.27% |
| X-n856-k95 | 855 | 88,965 | **0.98%** | 2.98% |
| X-n876-k59 | 875 | 99,299 | **1.75%** | 4.50% |
| X-n895-k37 | 894 | 53,860 | **2.73%** | 8.97% |
| X-n916-k207 | 915 | 329,179 | **1.39%** | 4.30% |
| X-n936-k151 | 935 | 132,715 | **2.38%** | 8.49% |
| X-n957-k87 | 956 | 85,465 | **1.14%** | 4.02% |
| X-n979-k58 | 978 | 118,976 | **2.80%** | 4.20% |
| X-n1001-k43 | 1000 | 72,355 | **3.95%** | 9.76% |

### CVRPLIB Set A (Augerat)

Mean gap over the 27 instances: engine 0.19% (27/27), ortools 0.49% (27/27).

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
| A-n39-k6 | 38 | 831 | **0.00%** | 0.24% |
| A-n44-k6 | 43 | 937 | **0.00%** | 0.43% |
| A-n45-k6 | 44 | 944 | **0.00%** | 0.74% |
| A-n45-k7 | 44 | 1,146 | **0.00%** | **0.00%** |
| A-n46-k7 | 45 | 914 | **0.00%** | **0.00%** |
| A-n48-k7 | 47 | 1,073 | **0.00%** | **0.00%** |
| A-n53-k7 | 52 | 1,010 | **0.69%** | **0.69%** |
| A-n54-k7 | 53 | 1,167 | **0.00%** | 0.26% |
| A-n55-k9 | 54 | 1,073 | **0.00%** | 0.09% |
| A-n60-k9 | 59 | 1,354 | **0.00%** | **0.00%** |
| A-n61-k9 | 60 | 1,034 | **0.00%** | 0.68% |
| A-n62-k8 | 61 | 1,288 | **0.78%** | 2.95% |
| A-n63-k9 | 62 | 1,616 | **1.05%** | 1.55% |
| A-n63-k10 | 62 | 1,314 | **0.38%** | 0.53% |
| A-n64-k9 | 63 | 1,401 | **0.50%** | 1.36% |
| A-n65-k9 | 64 | 1,174 | **0.34%** | 0.94% |
| A-n69-k9 | 68 | 1,159 | **0.43%** | 0.95% |
| A-n80-k10 | 79 | 1,763 | **0.85%** | 1.59% |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per run, seed 0, single-threaded. Single runs — a snapshot, not a statistical study.
<!-- results:end -->

The VRPTW tables below were measured four runs side by side; four runs of another edition of the
engine shared the machine with the Gehring & Homberger runs (the session is described in
[benchmarks/README.md](../README.md#publishing-results)), so a rerun on an idle machine at
`--jobs 4` can differ. Up to 0.19.1 a plan with a vehicle's `max_end_time` (every VRPTW
instance's depot closing time) was solved on a slower path; since 0.20.0 the engine takes 4.6 to
7.9 times the steps per second of 0.19.1 on four of these instances (R101, C101, R1_10_1,
RC2_10_1). On Gehring & Homberger the mean gap went from 5.74% (0.19.1, 2026-12-17) to the 4.66%
of the table; on Solomon's 100 customers it did not improve (0.63% then, 0.70% now). OR-Tools, the
same version, went from 13.11% to 13.41% and from 1.78% to 1.80%: the machine was busier this time.

<!-- vrptw:start -->
## Results: VRPTW

Gap to the CVRPLIB best-known solution under the DIMACS convention (distance alone, every distance truncated to one decimal); every route is re-verified by the harness, time windows included. Lower is better; the best complete run is bold (a run that leaves a customer out or misses a window has no gap). A mean gap counts the complete runs only (complete runs / runs).

### Solomon (100 customers)

| Class | Instances | engine | ortools |
|---|---:|---:|---:|
| C1 | 9 | 0.00% (9/9) | 1.00% (9/9) |
| C2 | 8 | 0.00% (8/8) | 0.32% (8/8) |
| R1 | 12 | 0.58% (12/12) | 2.16% (12/12) |
| R2 | 11 | 1.13% (11/11) | 1.85% (11/11) |
| RC1 | 8 | 1.18% (8/8) | 3.61% (8/8) |
| RC2 | 8 | 1.29% (8/8) | 1.79% (8/8) |
| all | 56 | 0.70% (56/56) | 1.80% (56/56) |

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
| R102 | 100 | 1,466.6 | **0.07%** | 0.80% |
| R103 | 100 | 1,208.7 | **0.00%** | **0.00%** |
| R104 | 100 | 971.5 | **2.45%** | 3.12% |
| R105 | 100 | 1,355.3 | **0.60%** | 1.09% |
| R106 | 100 | 1,234.6 | **0.31%** | 1.45% |
| R107 | 100 | 1,064.6 | **0.58%** | 2.42% |
| R108 | 100 | 932.1 | **1.22%** | 3.47% |
| R109 | 100 | 1,146.9 | **0.00%** | 3.28% |
| R110 | 100 | 1,068.0 | **1.40%** | 4.30% |
| R111 | 100 | 1,048.7 | **0.09%** | 2.64% |
| R112 | 100 | 948.6 | **0.19%** | 3.31% |
| R201 | 100 | 1,143.2 | 0.48% | **0.44%** |
| R202 | 100 | 1,029.6 | 1.32% | **1.27%** |
| R203 | 100 | 870.8 | **0.33%** | 1.21% |
| R204 | 100 | 731.3 | **0.71%** | 1.50% |
| R205 | 100 | 949.8 | 2.03% | **1.88%** |
| R206 | 100 | 875.9 | **0.58%** | 2.02% |
| R207 | 100 | 794.0 | **1.91%** | 1.99% |
| R208 | 100 | 701.0 | **2.03%** | 4.41% |
| R209 | 100 | 854.8 | **0.11%** | 0.60% |
| R210 | 100 | 900.5 | **1.22%** | 1.75% |
| R211 | 100 | 746.7 | **1.66%** | 3.28% |
| RC101 | 100 | 1,619.8 | **0.89%** | 2.59% |
| RC102 | 100 | 1,457.4 | **1.10%** | 4.23% |
| RC103 | 100 | 1,258.0 | **1.62%** | 5.71% |
| RC104 | 100 | 1,132.3 | **0.03%** | 3.39% |
| RC105 | 100 | 1,513.7 | **0.33%** | 2.71% |
| RC106 | 100 | 1,372.7 | 3.95% | **3.29%** |
| RC107 | 100 | 1,207.8 | **0.12%** | 3.82% |
| RC108 | 100 | 1,114.2 | **1.43%** | 3.14% |
| RC201 | 100 | 1,261.8 | **0.06%** | 1.36% |
| RC202 | 100 | 1,092.3 | **0.70%** | 1.68% |
| RC203 | 100 | 923.7 | **1.39%** | 1.40% |
| RC204 | 100 | 783.5 | 2.62% | **0.54%** |
| RC205 | 100 | 1,154.0 | **0.00%** | 2.01% |
| RC206 | 100 | 1,051.1 | **3.28%** | 3.52% |
| RC207 | 100 | 962.9 | **1.43%** | 3.06% |
| RC208 | 100 | 776.1 | 0.81% | **0.73%** |

### Gehring & Homberger (200 to 1000 customers)

| Customers | Instances | engine | ortools |
|---|---:|---:|---:|
| 200 | 60 | 1.57% (60/60) | 5.24% (60/60) |
| 400 | 60 | 3.61% (60/60) | 11.01% (60/60) |
| 600 | 60 | 4.94% (60/60) | 13.31% (60/60) |
| 800 | 60 | 6.01% (60/60) | 13.99% (60/60) |
| 1000 | 60 | 7.19% (60/60) | 23.48% (60/60) |
| all | 300 | 4.66% (300/300) | 13.41% (300/300) |

| Instance | Customers | Best known | engine | ortools |
|---|---:|---:|---:|---:|
| C1_2_1 | 200 | 2,698.6 | **0.00%** | 3.22% |
| C1_2_2 | 200 | 2,694.3 | **0.00%** | 2.79% |
| C1_2_3 | 200 | 2,675.8 | **0.01%** | 3.35% |
| C1_2_4 | 200 | 2,625.6 | **0.73%** | 6.19% |
| C1_2_5 | 200 | 2,694.9 | **0.00%** | 1.10% |
| C1_2_6 | 200 | 2,694.9 | **0.00%** | **0.00%** |
| C1_2_7 | 200 | 2,694.9 | **0.00%** | 1.95% |
| C1_2_8 | 200 | 2,684.0 | **0.00%** | 3.86% |
| C1_2_9 | 200 | 2,639.6 | **1.05%** | 5.33% |
| C1_2_10 | 200 | 2,624.7 | **1.03%** | 6.47% |
| C2_2_1 | 200 | 1,922.1 | **0.00%** | 0.33% |
| C2_2_2 | 200 | 1,851.4 | **0.00%** | 4.67% |
| C2_2_3 | 200 | 1,763.4 | 4.74% | **4.72%** |
| C2_2_4 | 200 | 1,695.0 | **2.19%** | 4.78% |
| C2_2_5 | 200 | 1,869.6 | **0.33%** | 3.85% |
| C2_2_6 | 200 | 1,844.8 | 2.67% | **1.11%** |
| C2_2_7 | 200 | 1,842.2 | 2.46% | **2.04%** |
| C2_2_8 | 200 | 1,813.7 | **0.35%** | 0.50% |
| C2_2_9 | 200 | 1,815.0 | **1.28%** | 5.67% |
| C2_2_10 | 200 | 1,791.2 | **0.00%** | 4.57% |
| R1_2_1 | 200 | 4,667.2 | **0.22%** | 2.58% |
| R1_2_2 | 200 | 3,919.9 | **1.77%** | 6.49% |
| R1_2_3 | 200 | 3,373.9 | **2.18%** | 6.77% |
| R1_2_4 | 200 | 3,047.6 | **2.03%** | 7.64% |
| R1_2_5 | 200 | 4,053.2 | **1.46%** | 5.20% |
| R1_2_6 | 200 | 3,559.1 | **1.35%** | 8.46% |
| R1_2_7 | 200 | 3,141.9 | **1.06%** | 6.52% |
| R1_2_8 | 200 | 2,938.4 | **0.96%** | 11.88% |
| R1_2_9 | 200 | 3,734.7 | **1.77%** | 5.76% |
| R1_2_10 | 200 | 3,293.1 | **2.24%** | 5.68% |
| R2_2_1 | 200 | 3,468.0 | **0.34%** | 4.39% |
| R2_2_2 | 200 | 3,008.2 | **0.62%** | 1.57% |
| R2_2_3 | 200 | 2,537.5 | **0.44%** | 1.67% |
| R2_2_4 | 200 | 1,928.5 | **4.90%** | 7.22% |
| R2_2_5 | 200 | 3,061.1 | **2.71%** | 4.76% |
| R2_2_6 | 200 | 2,675.4 | **2.63%** | 2.93% |
| R2_2_7 | 200 | 2,304.7 | **3.73%** | 12.49% |
| R2_2_8 | 200 | 1,842.4 | **4.50%** | 6.42% |
| R2_2_9 | 200 | 2,843.3 | **2.27%** | 5.28% |
| R2_2_10 | 200 | 2,549.4 | **0.77%** | 5.15% |
| RC1_2_1 | 200 | 3,516.9 | **1.36%** | 6.86% |
| RC1_2_2 | 200 | 3,221.6 | **0.69%** | 7.83% |
| RC1_2_3 | 200 | 3,001.4 | **3.89%** | 7.13% |
| RC1_2_4 | 200 | 2,845.2 | **1.00%** | 14.69% |
| RC1_2_5 | 200 | 3,325.6 | **1.46%** | 7.92% |
| RC1_2_6 | 200 | 3,300.7 | **2.30%** | 5.09% |
| RC1_2_7 | 200 | 3,177.8 | **1.56%** | 5.94% |
| RC1_2_8 | 200 | 3,060.0 | **3.63%** | 7.53% |
| RC1_2_9 | 200 | 3,073.3 | **1.73%** | 7.49% |
| RC1_2_10 | 200 | 2,990.5 | **1.36%** | 6.89% |
| RC2_2_1 | 200 | 2,797.4 | **0.06%** | 4.93% |
| RC2_2_2 | 200 | 2,481.6 | 3.97% | **3.67%** |
| RC2_2_3 | 200 | 2,227.7 | **2.91%** | 4.35% |
| RC2_2_4 | 200 | 1,854.8 | **1.84%** | 9.85% |
| RC2_2_5 | 200 | 2,491.4 | **1.75%** | 5.86% |
| RC2_2_6 | 200 | 2,495.1 | **0.79%** | 5.86% |
| RC2_2_7 | 200 | 2,287.7 | **1.66%** | 3.27% |
| RC2_2_8 | 200 | 2,151.2 | **2.31%** | 6.48% |
| RC2_2_9 | 200 | 2,086.6 | **2.19%** | 4.14% |
| RC2_2_10 | 200 | 1,989.2 | **2.68%** | 3.01% |
| C1_4_1 | 400 | 7,138.8 | **0.00%** | **0.00%** |
| C1_4_2 | 400 | 7,113.3 | **0.01%** | 11.33% |
| C1_4_3 | 400 | 6,929.9 | **2.18%** | 17.01% |
| C1_4_4 | 400 | 6,777.7 | **0.89%** | 21.70% |
| C1_4_5 | 400 | 7,138.8 | **0.00%** | 6.01% |
| C1_4_6 | 400 | 7,140.1 | **0.00%** | 4.12% |
| C1_4_7 | 400 | 7,136.2 | **0.00%** | 10.47% |
| C1_4_8 | 400 | 7,083.0 | **0.40%** | 13.29% |
| C1_4_9 | 400 | 6,927.8 | **3.69%** | 21.87% |
| C1_4_10 | 400 | 6,825.4 | **4.59%** | 22.07% |
| C2_4_1 | 400 | 4,100.3 | **2.74%** | 5.25% |
| C2_4_2 | 400 | 3,914.1 | **1.14%** | 7.36% |
| C2_4_3 | 400 | 3,755.2 | **7.72%** | 11.08% |
| C2_4_4 | 400 | 3,523.7 | **4.82%** | 14.44% |
| C2_4_5 | 400 | 3,923.2 | **3.12%** | 6.34% |
| C2_4_6 | 400 | 3,860.1 | **1.98%** | 10.42% |
| C2_4_7 | 400 | 3,870.9 | **7.64%** | 14.20% |
| C2_4_8 | 400 | 3,773.7 | 10.43% | **9.20%** |
| C2_4_9 | 400 | 3,842.1 | **4.74%** | 9.93% |
| C2_4_10 | 400 | 3,665.1 | **6.86%** | 9.19% |
| R1_4_1 | 400 | 10,305.8 | **1.44%** | 5.77% |
| R1_4_2 | 400 | 8,873.3 | **3.47%** | 10.28% |
| R1_4_3 | 400 | 7,784.3 | **2.66%** | 11.81% |
| R1_4_4 | 400 | 7,266.2 | **3.11%** | 15.12% |
| R1_4_5 | 400 | 9,184.6 | **1.66%** | 9.17% |
| R1_4_6 | 400 | 8,340.4 | **4.53%** | 9.57% |
| R1_4_7 | 400 | 7,599.8 | **2.88%** | 12.73% |
| R1_4_8 | 400 | 7,240.5 | **2.48%** | 13.53% |
| R1_4_9 | 400 | 8,677.5 | **3.87%** | 9.55% |
| R1_4_10 | 400 | 8,077.8 | **3.23%** | 12.91% |
| R2_4_1 | 400 | 7,520.7 | **1.28%** | 5.71% |
| R2_4_2 | 400 | 6,482.8 | **4.66%** | 7.84% |
| R2_4_3 | 400 | 5,372.9 | **5.91%** | 11.98% |
| R2_4_4 | 400 | 4,211.2 | **3.90%** | 10.02% |
| R2_4_5 | 400 | 6,567.9 | **3.75%** | 9.30% |
| R2_4_6 | 400 | 5,813.5 | **5.48%** | 11.16% |
| R2_4_7 | 400 | 4,893.5 | **3.84%** | 6.94% |
| R2_4_8 | 400 | 4,000.1 | **8.95%** | 17.90% |
| R2_4_9 | 400 | 6,067.8 | **3.30%** | 10.02% |
| R2_4_10 | 400 | 5,645.9 | **5.92%** | 13.94% |
| RC1_4_1 | 400 | 8,522.9 | **3.87%** | 12.05% |
| RC1_4_2 | 400 | 7,878.2 | **5.08%** | 10.81% |
| RC1_4_3 | 400 | 7,516.9 | **2.91%** | 15.10% |
| RC1_4_4 | 400 | 7,292.9 | **1.39%** | 11.83% |
| RC1_4_5 | 400 | 8,152.3 | **4.05%** | 9.48% |
| RC1_4_6 | 400 | 8,148.0 | **3.00%** | 10.84% |
| RC1_4_7 | 400 | 7,932.5 | **4.78%** | 11.40% |
| RC1_4_8 | 400 | 7,757.2 | **2.54%** | 14.45% |
| RC1_4_9 | 400 | 7,717.7 | **3.12%** | 13.01% |
| RC1_4_10 | 400 | 7,581.2 | **1.90%** | 13.09% |
| RC2_4_1 | 400 | 6,147.3 | **3.46%** | 6.09% |
| RC2_4_2 | 400 | 5,407.5 | **3.54%** | 7.03% |
| RC2_4_3 | 400 | 4,573.0 | **4.66%** | 9.66% |
| RC2_4_4 | 400 | 3,597.9 | **5.09%** | 10.78% |
| RC2_4_5 | 400 | 5,392.3 | **4.24%** | 11.53% |
| RC2_4_6 | 400 | 5,324.6 | **4.46%** | 9.81% |
| RC2_4_7 | 400 | 4,987.8 | **3.00%** | 7.89% |
| RC2_4_8 | 400 | 4,693.3 | **6.07%** | 12.62% |
| RC2_4_9 | 400 | 4,510.4 | **4.13%** | 11.13% |
| RC2_4_10 | 400 | 4,252.3 | **6.25%** | 11.38% |
| C1_6_1 | 600 | 14,076.6 | **0.00%** | 3.45% |
| C1_6_2 | 600 | 13,948.3 | **0.60%** | 15.21% |
| C1_6_3 | 600 | 13,756.5 | **1.18%** | 15.14% |
| C1_6_4 | 600 | 13,538.6 | **1.61%** | 14.81% |
| C1_6_5 | 600 | 14,066.8 | **0.00%** | 6.85% |
| C1_6_6 | 600 | 14,070.9 | **0.00%** | 13.32% |
| C1_6_7 | 600 | 14,066.8 | **0.00%** | 13.20% |
| C1_6_8 | 600 | 13,991.2 | **0.38%** | 16.55% |
| C1_6_9 | 600 | 13,664.5 | **2.31%** | 16.23% |
| C1_6_10 | 600 | 13,617.5 | **2.39%** | 15.97% |
| C2_6_1 | 600 | 7,752.2 | **2.48%** | 6.20% |
| C2_6_2 | 600 | 7,471.5 | **6.47%** | 9.08% |
| C2_6_3 | 600 | 7,215.0 | **10.86%** | 15.81% |
| C2_6_4 | 600 | 6,877.0 | **7.83%** | 16.89% |
| C2_6_5 | 600 | 7,553.8 | **8.48%** | 8.99% |
| C2_6_6 | 600 | 7,449.8 | **12.56%** | 16.41% |
| C2_6_7 | 600 | 7,491.3 | **7.28%** | 15.05% |
| C2_6_8 | 600 | 7,303.7 | **11.85%** | 17.05% |
| C2_6_9 | 600 | 7,303.2 | **7.10%** | 19.12% |
| C2_6_10 | 600 | 7,123.9 | **10.07%** | 15.75% |
| R1_6_1 | 600 | 21,274.2 | **2.67%** | 9.05% |
| R1_6_2 | 600 | 18,558.7 | **4.06%** | 16.38% |
| R1_6_3 | 600 | 16,874.9 | **4.20%** | 18.23% |
| R1_6_4 | 600 | 15,721.4 | **2.21%** | 15.92% |
| R1_6_5 | 600 | 19,294.9 | **5.23%** | 13.64% |
| R1_6_6 | 600 | 17,763.7 | **5.13%** | 17.09% |
| R1_6_7 | 600 | 16,496.2 | **5.01%** | 15.96% |
| R1_6_8 | 600 | 15,584.3 | **2.98%** | 15.76% |
| R1_6_9 | 600 | 18,474.1 | **3.80%** | 13.72% |
| R1_6_10 | 600 | 17,583.7 | **5.00%** | 16.88% |
| R2_6_1 | 600 | 15,145.3 | **3.25%** | 7.14% |
| R2_6_2 | 600 | 12,976.3 | **3.58%** | 6.81% |
| R2_6_3 | 600 | 10,455.3 | **5.18%** | 11.52% |
| R2_6_4 | 600 | 7,915.1 | **9.65%** | 14.16% |
| R2_6_5 | 600 | 13,790.2 | **4.27%** | 8.74% |
| R2_6_6 | 600 | 11,847.8 | **4.55%** | 9.48% |
| R2_6_7 | 600 | 9,777.9 | **7.14%** | 13.74% |
| R2_6_8 | 600 | 7,512.3 | **10.84%** | 17.89% |
| R2_6_9 | 600 | 12,736.8 | **4.59%** | 9.04% |
| R2_6_10 | 600 | 11,837.0 | **4.59%** | 11.46% |
| RC1_6_1 | 600 | 16,960.1 | **3.85%** | 11.61% |
| RC1_6_2 | 600 | 15,890.6 | **4.71%** | 16.21% |
| RC1_6_3 | 600 | 15,181.3 | **4.26%** | 16.69% |
| RC1_6_4 | 600 | 14,753.2 | **2.86%** | 15.45% |
| RC1_6_5 | 600 | 16,536.3 | **5.08%** | 11.59% |
| RC1_6_6 | 600 | 16,473.3 | **4.17%** | 14.65% |
| RC1_6_7 | 600 | 16,055.3 | **4.60%** | 15.61% |
| RC1_6_8 | 600 | 15,891.8 | **3.48%** | 22.12% |
| RC1_6_9 | 600 | 15,803.5 | **5.25%** | 15.90% |
| RC1_6_10 | 600 | 15,651.3 | **3.24%** | 19.70% |
| RC2_6_1 | 600 | 11,966.1 | **3.33%** | 7.99% |
| RC2_6_2 | 600 | 10,336.9 | **5.03%** | 8.79% |
| RC2_6_3 | 600 | 8,894.9 | **7.25%** | 10.79% |
| RC2_6_4 | 600 | 6,967.5 | **12.44%** | 16.65% |
| RC2_6_5 | 600 | 11,080.7 | **3.76%** | 7.52% |
| RC2_6_6 | 600 | 10,830.5 | **4.98%** | 8.48% |
| RC2_6_7 | 600 | 10,289.4 | **5.62%** | 9.86% |
| RC2_6_8 | 600 | 9,779.0 | **8.25%** | 9.25% |
| RC2_6_9 | 600 | 9,436.0 | **6.89%** | 11.46% |
| RC2_6_10 | 600 | 8,974.7 | **5.94%** | 14.76% |
| C1_8_1 | 800 | 25,156.9 | **0.01%** | 3.34% |
| C1_8_2 | 800 | 24,974.1 | **0.35%** | 9.21% |
| C1_8_3 | 800 | 24,156.1 | **3.21%** | 15.67% |
| C1_8_4 | 800 | 23,797.3 | **2.95%** | 13.60% |
| C1_8_5 | 800 | 25,138.6 | **0.00%** | 7.13% |
| C1_8_6 | 800 | 25,133.3 | **0.01%** | 9.50% |
| C1_8_7 | 800 | 25,127.3 | **0.02%** | 12.89% |
| C1_8_8 | 800 | 24,809.7 | **1.12%** | 15.70% |
| C1_8_9 | 800 | 24,200.4 | **2.89%** | 13.47% |
| C1_8_10 | 800 | 24,026.7 | **2.80%** | 16.15% |
| C2_8_1 | 800 | 11,631.9 | **6.88%** | 8.29% |
| C2_8_2 | 800 | 11,394.5 | **8.22%** | 18.89% |
| C2_8_3 | 800 | 11,138.1 | **11.00%** | 15.75% |
| C2_8_4 | 800 | 10,650.0 | **11.40%** | 20.12% |
| C2_8_5 | 800 | 11,395.6 | **9.75%** | 16.78% |
| C2_8_6 | 800 | 11,316.3 | **8.45%** | 24.28% |
| C2_8_7 | 800 | 11,332.9 | **9.30%** | 19.97% |
| C2_8_8 | 800 | 11,133.9 | **12.34%** | 21.34% |
| C2_8_9 | 800 | 11,140.4 | **16.14%** | 20.95% |
| C2_8_10 | 800 | 10,946.0 | **12.46%** | 18.02% |
| R1_8_1 | 800 | 36,345.0 | **4.96%** | 9.44% |
| R1_8_2 | 800 | 32,277.6 | **4.83%** | 13.45% |
| R1_8_3 | 800 | 29,304.5 | **4.95%** | 15.08% |
| R1_8_4 | 800 | 27,734.7 | **2.90%** | 18.68% |
| R1_8_5 | 800 | 33,494.2 | **4.42%** | 11.08% |
| R1_8_6 | 800 | 30,872.4 | **4.36%** | 18.95% |
| R1_8_7 | 800 | 28,789.0 | **5.45%** | 18.66% |
| R1_8_8 | 800 | 27,609.4 | **3.87%** | 16.24% |
| R1_8_9 | 800 | 32,257.3 | **4.47%** | 13.52% |
| R1_8_10 | 800 | 30,918.4 | **5.13%** | 16.46% |
| R2_8_1 | 800 | 24,969.8 | **5.43%** | 7.95% |
| R2_8_2 | 800 | 21,312.2 | **6.09%** | 7.81% |
| R2_8_3 | 800 | 17,234.8 | **6.77%** | 11.51% |
| R2_8_4 | 800 | 13,160.8 | **9.83%** | 13.27% |
| R2_8_5 | 800 | 22,801.6 | **5.26%** | 10.09% |
| R2_8_6 | 800 | 19,740.5 | **5.93%** | 10.34% |
| R2_8_7 | 800 | 16,357.5 | **5.83%** | 13.24% |
| R2_8_8 | 800 | 12,611.7 | **7.81%** | 24.23% |
| R2_8_9 | 800 | 21,282.7 | **7.20%** | 13.94% |
| R2_8_10 | 800 | 19,984.8 | **7.40%** | 13.04% |
| RC1_8_1 | 800 | 29,978.9 | **4.52%** | 11.41% |
| RC1_8_2 | 800 | 28,290.1 | **6.07%** | 14.98% |
| RC1_8_3 | 800 | 27,447.7 | **3.72%** | 16.53% |
| RC1_8_4 | 800 | 26,557.2 | **3.11%** | 13.49% |
| RC1_8_5 | 800 | 29,219.9 | **4.71%** | 13.44% |
| RC1_8_6 | 800 | 29,194.2 | **5.37%** | 12.55% |
| RC1_8_7 | 800 | 28,788.6 | **4.29%** | 15.65% |
| RC1_8_8 | 800 | 28,418.1 | **4.88%** | 13.45% |
| RC1_8_9 | 800 | 28,347.1 | **4.45%** | 12.18% |
| RC1_8_10 | 800 | 28,168.5 | **3.75%** | 14.29% |
| RC2_8_1 | 800 | 19,201.3 | **6.83%** | 7.09% |
| RC2_8_2 | 800 | 16,709.5 | **8.15%** | 10.06% |
| RC2_8_3 | 800 | 14,013.6 | **7.53%** | 15.49% |
| RC2_8_4 | 800 | 10,969.4 | **9.66%** | 16.98% |
| RC2_8_5 | 800 | 17,466.1 | **8.02%** | 8.60% |
| RC2_8_6 | 800 | 17,195.1 | **8.67%** | 11.68% |
| RC2_8_7 | 800 | 16,362.2 | **5.90%** | 10.84% |
| RC2_8_8 | 800 | 15,528.8 | **7.16%** | 10.69% |
| RC2_8_9 | 800 | 15,183.0 | **8.69%** | 15.92% |
| RC2_8_10 | 800 | 14,370.9 | **13.25%** | 16.02% |
| C1_10_1 | 1000 | 42,444.8 | **0.01%** | 7.85% |
| C1_10_2 | 1000 | 41,337.8 | **2.86%** | 13.44% |
| C1_10_3 | 1000 | 40,060.0 | **4.01%** | 15.34% |
| C1_10_4 | 1000 | 39,434.1 | **4.28%** | 15.45% |
| C1_10_5 | 1000 | 42,434.8 | **0.01%** | 3.96% |
| C1_10_6 | 1000 | 42,437.0 | **0.00%** | 9.01% |
| C1_10_7 | 1000 | 42,420.4 | **0.02%** | 9.26% |
| C1_10_8 | 1000 | 41,648.0 | **1.74%** | 13.66% |
| C1_10_9 | 1000 | 40,288.4 | **5.06%** | 13.88% |
| C1_10_10 | 1000 | 39,816.8 | **4.54%** | 14.68% |
| C2_10_1 | 1000 | 16,841.1 | **4.87%** | 44.20% |
| C2_10_2 | 1000 | 16,462.6 | **11.10%** | 54.39% |
| C2_10_3 | 1000 | 16,036.5 | **16.52%** | 54.59% |
| C2_10_4 | 1000 | 15,459.5 | **12.53%** | 35.86% |
| C2_10_5 | 1000 | 16,521.3 | **11.61%** | 37.26% |
| C2_10_6 | 1000 | 16,290.7 | **10.15%** | 38.78% |
| C2_10_7 | 1000 | 16,378.4 | **7.03%** | 36.59% |
| C2_10_8 | 1000 | 16,029.1 | **8.66%** | 30.01% |
| C2_10_9 | 1000 | 16,075.4 | **12.84%** | 35.61% |
| C2_10_10 | 1000 | 15,728.6 | **19.53%** | 25.68% |
| R1_10_1 | 1000 | 53,026.1 | **7.15%** | 12.02% |
| R1_10_2 | 1000 | 48,261.6 | **6.22%** | 16.00% |
| R1_10_3 | 1000 | 44,673.3 | **5.63%** | 19.69% |
| R1_10_4 | 1000 | 42,440.7 | **2.94%** | 16.22% |
| R1_10_5 | 1000 | 50,406.7 | **5.42%** | 13.41% |
| R1_10_6 | 1000 | 46,928.2 | **5.91%** | 18.05% |
| R1_10_7 | 1000 | 43,997.4 | **4.81%** | 17.49% |
| R1_10_8 | 1000 | 42,279.3 | **3.33%** | 13.58% |
| R1_10_9 | 1000 | 49,162.8 | **4.81%** | 12.91% |
| R1_10_10 | 1000 | 47,364.6 | **5.64%** | 15.55% |
| R2_10_1 | 1000 | 36,881.0 | **5.92%** | 17.26% |
| R2_10_2 | 1000 | 31,241.9 | **6.58%** | 38.04% |
| R2_10_3 | 1000 | 24,399.0 | **9.90%** | 45.06% |
| R2_10_4 | 1000 | 17,811.4 | **11.93%** | 36.98% |
| R2_10_5 | 1000 | 34,132.8 | **5.75%** | 24.78% |
| R2_10_6 | 1000 | 29,124.7 | **9.84%** | 43.06% |
| R2_10_7 | 1000 | 23,102.2 | **9.72%** | 48.62% |
| R2_10_8 | 1000 | 17,403.7 | **11.68%** | 33.51% |
| R2_10_9 | 1000 | 31,990.6 | **8.50%** | 25.17% |
| R2_10_10 | 1000 | 29,840.5 | **9.12%** | 19.36% |
| RC1_10_1 | 1000 | 45,790.7 | **6.01%** | 13.55% |
| RC1_10_2 | 1000 | 43,678.3 | **5.26%** | 17.00% |
| RC1_10_3 | 1000 | 42,121.9 | **4.27%** | 15.52% |
| RC1_10_4 | 1000 | 41,357.4 | **3.44%** | 13.47% |
| RC1_10_5 | 1000 | 45,028.1 | **5.71%** | 13.35% |
| RC1_10_6 | 1000 | 44,898.2 | **5.08%** | 13.18% |
| RC1_10_7 | 1000 | 44,409.0 | **4.67%** | 15.14% |
| RC1_10_8 | 1000 | 43,916.5 | **4.54%** | 16.82% |
| RC1_10_9 | 1000 | 43,858.0 | **4.22%** | 13.60% |
| RC1_10_10 | 1000 | 43,533.7 | **4.23%** | 15.37% |
| RC2_10_1 | 1000 | 28,122.6 | **8.83%** | 24.97% |
| RC2_10_2 | 1000 | 24,248.6 | **9.13%** | 26.56% |
| RC2_10_3 | 1000 | 19,618.1 | **10.03%** | 43.85% |
| RC2_10_4 | 1000 | 15,654.7 | **13.80%** | 50.76% |
| RC2_10_5 | 1000 | 25,797.5 | **9.67%** | 23.37% |
| RC2_10_6 | 1000 | 25,782.5 | **10.80%** | 20.33% |
| RC2_10_7 | 1000 | 24,391.4 | **11.28%** | 23.19% |
| RC2_10_8 | 1000 | 23,279.8 | **9.05%** | 18.39% |
| RC2_10_9 | 1000 | 22,731.6 | **11.61%** | 15.73% |
| RC2_10_10 | 1000 | 21,731.2 | **11.52%** | 18.60% |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores), 30 s per run, seed 0, single-threaded, 4 runs side by side. Single runs — a snapshot, not a statistical study.
<!-- vrptw:end -->

<!-- budgets:start -->
## Results: time budgets

### CVRPLIB Set X: gap to the best known by time budget

100 instances. Gap = (distance − best known) / best known, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 100/100 | 1.64% | 1.51% | 1/100 | 27/100 | 69/100 |
| 60 s | 100/100 | 1.30% | 1.14% | 1/100 | 40/100 | 80/100 |
| 300 s | 100/100 | 1.08% | 0.99% | 1/100 | 51/100 | 88/100 |

| Customers | Instances | 10 s | 60 s | 300 s |
| --- | ---: | ---: | ---: | ---: |
| 100-200 | 22 | 1.05% | 0.82% | 0.61% |
| 200-400 | 36 | 1.52% | 1.23% | 1.03% |
| 400-600 | 19 | 1.79% | 1.29% | 1.09% |
| 600-800 | 12 | 2.34% | 1.94% | 1.74% |
| 800-1000 | 11 | 2.20% | 1.80% | 1.45% |

Between budgets, same seed: from 10 s to 60 s 88 instances ended better and 0 worse; from 60 s to 300 s 81 instances ended better and 0 worse.

**Spread over seeds** (0, 1 and 2) on 10 of the instances: mean gap over the seeds (best – worst).

| Instance | Size | 10 s | 60 s | 300 s |
| --- | --- | ---: | ---: | ---: |
| X-n101-k25 | 100 customers | 0.18% (0.07 – 0.25) | 0.16% (0.02 – 0.25) | 0.16% (0.00 – 0.25) |
| X-n200-k36 | 199 customers | 2.07% (1.95 – 2.14) | 1.67% (1.07 – 1.99) | 1.13% (0.58 – 1.98) |
| X-n204-k19 | 203 customers | 1.31% (0.88 – 1.69) | 0.96% (0.85 – 1.16) | 0.96% (0.85 – 1.16) |
| X-n393-k38 | 392 customers | 1.82% (1.61 – 1.96) | 1.72% (1.57 – 1.90) | 1.41% (1.31 – 1.58) |
| X-n401-k29 | 400 customers | 1.62% (1.28 – 1.84) | 1.37% (1.17 – 1.64) | 1.22% (1.15 – 1.31) |
| X-n599-k92 | 598 customers | 1.63% (1.38 – 1.97) | 1.23% (1.18 – 1.29) | 1.04% (0.86 – 1.16) |
| X-n613-k62 | 612 customers | 2.21% (2.06 – 2.40) | 1.87% (1.69 – 2.15) | 1.70% (1.65 – 1.77) |
| X-n783-k48 | 782 customers | 3.02% (2.70 – 3.34) | 2.51% (2.18 – 2.95) | 2.17% (1.88 – 2.45) |
| X-n801-k40 | 800 customers | 1.87% (1.61 – 2.03) | 1.53% (1.46 – 1.61) | 1.30% (1.19 – 1.36) |
| X-n1001-k43 | 1000 customers | 3.85% (3.45 – 4.12) | 3.27% (2.97 – 3.63) | 2.77% (2.59 – 2.95) |

The gap of the worst seed exceeds that of the best by 0.47 points at 10 s, 0.44 points at 60 s and 0.39 points at 300 s on average.

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores) with optimaru 0.22.0: the engine alone, single-threaded, one run per instance and budget (seed 0), at most 8 runs side by side. One seed per row — a snapshot, not a statistical study.

### Solomon VRPTW (100 customers): gap to the best known by time budget

56 instances. Gap = (distance − best known) / best known, DIMACS convention, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 56/56 | 0.82% | 0.46% | 21/56 | 36/56 | 48/56 |
| 60 s | 56/56 | 0.61% | 0.08% | 25/56 | 41/56 | 50/56 |

| Class | Instances | 10 s | 60 s |
| --- | ---: | ---: | ---: |
| C1 | 9 | 0.00% | 0.00% |
| C2 | 8 | 0.00% | 0.00% |
| R1 | 12 | 0.61% | 0.56% |
| R2 | 11 | 1.37% | 1.00% |
| RC1 | 8 | 1.67% | 0.81% |
| RC2 | 8 | 1.29% | 1.24% |

Between budgets, same seed: from 10 s to 60 s 15 instances ended better and 0 worse.

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores) with optimaru 0.22.0: the engine alone, single-threaded, one run per instance and budget (seed 0), at most 8 runs side by side. One seed per row — a snapshot, not a statistical study.

### Gehring & Homberger VRPTW (200 to 1000 customers): gap to the best known by time budget

300 instances. Gap = (distance − best known) / best known, DIMACS convention, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 300/300 | 5.21% | 4.71% | 16/300 | 40/300 | 61/300 |
| 60 s | 300/300 | 4.39% | 3.95% | 17/300 | 47/300 | 79/300 |

| Customers | Instances | 10 s | 60 s |
| --- | ---: | ---: | ---: |
| 200 | 60 | 1.77% | 1.40% |
| 400 | 60 | 4.12% | 3.39% |
| 600 | 60 | 5.58% | 4.65% |
| 800 | 60 | 6.61% | 5.79% |
| 1000 | 60 | 7.96% | 6.74% |

Between budgets, same seed: from 10 s to 60 s 252 instances ended better and 0 worse.

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores) with optimaru 0.22.0: the engine alone, single-threaded, one run per instance and budget (seed 0), at most 8 runs side by side. One seed per row — a snapshot, not a statistical study.
<!-- budgets:end -->
