"""Write benchmark results into the README tables and the homepage data file.

Usage::

    python scripts/local/publish_benchmarks.py RESULTS_DIR --date 2026-11-10 \\
        --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "<the same in Korean>" \\
        [--homepage ../homepage]

RESULTS_DIR holds what the harnesses wrote. Every file is optional: a data set
whose file is missing keeps its README text and its homepage entry.

- ``compare/<slug>.json``: ``python -m <package>.benchmark --json`` of a use case, or
  ``compare/<slug>.engine.json`` and ``compare/<slug>.cp-sat.json``, its two ``--solver``
  runs, which are joined instance by instance (any other ``*.json`` in ``compare/`` is
  refused, so keep scratch files elsewhere). School timetabling's is
  ``compare/school-timetabling.json`` too (``school-timetabling-compare --json``, the
  20-school ladder; its table goes into its ``RESULTS.md``), and pickup and delivery's
  generated instances are ``compare/pickup-delivery.json`` (``pickup-delivery-compare
  --json``, the homepage data set ``pickup-delivery-synthetic``);
- ``vrp-x.json``, ``vrp-a.json``: ``python -m vrp_benchmark --series x|a --out FILE``;
- ``vrptw-solomon.json``, ``vrptw-homberger.json``:
  ``python -m vrp_benchmark --series solomon|homberger --out FILE`` (their own results block
  in the vehicle-routing README, ``vrptw``, so they can be measured apart from the CVRP sets;
  the two are published together, as they share that block);
- ``pdp-li-lim.json``: ``pickup-delivery-public-bench --json`` (the lists of several runs
  concatenated);
- ``rcpsp.json``: ``project-job-scheduling-public-bench --all --json``, and
  ``rcpsp-synthetic.json``: its ``--synthetic N --synthetic-seeds ... --json`` (the generated
  instances are a second table of the same README block, so they are published with ``rcpsp.json``,
  and the homepage data set ``rcpsp-synthetic`` of kind generated);
- ``bpp.json``: ``bin-packing-public-bench --json``;
- ``qaplib.json``: ``quadratic-assignment-public-bench --all --json``;
- ``salbp-<data set>.json``:
  ``assembly-line-balancing-public-bench --dataset <data set> --json``;
- ``budgets/<set>.<seconds>s.json``: the engine alone on a public set at one time budget, for the
  tables of the gap to the best known by budget (``BUDGET_SETS``; every set at once, as the summary
  in ``benchmarks/README.md`` holds them all): ``vrp-x``, ``vrptw-solomon`` and ``vrptw-homberger``
  (``python -m vrp_benchmark --backend engine --out FILE``), ``pdp-li-lim``
  (``pickup-delivery-public-bench --all --backend engine --out FILE``), ``bpp``, ``qaplib`` and
  ``salbp`` (their runners' ``--exact-max-size 0 --json``; SALBP's data sets concatenated into one
  list). ``budgets/<set>.<seconds>s.seed<N>.json`` are runs of some of the same instances with
  another seed, published as the spread over seeds. ``--engine`` names the engine they measured and
  ``--side-by-side`` the most of their runs that shared the machine at once.

``--machine`` / ``--machine-ko`` name the machine of every file in RESULTS_DIR: each data set
built from it is published as measured there. Put only one machine's results in a directory, and
publish the results of another machine in a run of their own.

``--seconds`` and ``--workers`` are what the harnesses were run with: the tables state
them, and a result that records another budget or worker count is refused. Which instances
a table holds, and up to which size CP-SAT was run, is read from the results.

Every README results block between ``<!-- results:start -->`` and ``<!-- results:end -->``
of a data set with results is regenerated. The homepage file (``src/data/benchmarks.ts``)
holds one entry per data set; its prose lives in the homepage repository.

The package ``publishing/`` beside this script has the tables and the homepage entries, a module
for each kind of result.
"""

import argparse
from pathlib import Path

