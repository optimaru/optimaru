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

The runs are made on one machine with at most four single-threaded runs side by side, and the
measuring session's own other work (builds, tests) kept to the efficiency cores (`taskpolicy -b`);
every table states the machine, the engine and how many runs shared it. The tables below were measured on 2026-12-03 on
`main` at 1122cd3 (after 0.13.0, before 0.14.0): the public sets of pickup and delivery, bin
packing, QAPLIB and SALBP from 10:52 to 12:26 KST, four lanes side by side, and the vehicle
routing sets from 15:03 to 19:54 KST (`--jobs 4`; the seed spread two runs per seed, side by
side). The machine was not idle: other sessions' builds and a virtual machine kept the one-minute
load average at a median of about 20 in the first window and 12 in the second, with peaks above
60, but every run kept a core of its own (about 95% CPU), every run used its whole budget, and
the machine did not sleep (`pmset -g log`). For comparison, Set X's 30 s table in the vehicle
routing README (measured on 0.12.1 on 2026-11-30) has a mean gap of 1.45%, between this table's
10 s and 60 s rows.

<!-- budgets:start -->
| Set | Instances | 10 s: mean gap · within 1% | 60 s: mean gap · within 1% | 300 s: mean gap · within 1% |
| --- | ---: | ---: | ---: | ---: |
| [CVRPLIB Set X](vehicle-routing/README.md) | 100 | 1.63% · 29% | 1.32% · 40% | 1.09% · 56% |
| [Solomon VRPTW (100 customers)](vehicle-routing/README.md) | 56 | 1.01% · 59% | 0.87% · 64% | not run |
| [Gehring & Homberger VRPTW (200 to 1000 customers)](vehicle-routing/README.md) | 300 | 7.79% · 11% | 5.73% · 14% | not run |
| [Li & Lim PDPTW (100 customers)](pickup-delivery/cpsat/PUBLIC_BENCHMARKS.md) | 56 | -0.69% · 95% | -0.69% · 95% | not run |
| [Falkenauer bin packing](bin-packing/README.md) | 160 | -0.03% · 100% | -0.03% · 100% | not run |
| [QAPLIB (30 to 50 facilities)](quadratic-assignment/cpsat/PUBLIC_BENCHMARKS.md) | 28 | 0.28% · 86% | 0.21% · 89% | not run |
| [SALBP-1](assembly-line-balancing/README.md) | 20 | 0.91% · 70% | 0.91% · 70% | not run |

Measured 2026-12-03 on one Apple M4 Max Mac (16 cores) with optimaru main at 1122cd3 (after 0.13.0, before 0.14.0): the engine alone, single-threaded, one run per instance and budget, at most 4 runs side by side. Each set's README has the tables by size or class where the set has them, and the median, the runs at the best known and within 2%. Instances without a reference solution are left out (5 of QAPLIB (30 to 50 facilities)).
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
date. Update the matching rows and run conditions in the
[repository README routing table](../README.md#routing-benchmarks) when publishing new
30-second routing results. The knapsack and max-cut guides also quote results by hand in
their "Latest run" lines.

The published numbers are single runs on one machine, one Apple M4 Max Mac (16 cores), and
every results block and homepage data set names it. The whole set was measured again there
from 2026-11-29 22:39 to 2026-11-30 05:12 KST, with the 0.13.0 runs of three use cases at
09:18 to 09:38 (the results blocks carry the publishing date, 2026-11-30): on optimaru
0.12.1, except the engine's runs of the use cases where 0.13.0's search change shows,
measured again on 0.13.0 once it was released during the run. #207 (a use case's move that
finds nothing hands its step to the move mix) can change the search of every use case with
moves of its own; on the benchmark instances seeded traces of the two versions differ in
pickup and delivery, bin packing, box sizing and project job scheduling, whose engine runs
(the generated tables, Li & Lim, Falkenauer, RG30 and its generated instances) are 0.13.0's.
School timetabling's ladder is 0.13.0's too (#205 changes its Python path, not its C++), and
the additions of #202 to #204 keep default solves bit for bit. Box sizing and bin packing
gave the same result on every instance on both versions; project job scheduling moved on 2
of the 20 rows of its comparison and 10 of its 20 generated RCPSP instances (4 shorter, 6
longer), and repeated RG30. The 0.13.0 runs of bin packing (both solvers of the Falkenauer
table), box sizing and project job scheduling were made later the same morning (09:18 to
09:38), at most ten threads again, with the other work on the machine moved to the
efficiency cores. One CP-SAT job at a time (8 workers) beside two single-threaded jobs, at
most ten solver threads on twelve performance cores, with builds and other work kept to the
efficiency cores (`taskpolicy -b` on macOS). In the generated comparisons that means the
engine's runs and CP-SAT's were made at the same time, not one after the other, except in
the tables whose engine column is a later 0.13.0 run (box sizing, pickup and delivery,
project job scheduling and its RG30 tables, school timetabling). Box sizing and container
loading, whose tables came with their use cases on 2026-11-28 with CP-SAT on four workers,
are now measured the same way, on eight. The VRPTW tables of vehicle routing (Solomon,
Gehring & Homberger) were measured in the same session, four single-threaded runs side by
side (`--jobs 4`), once the CP-SAT jobs had ended; Augerat Set A ran beside the Solomon
runs, and the 0.13.0 runs, two single-threaded jobs, beside the last 25 minutes of the
Gehring & Homberger runs. Augerat Set A was read from a cache filled from a mirror (each
file checked against its pinned SHA-256), as the CVRPLIB site did not answer that night. The
last runs of the night, from 04:58, were school timetabling's track 1 and container
loading's engine-only tables (where the fewest containers is known, then vehicle loads), one
after the other; track 1 and the known-optimum table ran beside the last two 0.13.0 jobs,
and the vehicle-load table ran alone.

How far a number repeats differs by use case. Against the tables this run
replaced (2026-11-24 on optimaru 0.6.0; box sizing and container loading 2026-11-28),
with nine releases between them:

- Generated comparisons: the engine's score was the same on 206 of the 380
  instances (19 × 20): on all 20 of box sizing, container loading and tournament
  scheduling, on 17 to 19 of employee scheduling, knapsack, project-job scheduling
  and quadratic assignment, on 8 to 14 of facility location, flight crew
  scheduling, max-cut, order picking and task assigning, and on 5 or fewer of bed
  allocation, conference scheduling, food packaging, maintenance scheduling,
  meeting scheduling, semiconductor scheduling and sports league scheduling. Where
  many moved they moved both ways (bed allocation 6 better and 9 worse, conference
  scheduling 10 and 9, meeting scheduling 8 and 10, sports league scheduling 11 and
  9): the changes
  since 0.6.0 (among them the move table of 0.12.1) draw other random numbers in
  those searches. The median move was under 0.5% in conference scheduling, facility
  location, food packaging and maintenance scheduling, and 2 to 3% in bed allocation,
  meeting scheduling and sports league scheduling. Semiconductor scheduling leans
  worse (5 better, 11 worse, median 1.6%), within the run-to-run spread its README
  describes. Maintenance scheduling `medium` went from `-12237soft` to `-9257soft`, and
  `large-4` from `-1291soft` to `-2270soft`. Tournament scheduling's `xlarge` reads
  `-5.164soft` where it read `-5.1640soft`: the same score, printed without the trailing zero.
- School timetabling's ladder (now published by the shared runner, with the same
  `validate.py` penalties as the track-2 harness before) moved on all 20 schools, 9
  better and 11 worse. It moves as much from run to run: the 0.12.1 run of this session
  and the 0.13.0 run in the table, of the same C++ search, split 10 and 10 as well,
  most within 6% and one school by 48%. Track 1 gave the engine 175, 345 and 678 (175,
  350 and 679 before). The pickup-delivery generated table is now published by the
  shared runner too (`r<requests>` is the old table's instance seed 0, `r<requests>-2`
  seed 1; the solver seed is now 1, where the old table used 0): on 0.13.0 the engine
  repeated every distance up to 50 requests, and from 75
  to 200 requests it was shorter on five of the six instances (by 0.04% to 0.63%) and
  0.11% longer on `r75-2`.
