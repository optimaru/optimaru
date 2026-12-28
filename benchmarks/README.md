# Benchmarks

Reproducible comparisons of the engine's use cases against other open-source
solvers. The competing solvers live only here, never in the `optimaru` package.
Instance data is generated deterministically or downloaded on demand
(checksum-verified, kept out of Git), and every returned solution is rescored
by the use case's own evaluator; a solver's self-reported objective is never
taken as the result.

| Benchmark | Compared against | Instances |
| --- | --- | --- |
| [vehicle-routing](vehicle-routing) | OR-Tools Routing | CVRPLIB Set X (100), Augerat Set A (27); VRPTW: Solomon (56), Gehring & Homberger, 200 to 1000 customers (300) |
| [school-timetabling](school-timetabling) | OR-Tools CP-SAT | generated schools, 3 to 60 classes (20) |
| [pickup-delivery](pickup-delivery) | OR-Tools CP-SAT | Li & Lim PDPTW, 100 customers (56) + generated, 10 to 200 requests (20) |
| [project-job-scheduling](project-job-scheduling) | OR-Tools CP-SAT | RG30 RCPSP Pat1–Pat5 (Patterson format) and generated instances of that shape (20) + a generated ladder, 5 sizes (20) |
| [bin-packing](bin-packing) | OR-Tools CP-SAT | Falkenauer u/t (OR-Library), three per class |
| [quadratic-assignment](quadratic-assignment) | OR-Tools CP-SAT | QAPLIB, 30–50 facilities (33, engine only) + generated, 6 to 25 facilities (20) |
| [assembly-line-balancing](assembly-line-balancing) | OR-Tools CP-SAT | SALBP-1 (Otto et al.), five per data set |
| [bed-allocation](bed-allocation) | OR-Tools CP-SAT | generated, 5 sizes (20) |
| [box-sizing](box-sizing) | OR-Tools CP-SAT | the demo instance + generated, 5 sizes (20) |
| [conference-scheduling](conference-scheduling) | OR-Tools CP-SAT | the demo conference + generated, 2 to 5 days (20) |
| [container-loading](container-loading) | OR-Tools CP-SAT (free placement) | generated with a known optimum, 5 to 500 items (20) |
| [employee-scheduling](employee-scheduling) | OR-Tools CP-SAT | seeded demo (generated), 5 sizes (20) |
| [facility-location](facility-location) | OR-Tools CP-SAT | generated, 5 sizes (20) |
| [flight-crew-scheduling](flight-crew-scheduling) | OR-Tools CP-SAT | generated, 5 sizes (20) |
| [food-packaging](food-packaging) | OR-Tools CP-SAT | the demo plant at 20 sizes |
| [knapsack](knapsack) | OR-Tools CP-SAT | generated, 50 to 5000 items (20) |
| [maintenance-scheduling](maintenance-scheduling) | OR-Tools CP-SAT | the two demo instances + generated, 4 sizes (20) |
| [max-cut](max-cut) | OR-Tools CP-SAT | generated, 30 to 1600 vertices (20) |
| [meeting-scheduling](meeting-scheduling) | OR-Tools CP-SAT | the demo instance + generated, 4 sizes (20) |
| [order-picking](order-picking) | OR-Tools CP-SAT | generated, 5 sizes (20) |
| [semiconductor-scheduling](semiconductor-scheduling) | OR-Tools CP-SAT | generated, 6 to 48 lots (20) |
| [sports-league-scheduling](sports-league-scheduling) | OR-Tools CP-SAT | the demo league + generated, 6 to 18 teams (20) |
| [task-assigning](task-assigning) | OR-Tools CP-SAT | the demo instance + generated, 4 sizes (20) |
| [tournament-scheduling](tournament-scheduling) | OR-Tools CP-SAT | generated, 6 sizes (20) |