from publishing.budgets import BUDGET_SETS, budgets_block, budgets_dataset, budgets_summary_block, load_budgets
from publishing.comparisons import (
    COMPARED,
    COMPARED_ELSEWHERE,
    HARD_IS_INCOMPLETE,
    compare_block,
    compare_dataset,
    load_compared,
    readme_of,
)
from publishing.harness_results import check_protocol, common_seed, load_results
from publishing.homepage_files import ORDER, current_datasets, write_homepage, write_homepage_budgets
from publishing.li_lim import pdp_li_lim_block, pdp_li_lim_dataset
from publishing.public_sets import (
    SALBP_SETS,
    bpp_block,
    bpp_dataset,
    qaplib_block,
    qaplib_dataset,
    rcpsp_block,
    rcpsp_dataset,
    rcpsp_synthetic_dataset,
    salbp_block,
    salbp_dataset,
)
from publishing.routing import VRPTW_SERIES, check_vrp, vrp_block, vrp_dataset, vrptw_block
from publishing.tables import BENCHMARKS, measured_footer, replace_block


def _arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("results", type=Path)
    parser.add_argument("--date", required=True)
    parser.add_argument(
        "--machine",
        required=True,
        help="English, e.g. 'one Apple M4 Max Mac (16 cores)'",
    )
    parser.add_argument("--machine-ko", required=True)
    parser.add_argument("--seconds", type=float, default=30.0)
    parser.add_argument("--workers", type=int, default=8)
    parser.add_argument("--ortools", default="9.15")
    parser.add_argument("--homepage", type=Path, default=None)
    parser.add_argument(
        "--engine",
        default=None,
        help="the engine the budgets/ files measured, e.g. 'optimaru 0.13.0 (main at 1122cd3)'; needed with budgets/",
    )
    parser.add_argument(
        "--side-by-side",
        type=int,
        default=None,
        help="the most budgets/ runs that shared the machine at once (each single-threaded), as the tables state it",
    )
    return parser.parse_args()


def _checked_budgets(args: argparse.Namespace) -> dict[str, dict]:
    """The results of budgets/, by set, with the checks that need the arguments."""
    timed = load_budgets(args.results / "budgets") if (args.results / "budgets").is_dir() else {}
    if not timed:
        return timed
    missing = [name for name in BUDGET_SETS if name not in timed]
    if missing:
        # The summary in benchmarks/README.md and the vehicle-routing block hold several sets.
        raise SystemExit(f"the budgets sets are published together; budgets/ has none of {', '.join(missing)}")
    if not args.engine:
        raise SystemExit("--engine names the engine version the budgets/ files measured")
    if args.side_by_side is None:
        raise SystemExit("--side-by-side states how many budgets/ runs shared the machine at once")
    recorded = max(
        [b["jobs"] or 1 for entry in timed.values() for b in entry["budgets"].values()]
        + [jobs for entry in timed.values() for jobs in entry.get("spread_jobs", [])]
    )
    if recorded > args.side_by_side:
        raise SystemExit(f"budgets/: a file records {recorded} runs side by side, more than --side-by-side")
    return timed


# Each of these regenerates the README blocks of its results and returns their homepage data sets.


def _publish_compared(args: argparse.Namespace) -> dict[str, dict]:
    datasets: dict[str, dict] = {}
    compare = load_compared(args.results / "compare")
    for slug in (*COMPARED, *COMPARED_ELSEWHERE):
        if slug not in compare:
            continue
        measured = [result for result in compare[slug] if "error" not in result]
        check_protocol(slug, measured, args)
        footer = (
            f"Measured {args.date} on {args.machine}, {args.seconds:g} s per solver and instance, "
            f"seed {common_seed(measured, 1)}. The engine runs single-threaded; CP-SAT uses {args.workers} workers "
            "and its budget starts once its model is built. Single runs — treat small differences as noise. "
            "How the runs were made: [benchmarks/README.md](../README.md#publishing-results)."
        )
        block = compare_block(compare[slug], footer, hard_is_incomplete=slug in HARD_IS_INCOMPLETE)
        place = COMPARED_ELSEWHERE.get(slug)
        if place is None:
            datasets[slug] = compare_dataset(slug, compare[slug], args.seconds)
            replace_block(readme_of(slug), block)
            continue
        datasets[place.dataset] = compare_dataset(slug, compare[slug], args.seconds, place.dataset)
        if not place.heading:
            block = block.removeprefix("## Results\n\n")
        replace_block(place.path, block + (f"\n\n{place.after}" if place.after else ""))
    return datasets