- Public sets: the engine's result was the same on every row of Falkenauer bin
  packing (24); on Li & Lim, measured on 0.13.0, it moved on two of the 56 whole
  instances, both for the worse: `lr202` from 3 / 1,197.4 to 4 / 1,249.7 and `lrc203` from
  3 / 1,088.5 to 4 / 1,090. The 0.12.1 run earlier in the same session gave `lrc203` the
  same 4 / 1,090 and `lr202` the old 3 / 1,197.4 (and `lrc202` 5.3 shorter than both
  tables), so only `lr202` points at 0.13.0's change. Seeded step-limited runs of all 56
  instances (3 seeds, 2M steps, 0.12.1 against 0.13.0) agreed on 159 of 168 runs, with 1,230
  against 1,232 vehicles in all; `lr202` drifts on its own (12 seeds at 5M steps: 3.08 to
  3.33 vehicles on average). On RG30 `Pat5` went from 72
  to 71; on the generated RCPSP instances 9 of 20 repeated, 6 shorter and 5 longer;
  QAPLIB repeated on 16 of 28 (mean gap 0.26% to 0.23%, worst 1.63% to 1.91%); SALBP-1
  on 17 of 20, with more stations on `instance_n=100_250` (24 to 25) and on two of the
  1000-task instances (530 to 532, 555 to 569).
- Vehicle routing moved most: on CVRPLIB Set X 1 of 100 gaps repeated and the mean
  gap went from 1.35% to 1.45% (45 shorter, 54 longer; the 100-200 bucket from 0.71%
  to 1.04%; OR-Tools repeated 86), and on Set A 23 of 27 repeated and the mean gap went
  from 0.13% to 0.11%. The VRPTW mean gaps went from 0.96% to 0.93% (engine) and stayed
  at 1.81% (OR-Tools, 53 of 56 gaps repeated) on Solomon, and went from 6.22% to 6.28%
  and 12.92% to 13.21% (201 of 300 repeated) on Gehring & Homberger, with four runs side
  by side where the tables before had two.
- CP-SAT's result was the same on 250 of the 380 generated instances (eight
  workers under a time limit; box sizing's ten moved with the change from four
  workers).

Bed allocation, facility location, food packaging, knapsack, maintenance
scheduling, max-cut, quadratic assignment and sports league scheduling search in
stages of growing late acceptance history, and which stage a solve reaches under
a time limit depends on the clock, so a busier machine can end such a solve in an
earlier stage. One seed says little about a change of the search.
Read a small margin in any table as noise.

