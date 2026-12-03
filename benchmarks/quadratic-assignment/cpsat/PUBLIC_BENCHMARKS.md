# QAPLIB benchmark snapshot

One engine process per instance. The solve budget excludes archive download
and parsing, and the solution is re-scored by
`quadratic_assignment.constraint_costs`. The best-known value of an instance is
what its QAPLIB reference permutation scores under the same evaluator, read in
whichever index convention the solution file uses (facility per location, or
location per facility). That is the value the file states, except for `kra32`,
whose file states 88900 (the value of `kra30a`) while its permutation scores
88700: `REFERENCE_ERRATA` in
[`public_benchmark.py`](quadratic_assignment_cpsat/public_benchmark.py) records it, and any other
mismatch stops the run.

<!-- results:start -->
The 33 QAPLIB instances with 30 to 50 facilities. Lower is better; the gap is to the
QAPLIB best-known value. CP-SAT runs only up to the exact-model size cap (`--exact-max-size`);
these instances are above it.

The archive has no solution file for esc32a, esc32b, esc32c, esc32d, esc32h, so they have no reference and no gap.

| Instance | Size | QAPLIB best known | optimaru engine | Gap |
| --- | ---: | ---: | ---: | ---: |
| esc32a | 32 | — | 130 | — |
| esc32b | 32 | — | 168 | — |
| esc32c | 32 | — | 642 | — |
| esc32d | 32 | — | 200 | — |
| esc32e | 32 | 2 | 2 | 0.00% |
| esc32g | 32 | 6 | 6 | 0.00% |
| esc32h | 32 | — | 438 | — |
| kra30a | 30 | 88,900 | 88,900 | 0.00% |
| kra30b | 30 | 91,420 | 91,490 | 0.08% |
| kra32 | 32 | 88,700 | 88,700 | 0.00% |
| lipa30a | 30 | 13,178 | 13,178 | 0.00% |
| lipa30b | 30 | 151,426 | 151,426 | 0.00% |
| lipa40a | 40 | 31,538 | 31,538 | 0.00% |
| lipa40b | 40 | 476,581 | 476,581 | 0.00% |
| lipa50a | 50 | 62,093 | 62,093 | 0.00% |
| lipa50b | 50 | 1,210,244 | 1,210,244 | 0.00% |
| nug30 | 30 | 6,124 | 6,124 | 0.00% |
| sko42 | 42 | 15,812 | 15,812 | 0.00% |
| sko49 | 49 | 23,386 | 23,402 | 0.07% |
| ste36a | 36 | 9,526 | 9,534 | 0.08% |
| ste36b | 36 | 15,852 | 15,852 | 0.00% |
| ste36c | 36 | 8,239,110 | 8,249,952 | 0.13% |
| tai30a | 30 | 1,818,146 | 1,829,742 | 0.64% |
| tai30b | 30 | 637,117,113 | 637,117,113 | 0.00% |
| tai35a | 35 | 2,422,002 | 2,459,492 | 1.55% |
| tai35b | 35 | 283,315,445 | 283,315,445 | 0.00% |
| tai40a | 40 | 3,139,370 | 3,199,466 | 1.91% |
| tai40b | 40 | 637,250,948 | 637,250,948 | 0.00% |
| tai50a | 50 | 4,938,796 | 5,032,454 | 1.90% |
| tai50b | 50 | 458,821,517 | 458,834,940 | 0.00% |
| tho30 | 30 | 149,936 | 149,936 | 0.00% |
| tho40 | 40 | 240,516 | 240,632 | 0.05% |
| wil50 | 50 | 48,816 | 48,824 | 0.02% |

Mean gap 0.23%, median 0.00%, worst 1.91%. Measured 2026-11-30 on one Apple M4 Max Mac (16 cores), 30 s per solver and instance, seed 1. Single runs — a snapshot, not a statistical study.
<!-- results:end -->

The table is the benchmark's whole QAPLIB selection (every instance with 30 to
50 facilities):

```sh
cd benchmarks/quadratic-assignment/cpsat && uv run quadratic-assignment-public-bench --all --seconds 30 --json
```

The CP-SAT reference is disabled by default on these instances because its
current linearization creates O(n^4) pair variables. Use `--exact-max-size N`
when measuring that model deliberately; build time is included in its result.

## Time budgets

The engine alone on the same instances at 10 s and 60 s, one run per instance and budget (the
runner's seed, 1), against the QAPLIB best-known value; the publisher reads the files from
`budgets/` (see [benchmarks/README.md](../../README.md#gap-to-the-best-known-by-time-budget)):

```sh
for s in 10 60; do
  uv run quadratic-assignment-public-bench --all --exact-max-size 0 --seconds $s --json > budgets/qaplib.${s}s.json
done
```

<!-- budgets:start -->
## Results: time budgets

### QAPLIB (30 to 50 facilities): gap to the best known by time budget

28 instances. Gap = (cost − best known) / best known, over the runs with a complete plan; the counts are of all runs. Lower is better.

| Budget | Complete | Mean gap | Median gap | At best known or better | Within 1% | Within 2% |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 s | 28/28 | 0.28% | 0.00% | 15/28 | 24/28 | 28/28 |
| 60 s | 28/28 | 0.21% | 0.00% | 19/28 | 25/28 | 28/28 |

Between budgets, same seed: from 10 s to 60 s 10 instances ended better and 0 worse.

Measured 2026-12-03 on one Apple M4 Max Mac (16 cores) with optimaru main at 1122cd3 (after 0.13.0, before 0.14.0): the engine alone, single-threaded, one run per instance and budget (seed 1), at most 4 runs side by side. 5 more instances of the run have no reference solution and no gap, so they are left out. One seed per row — a snapshot, not a statistical study.
<!-- budgets:end -->