def _publish_cvrp(args: argparse.Namespace) -> dict[str, dict]:
    datasets: dict[str, dict] = {}
    set_x, set_a = load_results(args.results, "vrp-x.json"), load_results(args.results, "vrp-a.json")
    for name, data in (("vehicle-routing (Set X)", set_x), ("vehicle-routing (Set A)", set_a)):
        if data:
            check_vrp(name, data, args)
    if set_x or set_a:
        replace_block(BENCHMARKS / "vehicle-routing" / "README.md", vrp_block(set_x, set_a, args))
    if set_x:
        datasets["cvrplib-x"] = vrp_dataset("cvrplib-x", set_x)
    if set_a:
        datasets["cvrplib-a"] = vrp_dataset("cvrplib-a", set_a)
    return datasets


def _publish_vrptw(args: argparse.Namespace) -> dict[str, dict]:
    datasets: dict[str, dict] = {}
    vrptw = {series: load_results(args.results, f"vrptw-{series}.json") for series in VRPTW_SERIES}
    vrptw = {series: data for series, data in vrptw.items() if data}
    if vrptw and len(vrptw) < len(VRPTW_SERIES):
        # One results block holds both: publishing one alone would drop the other's tables.
        raise SystemExit("vrptw-solomon.json and vrptw-homberger.json are published together")
    for series, data in vrptw.items():
        check_vrp(f"vehicle-routing ({series})", data, args)
        if data["protocol"]["series"] != series:
            raise SystemExit(f"vrptw-{series}.json holds the {data['protocol']['series']} series")
        datasets[VRPTW_SERIES[series][0]] = vrp_dataset(VRPTW_SERIES[series][0], data)
    if vrptw:
        replace_block(BENCHMARKS / "vehicle-routing" / "README.md", vrptw_block(vrptw, args), "vrptw")
    return datasets


def _publish_li_lim(args: argparse.Namespace) -> dict[str, dict]:
    if (args.results / "pdp-synthetic.json").exists():
        raise SystemExit(
            "pdp-synthetic.json is replaced by compare/pickup-delivery.json (pickup-delivery-compare --json)"
        )
    li_lim = load_results(args.results, "pdp-li-lim.json")
    if not li_lim:
        return {}
    check_protocol("pickup-delivery (Li & Lim)", li_lim, args)
    dataset = pdp_li_lim_dataset(li_lim, args.seconds)
    replace_block(
        BENCHMARKS / "pickup-delivery" / "cpsat" / "PUBLIC_BENCHMARKS.md",
        pdp_li_lim_block(li_lim) + "\n\n" + measured_footer(args, common_seed(li_lim, 0)),
    )
    return {"li-lim-pdptw": dataset}


def _publish_rcpsp(args: argparse.Namespace) -> dict[str, dict]:
    rcpsp = load_results(args.results, "rcpsp.json")
    synthetic = load_results(args.results, "rcpsp-synthetic.json")
    if synthetic and not rcpsp:
        # One data set and one results block: the generated table alone would drop the RG30 one.
        raise SystemExit("rcpsp-synthetic.json is published together with rcpsp.json")
    if not rcpsp:
        return {}
    check_protocol("project-job-scheduling (RG30)", rcpsp, args)
    if synthetic:
        check_protocol("project-job-scheduling (generated)", synthetic, args)
    datasets = {"rg30-rcpsp": rcpsp_dataset(rcpsp, args.seconds, args.workers)}
    if synthetic:
        datasets["rcpsp-synthetic"] = rcpsp_synthetic_dataset(synthetic, args.seconds, args.workers)
    replace_block(
        BENCHMARKS / "project-job-scheduling" / "cpsat" / "PUBLIC_BENCHMARKS.md",
        rcpsp_block(rcpsp, args, synthetic),
    )
    return datasets


def _publish_bin_packing(args: argparse.Namespace) -> dict[str, dict]:
    bpp = load_results(args.results, "bpp.json")
    if not bpp:
        return {}
    check_protocol("bin-packing", bpp, args)
    dataset = bpp_dataset(bpp, args.seconds)
    replace_block(BENCHMARKS / "bin-packing" / "README.md", bpp_block(bpp, args))
    return {"falkenauer-bin-packing": dataset}