The CP-SAT models come from
[external-solver](https://github.com/optimaru/external-solver), installed from
its GitHub release tag (`external_solver.<subpackage>`); the models and their
own tests live there. Four benchmarks are set up differently: school-timetabling
keeps its CP-SAT model (`teacher_scheduling`) and its parity test in
[`school-timetabling/cpsat`](school-timetabling/cpsat), the project that also holds its
comparison (`school_timetabling_cpsat`, `school-timetabling-compare`, rescored by the model's
own `validate.py` through `school_timetabling_cpsat.validator`, and two more tracks of its own:
`school-timetabling-quickstart-compare` and `school-timetabling-partial-compare`), box-sizing keeps its
model (`box_sizing_cpsat.model`) and the model's tests in [`box-sizing/cpsat`](box-sizing/cpsat)
and does not install external-solver; container-loading keeps its CP-SAT model in
[`container-loading/cpsat`](container-loading/cpsat) (`container_loading_cpsat.model`) and does
not install it either: that model places items freely where the engine decodes loading
orders, so the comparison scores both answers from where the items stand
(`container_loading_cpsat.evaluator`); and vehicle-routing is
the single `uv` project [`vehicle-routing`](vehicle-routing), which runs the
OR-Tools Routing solver. Every other comparison is a `uv` project in
`benchmarks/<slug>/cpsat` that installs `optimaru` from this checkout (an
editable path dependency, `optimaru = { path = "../../.." }`), so a run always
measures the engine in this checkout. external-solver's pin on the published
release is overridden (`override-dependencies`), so external-solver builds and
scores with the same `optimaru.<subpackage>` modules. Importing the project's
package calls `cpsat_plugins.checkout.use_checkout_engine`, which fails fast if
`optimaru.<subpackage>` comes from anywhere else and removes `OPTIMARU_API_KEY` from the
environment (with a key the engine would solve on the optimaru API; a benchmark measures
this machine, and the vehicle routing harness does the same). `OPTIMARU_USE_CASES=<subpackage>`
before `uv sync` builds only that extension. [`cpsat-common`](cpsat-common) holds
that check, the comparison runner (`run_cli`) and the results file of the
public-instance runners (`write_results`). To pick up a new external-solver release,
bump the `tag` in each project's `[tool.uv.sources]` and run `uv lock`.

The five use cases that also run on public instance sets (pickup & delivery,
project-job scheduling, bin packing, quadratic assignment, assembly-line
balancing) have the runner in the same package, `<use case>_cpsat/public_benchmark.py`,
run as `uv run <slug>-public-bench` from `benchmarks/<slug>/cpsat`. It downloads its
archive on demand, checks it against pinned SHA-256 checksums and caches it in the
package's `.cache/` (ignored by git); `--json` prints the results for the publisher.
Its protocol and results are in `cpsat/PUBLIC_BENCHMARKS.md` (bin packing's in its
README).

Four use cases (bed allocation, conference scheduling, meeting scheduling, school
timetabling) also have an engine-only C++ bench for tuning runs,
`benchmarks/<slug>/cpp/<ns>_quality_bench.cpp`. The use case's `CMakeLists.txt` builds it
(`cmake --build build --target <ns>_quality_bench`, binary in `build/<use case>/`); its
arguments are in the comment at the top of the file. A C++ bench generates no data: every
instance is built in Python and written to a plain token file the bench reads, so a tuning
run solves the problems the comparison solves and an instance is the same on every
platform. `benchmarks/<slug>/dump_instances.py` writes the comparison's instances for bed
allocation, conference scheduling and meeting scheduling (the file format is in its
docstring; conference and meeting scheduling's also prints the score of a fixed assignment,
which `<ns>_quality_bench crosscheck <file>` reproduces, and CI compares the two on every
instance with the script's `--check` whenever that benchmark job runs its tests); school timetabling's track-1 generator,
`school_timetabling_cpsat/gen_quickstart.py`, writes its own.

A CP-SAT constraint is a plugin that subclasses the use case's own constraint
spec (`<Subject>Cost`), so both solvers take the same selection: the same
names and the same five knobs, `weight` / `level` / `exponent` / `offset` /
`clip`. The plugin declares no defaults; its level, weight, `level_flippable`
and `reward` come from the domain's `constraint_info()`, so the two solvers
cannot disagree on a default. `level="soft"` demotes a hard or medium
constraint to soft on both paths. A constraint picked several times adds one
set of terms per pick, each with its own knobs, and the per-pick costs are
keyed `name`, `name#2`, ... as in the engine. CP-SAT accepts only `exponent=1`,
integral weights and integral offsets, and some constraints are structural in a
CP-SAT model (enforced by its variables, so `level="soft"` is refused there;
school-timetabling, pickup-delivery and semiconductor-scheduling have such
constraints). As in the engine, `clip=False` with a non-zero offset is refused
on hard, and on medium where it counts toward the hard score (task assigning),
with the engine's message, when the objective is built: hard 0 must mean no
violation. Each benchmark's README (or `cpsat/README.md`) lists its own
limits, including the plugins that refuse an offset.

## Instances of the generated comparisons

Every comparison runs a ladder of 20 instances of growing size. The smallest
are ones both solvers finish; on the largest the exact model often returns
nothing within the budget, which the results show as "no solution in time".
Where a use case ships a demo instance it is one rung, and the others come
from a seeded generator in its `benchmark.py`. Most ladders have a few sizes
with several instances each, drawn with different seeds of the generator: the
first instance of a size has the size's name (`medium`) and the others are
numbered from 2 (`medium-2`, `medium-3`); `cpsat_plugins.benchmark.seeded`
builds a ladder from such a list. Food packaging's generator has no seed, so
its ladder is 20 plants of different sizes. `--instance NAME` (repeatable) picks rungs,
and `--solver engine` or `--solver cp-sat` runs one solver only, which lets
the single-threaded engine runs and the CP-SAT runs be measured side by side.
The publisher joins the JSON of the two runs (`compare/<slug>.engine.json` and
`compare/<slug>.cp-sat.json`) into the comparison after checking that they are
of the same instances, budget and seed; it refuses a comparison that lacks a
run of either solver.

## How a CP-SAT run is timed

A CP-SAT run gets the budget as its time limit, which CP-SAT counts from the
start of the search, so building the model comes on top. The comparison runner
stops the run as a whole, model construction included, 60 s past the budget
(`--cpsat-grace`; 90 s of wall clock at a 30 s budget). A run stopped there,
and a run whose search ends without a solution, is reported as "no solution
in time". The public-instance runners have no such stop.

Where the score levels of an instance do not fit one 64-bit objective, the
reference model minimises them one after another, hard first, and gives each
level an equal share of the time that is left (`ObjectiveBuilder.solve` in
external-solver). The first level has no solution to fall back on: when its
share ends without one it keeps the time that is left and stops at the first
solution it finds, so such a run ends without a solution only when the whole
budget passed without one. A later level that finds nothing in its share
returns the solution of the level before it. Food packaging and tournament
scheduling are solved this way on every instance of their ladders, conference
scheduling on every instance but the smallest, task assigning on every instance
but the five of the smallest size, and meeting scheduling on every instance but
two of the smallest (whether the levels fit one objective depends on an
instance's bounds, not on its size alone). Of the 37 rows without a CP-SAT
solution in those five tables, four are runs whose first level found nothing
in the whole budget: four plants of food packaging, from 5 lines / 75 jobs to
6 lines / 120 jobs. The other 33 are runs the runner stopped 60 s past the
budget, with the model still being built or the search still running (on the
16-meeting instances of meeting scheduling, building the model alone takes
about a minute). All shares come from one clock: it
starts with the first level and keeps running between levels, while each
level's solution is written into the model as the next level's hint. A row
that this split shapes stays in its table, with a note beside it (five plants
of food packaging), and is not left out.
(Before external-solver `v0.2.2` a first level without a solution ended the
run at its share; two rungs were left out of the ladders for that reason, and
both are back.)

The `<slug>-compare` commands in the READMEs use `--seconds 10` for a quick
check, and the public-instance runners show their own budgets. Every results
block, `RESULTS.md` and `PUBLIC_BENCHMARKS.md` state the budget it was measured with (30 s per solver
and instance for most); pass that `--seconds` to reproduce it.

## Gap to the best known by time budget

How close the engine comes to the best-known solutions of public instance sets, and how that
moves with the time it gets: the engine alone, on its default settings and one thread, at 10 s
and 60 s per instance, and at 300 s as well on CVRPLIB Set X. No other solver is run for these
tables. The gap is (value − best known) / best known, averaged over the runs with a complete plan;
"within 1%" counts all runs, so a run without a complete plan counts against it. Each set's
README has the full tables: the median, the runs at the best known and within 2%, and the mean
gap by size or class where the set has them.

- **One seed per instance and budget** (seed 0; the bin packing, QAPLIB and SALBP runners'
  default, 1): a row is one run, not an average. To show how far one run moves, ten Set X
  instances (two per size bucket) are also run with seeds 1 and 2 at every budget; the vehicle
  routing README has that spread.
- **Distances** are the ones the best-known solutions are listed under: on CVRPLIB Set X the
  rounded integer Euclidean distance of CVRPLIB, on Solomon and Gehring & Homberger the DIMACS
  convention (distance alone, every distance truncated to one decimal). Li & Lim is the exception:
  its best-known solutions rank fewest vehicles first on unrounded distances, while the harness
  rounds each leg to a tenth and puts no price on a vehicle, so a gap there compares distances of
  plans that may differ in vehicles, and can be negative.
- **References**: CVRPLIB's best-known solutions (read at the commit `vrptw.MIRROR_COMMIT` pins for
  VRPTW, from the catalog mirror for Set X), SINTEF's Li & Lim table, OR-Library's best-known bin
  counts for Falkenauer, the QAPLIB solution files and the SALBP archive's upper bounds (an engine
  plan below one has a negative gap).
- **Left out**: Augerat Set A (27 small instances, most at their optimum within 30 s already) and
  RG30, whose runner carries no reference makespans. The generated comparisons have no best known.

The runs are made on one machine with at most eight single-threaded runs side by side, and the
measuring session's own other work (builds, tests) kept to the efficiency cores (`taskpolicy -b`);
every table states the machine, the engine and how many runs shared it. The tables below were
measured on 2026-12-27 from 03:54 to 07:39 KST on optimaru 0.22.0 (the wheel from PyPI): the
vehicle routing sets in lanes of four runs, two lanes at once (the seed spread two runs per seed,
side by side), then the public sets of pickup and delivery, bin packing, QAPLIB and SALBP. The
one-minute load average had a median of 11 and a peak of 20 (16 cores), every run used its whole
budget, and the machine did not sleep. Set X's 30 s table in the vehicle routing README, from the
same night, has a mean gap of 1.42%, between this table's 10 s and 60 s rows.

<!-- budgets:start -->
| Set | Instances | 10 s: mean gap · within 1% | 60 s: mean gap · within 1% | 300 s: mean gap · within 1% |
| --- | ---: | ---: | ---: | ---: |
| [CVRPLIB Set X](vehicle-routing/README.md) | 100 | 1.64% · 27% | 1.30% · 40% | 1.08% · 51% |
| [Solomon VRPTW (100 customers)](vehicle-routing/README.md) | 56 | 0.82% · 64% | 0.61% · 73% | not run |
| [Gehring & Homberger VRPTW (200 to 1000 customers)](vehicle-routing/README.md) | 300 | 5.21% · 13% | 4.39% · 16% | not run |
| [Li & Lim PDPTW (100 customers)](pickup-delivery/cpsat/PUBLIC_BENCHMARKS.md) | 56 | -0.71% · 96% | -0.78% · 98% | not run |
| [Falkenauer bin packing](bin-packing/README.md) | 160 | -0.04% · 100% | -0.04% · 100% | not run |
| [QAPLIB (30 to 50 facilities)](quadratic-assignment/cpsat/PUBLIC_BENCHMARKS.md) | 28 | 0.18% · 93% | 0.16% · 93% | not run |
| [SALBP-1](assembly-line-balancing/README.md) | 20 | -0.34% · 95% | -0.39% · 95% | not run |

Measured 2026-12-27 on one Apple M4 Max Mac (16 cores) with optimaru 0.22.0: the engine alone, single-threaded, one run per instance and budget, at most 8 runs side by side. Each set's README has the tables by size or class where the set has them, and the median, the runs at the best known and within 2%. Instances without a reference solution are left out (5 of QAPLIB (30 to 50 facilities)).
<!-- budgets:end -->

## Publishing results

[`scripts/local/publish_benchmarks.py`](../scripts/local/publish_benchmarks.py) writes the
results blocks of these READMEs (between `<!-- results:start -->` and
`<!-- results:end -->`, and the `budgets` blocks of the time-budget tables) and the homepage's
benchmark data from the JSON the harnesses print; its docstring lists the file each harness's
output goes in. The time-budget files (`budgets/<set>.<seconds>s.json`) are published all
together, with `--engine` naming the engine they measured and `--side-by-side` the most runs
that shared the machine at once; the homepage gets them in
`src/data/benchmarkBudgets.ts`.
A refresh may cover some data sets only: the others keep their text and their
date. When publishing new 30-second routing results, update in the repository README the rows and
run conditions of [Benchmarks](../README.md#benchmarks), the Set X sentence in the introduction and the
optimaru column of [Enterprise results](../README.md#enterprise-results) (the Enterprise column there is
copied from the homepage data). The guides in [`docs/use-cases/`](../docs/use-cases/README.md) quote the results by hand in
their benchmark paragraph.

The published numbers are single runs on one machine, one Apple M4 Max Mac (16 cores), and
every results block and homepage data set names it. The whole set was measured again there
from 2026-12-26 18:58 to 2026-12-27 10:57 KST on optimaru 0.22.0 (the wheel from PyPI) and
OR-Tools 9.15.6755, at most ten solver threads at once, with the measuring session's builds kept
to the efficiency cores (`taskpolicy -b` on macOS) and the solvers at normal priority. The
session measured the Enterprise edition too, on threads of its own beside these runs. The
generated comparisons ran first, the engine's runs in four single-threaded lanes; then one CP-SAT
job at a time (8 workers) beside the CVRPLIB Set X, Set A and engine-only Li & Lim runs (one
thread); then Gehring & Homberger and Solomon with four runs side by side (`--jobs 4`); and last
of the planned runs, with nothing of the session beside them, the time budgets above. Each phase
started only once the one-minute load average had stayed under 6 for five minutes, and the
machine did not sleep. While the solvers ran the load had a median of 12 to 13 in the first three
phases and 6 in the Solomon runs (16 cores).

Other programs used the machine between 23:08 and 23:50, and the load rose to 58. Every run
with a tenth or more of its load samples above 20 was made again from 09:02 to 10:57 (median load
8, peak 17), and the second run is the published one, whichever way it moved. The rule was fixed
before the results were compared. It covers CP-SAT on task assigning, sports league scheduling,
pickup and delivery, tournament scheduling, quadratic assignment and meeting scheduling, two Li &
Lim head-to-heads, the synthetic RCPSP set and Falkenauer bin packing. School timetabling's
track 1 and container loading's engine-only tables were not measured again and keep their dates.

How far a number repeats differs by use case. Against the tables this run replaced
(2026-12-17 on optimaru 0.19.1), with the releases up to 0.22.0 between them:

- Generated comparisons: the engine's score was the same on 258 of the 420 instances
  (21 × 20), better on 94 and worse on 68. It was the same on all 20 of box sizing, container
  loading, knapsack, quadratic assignment and tournament scheduling, on 17 to 19 of employee
  scheduling, order picking and project job scheduling, and on 5 or fewer of conference
  scheduling, maintenance scheduling, school timetabling and sports league scheduling.
  Bed allocation (4 better, 9 worse), conference scheduling (6 and 9), school timetabling (9 and
  11), semiconductor scheduling (6 and 8) and max-cut (2 and 3) got worse more often than better;
  the others that moved got better more often, among them maintenance scheduling (14 and 3), sports
  league scheduling (11 and 6) and meeting scheduling (9 and 4). CP-SAT's result was the same on 274 of them (eight workers under a time
  limit), better on 65 and worse on 81.
- Public sets: the engine repeated every row of Li & Lim (80), Falkenauer bin packing (24),
  QAPLIB (28) and RG30 (5), and 15 of 20 SALBP-1 instances (5 with fewer stations). On the
  synthetic RCPSP set 3 of 20 repeated (10 better, 7 worse).
- Vehicle routing: on CVRPLIB Set X 2 of 100 distances repeated (48 shorter, 50 longer) and the
  mean gap stayed at 1.42%; on Set A 21 of 27 repeated and the mean went from 0.14% to 0.19%. On
  Solomon it went from 0.63% to 0.70% (14 shorter, 20 longer) and on Gehring & Homberger from
  5.74% to 4.66% (210 shorter, 69 longer).
- OR-Tools Routing, the same version with the same setup, was longer on 13 of Set X, 4 of Solomon
  and 108 of Gehring & Homberger and shorter on one instance in all. That points to a busier
  machine than on 2026-12-17, which would hold back the engine's numbers too.

Bed allocation, facility location, food packaging, knapsack, maintenance
scheduling, max-cut, quadratic assignment and sports league scheduling search in
stages of growing late acceptance history, and which stage a solve reaches under
a time limit depends on the clock, so a busier machine can end such a solve in an
earlier stage. One seed says little about a change of the search.
Read a small margin in any table as noise.