def _publish_qaplib(args: argparse.Namespace) -> dict[str, dict]:
    qaplib = load_results(args.results, "qaplib.json")
    if not qaplib:
        return {}
    check_protocol("quadratic-assignment (QAPLIB)", qaplib, args)
    dataset = qaplib_dataset(qaplib, args.seconds)
    body = qaplib_block(qaplib, args)
    replace_block(BENCHMARKS / "quadratic-assignment" / "README.md", "## QAPLIB\n\n" + body, "qaplib")
    replace_block(BENCHMARKS / "quadratic-assignment" / "cpsat" / "PUBLIC_BENCHMARKS.md", body)
    return {"qaplib": dataset}


def _publish_salbp(args: argparse.Namespace) -> dict[str, dict]:
    salbp = {name: load_results(args.results, f"salbp-{name}.json") for name, _ in SALBP_SETS}
    salbp = {name: results for name, results in salbp.items() if results}
    if not salbp:
        return {}
    for name, results in salbp.items():
        check_protocol(f"assembly-line-balancing ({name})", results, args)
    dataset = salbp_dataset(salbp, args.seconds)
    block = salbp_block(salbp, args)
    replace_block(BENCHMARKS / "assembly-line-balancing" / "README.md", block)
    replace_block(
        BENCHMARKS / "assembly-line-balancing" / "cpsat" / "PUBLIC_BENCHMARKS.md",
        block.removeprefix("## Results\n\n"),
    )
    return {"salbp-1": dataset}


def _publish_budgets(timed: dict[str, dict], args: argparse.Namespace) -> None:
    blocks: dict[Path, list[str]] = {}
    for name, entry in timed.items():
        blocks.setdefault(BUDGET_SETS[name].readme, []).append(budgets_block(name, entry, args))
    for path, texts in blocks.items():
        replace_block(path, "## Results: time budgets\n\n" + "\n\n".join(texts), "budgets")
    replace_block(BENCHMARKS / "README.md", budgets_summary_block(timed, args), "budgets")


def _publish_homepage(datasets: dict[str, dict], timed: dict[str, dict], args: argparse.Namespace) -> None:
    for dataset in datasets.values():
        dataset.setdefault("date", args.date)
        dataset.setdefault("seconds", int(args.seconds) if float(args.seconds).is_integer() else args.seconds)
        dataset["machine"] = {"en": args.machine, "ko": args.machine_ko}
        # Keep the key order of the TypeScript interface: the tables last.
        dataset["sections"] = dataset.pop("sections")
    target = args.homepage / "src" / "data" / "benchmarks.ts"
    merged = {**current_datasets(target), **datasets}
    ordered = [merged[slug] for slug in ORDER if slug in merged]
    ordered += [entry for slug, entry in merged.items() if slug not in ORDER]
    write_homepage(target, {"ortools": args.ortools, "workers": args.workers}, ordered)
    print(f"homepage: {len(ordered)} data sets ({len(datasets)} from this run)")
    if timed:
        write_homepage_budgets(
            args.homepage / "src" / "data" / "benchmarkBudgets.ts",
            [budgets_dataset(name, entry, args) for name, entry in timed.items()],
        )
        print(f"homepage: {len(timed)} sets run at several budgets")


def main() -> None:
    args = _arguments()
    # The budgets/ files are checked first: a refusal must leave every README as it was.
    timed = _checked_budgets(args)
    datasets: dict[str, dict] = {}
    for publish in (
        _publish_compared,
        _publish_cvrp,
        _publish_vrptw,
        _publish_li_lim,
        _publish_rcpsp,
        _publish_bin_packing,
        _publish_qaplib,
        _publish_salbp,
    ):
        datasets |= publish(args)
    for stale in ("extra.json", "timetabling.json"):
        if (args.results / stale).exists():
            raise SystemExit(
                f"{stale} is replaced by compare/school-timetabling.json (school-timetabling-compare --json)"
            )
    if timed:
        _publish_budgets(timed, args)
    if args.homepage is not None:
        _publish_homepage(datasets, timed, args)


if __name__ == "__main__":
    main()
