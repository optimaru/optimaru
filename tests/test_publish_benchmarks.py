"""scripts/local/publish_benchmarks.py: the rows and tables it derives from harness output.

The script is pure Python and reads only JSON, so these tests need no extension.
"""

import argparse
import json
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "local"))  # where the script finds its package `publishing`

import publish_benchmarks  # noqa: E402
from publishing import budgets, comparisons, harness_results, homepage_files, li_lim, public_sets, routing, tables  # noqa: E402

ARGS = argparse.Namespace(date="2026-01-02", machine="one test machine", seconds=30.0, workers=8)


def _compared(engine, cpsat, names=("hard", "soft")):
    def run(solver, score, status="FEASIBLE"):
        text = None if score is None else "/".join(f"{int(v)}{n}" for v, n in zip(score, names))
        return {
            "solver": solver,
            "score": score,
            "score_names": None if score is None else list(names),
            "score_text": text,
            "status": status,
        }

    return {
        "case": "demo-case",
        "instance": "demo",
        "size": "3 jobs",
        "runs": [run("engine", engine), run("cp-sat", cpsat, "FEASIBLE" if cpsat else "UNKNOWN")],
        "caveat": "",
    }


def test_the_script_resolves_the_repository_root() -> None:
    assert tables.ROOT == ROOT


def test_planning_row_is_decided_on_the_first_level_that_differs() -> None:
    row = comparisons.planning_row(_compared([0, -30], [-2, -10]))
    assert row["level"] == "hard" and row["best"] == ["engine"]
    assert row["cells"] == {
        "engine": {"value": 0.0, "detail": "0hard/-30soft"},
        "ortools": {"value": 2.0, "detail": "-2hard/-10soft"},
    }


def test_planning_row_of_a_tie_and_of_a_missing_solution() -> None:
    tie = comparisons.planning_row(_compared([0, -7], [0, -7]))
    assert tie["level"] == "soft" and tie["best"] == ["engine", "ortools"]
    alone = comparisons.planning_row(_compared([0, -7], None))
    assert alone["level"] == "soft" and alone["best"] == ["engine"]
    assert alone["cells"]["ortools"] == {"value": None, "status": "no solution"}


def test_planning_row_of_a_run_refused_as_too_large() -> None:
    result = _compared([0, -7], None)
    result["runs"][1]["status"] = "TOO_LARGE"
    row = comparisons.planning_row(result)
    assert row["cells"]["ortools"] == {"value": None, "status": "not run"}
    assert row["best"] == []
    # The README table says so too, and bolds no winner.
    block = comparisons.compare_block([result], "footer")
    assert "| 0hard/-7soft | not run (size cap) |" in block


def test_planning_row_with_requests_left_unserved() -> None:
    # Pickup and delivery: the hard level counts requests left out, so such a plan is incomplete
    # and the row is decided on the distance of the complete one.
    row = comparisons.planning_row(_compared([0, -900], [-31, -500]), hard_is_incomplete=True)
    assert row["level"] == "soft" and row["best"] == ["engine"]
    assert row["cells"] == {
        "engine": {"value": 900.0, "detail": "0hard/-900soft"},
        "ortools": {"value": None, "status": "incomplete", "detail": "-31hard/-500soft"},
    }
    # An incomplete plan is never best: with no complete plan the row has none.
    assert comparisons.planning_row(_compared([-2, -900], [-31, -500]), hard_is_incomplete=True)["best"] == []
    assert comparisons.planning_row(_compared([-2, -900], None), hard_is_incomplete=True)["best"] == []
    block = comparisons.compare_block([_compared([0, -900], [-31, -500])], "footer", hard_is_incomplete=True)
    assert "| **0hard/-900soft** | -31hard/-500soft (incomplete: leaves requests unserved) |" in block
    # Elsewhere a hard penalty is a value like any other.
    assert comparisons.planning_row(_compared([0, -900], [-31, -500]))["cells"]["ortools"]["value"] == 31.0


def test_lowest_counts_only_rows_where_both_solvers_ran() -> None:
    assert harness_results.lowest({"engine": {"value": 3}, "ortools": {"value": 3}}) == ["engine", "ortools"]
    assert harness_results.lowest({"engine": {"value": 3}, "ortools": {"value": 2}}) == ["ortools"]
    # No solution in time is a loss; a solver that was not run is no comparison.
    assert harness_results.lowest({"engine": {"value": 3}, "ortools": {"value": None, "status": "no solution"}}) == [
        "engine"
    ]
    assert harness_results.lowest({"engine": {"value": 3}, "ortools": {"value": None, "status": "not run"}}) == []
    assert harness_results.lowest({"engine": {"value": 3}}) == []


def _vrp(instance, backend, customers, gap, *, unassigned=0, feasible=True, distance=1000, best=990):
    return {
        "instance": instance,
        "backend": backend,
        "customer_count": customers,
        "gap": gap,
        "unassigned": unassigned,
        "feasible": feasible,
        "distance": distance,
        "best_known_distance": best,
    }


def test_vrp_dataset_has_gaps_incomplete_runs_and_bucket_means() -> None:
    data = {
        "protocol": {"series": "x", "seconds": 30.0, "seed": 0},
        "results": [
            _vrp("X-n101-k25", "engine", 100, 1.004, distance=27868, best=27591),
            _vrp("X-n101-k25", "ortools", 100, None, unassigned=2),
            _vrp("X-n106-k14", "engine", 105, 2.0),
            _vrp("X-n106-k14", "ortools", 105, 1.0),
            _vrp("X-n401-k29", "engine", 400, 3.0),
            _vrp("X-n401-k29", "ortools", 400, 5.0),
        ],
    }
    dataset = routing.vrp_dataset("cvrplib-x", data)
    section = dataset["sections"][0]
    first, second, _ = section["rows"]
    assert first["size"] == "100 customers" and first["reference"] == "27,591"
    assert first["cells"]["engine"] == {"value": 1.0, "detail": "27,868"}
    assert first["cells"]["ortools"] == {"value": None, "status": "incomplete", "detail": "2 unassigned"}
    assert first["best"] == ["engine"] and second["best"] == ["ortools"]
    # 100-200: the engine's mean is over two runs, OR-Tools' over the one it completed.
    small, medium = section["chart"]
    assert small["instance"] == "100–200 customers" and small["size"] == "2 instances"
    assert small["cells"]["engine"] == {"value": 1.5, "detail": "2 of 2 complete"}
    assert small["cells"]["ortools"] == {"value": 1.0, "detail": "1 of 2 complete"}
    assert medium["instance"] == "400–600 customers"
    assert "--series x" in dataset["command"] and dataset["opponent"] == "routing"

    block = routing.vrp_block(data, None, ARGS)
    assert "| X-n101-k25 | 100 | 27,591 | **1.00%** | 2 unassigned |" in block
    assert "| 100-200 | 2 | 1.50% (2/2) | 1.00% (1/2) |" in block


def test_vrptw_rows_are_in_tenths_and_grouped_by_class_or_size() -> None:
    def run(instance, backend, cls, customers, gap, **kw):
        return _vrp(instance, backend, customers, gap, **kw) | {"scale": 10, "instance_class": cls}

    solomon = {
        "protocol": {"series": "solomon", "seconds": 30.0, "seed": 0, "jobs": 3},
        "results": [
            run("C101", "engine", "C1", 100, 0.0, distance=8273, best=8273),
            run("C101", "ortools", "C1", 100, 0.0, distance=8273, best=8273),
            run("R101", "engine", "R1", 100, 0.49, distance=16457, best=16377),
            run("R101", "ortools", "R1", 100, None, feasible=False, distance=16000, best=16377),
        ],
    }
    dataset = routing.vrp_dataset("solomon-vrptw", solomon)
    section = dataset["sections"][0]
    c101, r101 = section["rows"]
    assert c101["reference"] == "827.3" and c101["best"] == ["engine", "ortools"]
    assert r101["cells"]["engine"] == {"value": 0.49, "detail": "1,645.7"}
    assert r101["cells"]["ortools"]["status"] == "infeasible" and r101["best"] == ["engine"]
    assert [row["instance"] for row in section["chart"]] == ["C1", "R1"]
    assert dataset["command"].endswith("--series solomon --seconds 30 --jobs 3")

    homberger = {
        "protocol": {"series": "homberger", "seconds": 30.0, "seed": 0, "jobs": 3},
        "results": [run("C1_2_1", "engine", "C1", 200, 1.0), run("C1_2_1", "ortools", "C1", 200, 3.0)],
    }
    big = run("C1_10_1", "engine", "C1", 1000, 2.0)
    assert (
        routing.vrp_dataset("homberger-vrptw", {**homberger, "results": [big]})["sections"][0]["chart"][0]["instance"]
        == "1,000 customers"
    )
    chart = routing.vrp_dataset("homberger-vrptw", homberger)["sections"][0]["chart"]
    assert chart[0]["instance"] == "200 customers" and chart[0]["size"] == "1 instance"

    block = routing.vrptw_block({"solomon": solomon, "homberger": homberger}, ARGS)
    assert "| R101 | 100 | 1,637.7 | **0.49%** | infeasible |" in block
    assert "| R1 | 1 | 0.49% (1/1) | - (0/1) |" in block
    assert "| 200 | 1 | 1.00% (1/1) | 3.00% (1/1) |" in block
    assert "single-threaded, 3 runs side by side" in block
    with pytest.raises(SystemExit, match="different jobs"):
        routing.vrp_block(
            solomon | {"protocol": solomon["protocol"] | {"series": "x"}},
            solomon | {"protocol": solomon["protocol"] | {"series": "a", "jobs": 1}},
            ARGS,
        )
    with pytest.raises(SystemExit, match="different seeds"):
        routing.vrptw_block(
            {"solomon": solomon, "homberger": homberger | {"protocol": homberger["protocol"] | {"seed": 1}}}, ARGS
        )


def test_every_data_set_names_its_machine(tmp_path) -> None:
    # A file from before data sets named their machine: its one machine goes into each data set.
    target = tmp_path / "benchmarks.ts"
    old = {"slug": "qaplib", "date": "2026-01-01", "sections": []}
    homepage_files.write_homepage(target, {"ortools": "9.15", "machine": {"en": "old", "ko": "옛"}}, [old])
    kept = homepage_files.current_datasets(target)["qaplib"]
    assert kept["machine"] == {"en": "old", "ko": "옛"} and list(kept)[-1] == "sections"


def _pdp(instance, requests, total, engine, cpsat=None, best=None):
    def run(solver, outcome):
        if isinstance(outcome, str):
            return {"solver": solver, "vehicles": None, "distance": None, "status": outcome}
        return {"solver": solver, "vehicles": outcome[0], "distance": outcome[1], "status": ""}

    runs = [run("engine", engine)] + ([] if cpsat is None else [run("cp-sat", cpsat)])
    return {
        "instance": instance,
        "requests": requests,
        "total_requests": total,
        "vehicles": 25,
        "best_known": best and {"vehicles": best[0], "distance": best[1]},
        "runs": runs,
    }


def test_pdp_li_lim_dataset_splits_whole_instances_from_the_head_to_head_runs() -> None:
    cases = [
        _pdp("lc101", 10, 53, (2, 155.42), (2, 155.42)),
        _pdp("lc101", 53, 53, (11, 892.0), "rejected: returned routes do not cover every selected stop", (10, 828.94)),
        _pdp("lr102", 55, 55, (18, 1500.0), best=(17, 1487.57)),
        _pdp("lr101", 25, 53, (12, 1015.9), "rejected: time window violated at node 7"),
        _pdp("lr101", 10, 53, (8, 553.0), "no solution: CP-SAT did not find a solution (status=UNKNOWN)"),
    ]
    whole, head = li_lim.pdp_li_lim_dataset(cases, 30)["sections"]
    assert whole["id"] == "all" and whole["solvers"] == ["engine"]
    assert [row["instance"] for row in whole["rows"]] == ["lc101", "lr102"]
    assert whole["rows"][0]["reference"] == "10 vehicles · 828.94" and whole["rows"][0]["ref"] == 828.94
    assert whole["rows"][0]["cells"] == {"engine": {"value": 892.0, "detail": "11 vehicles"}}
    assert whole["rows"][0]["best"] == []

    assert head["id"] == "head-to-head"
    assert [(row["instance"], row["size"]) for row in head["rows"]] == [
        ("lc101", "first 10 of 53 requests"),
        ("lc101", "all 53 requests"),
        ("lr101", "first 10 of 53 requests"),
        ("lr101", "first 25 of 53 requests"),
    ]
    statuses = [row["cells"]["ortools"].get("status") for row in head["rows"]]
    assert statuses == [None, "incomplete", "no solution", "infeasible"]
    assert [row["best"] for row in head["rows"]] == [["engine", "ortools"], ["engine"], ["engine"], ["engine"]]


def test_count_rows_mark_a_solver_that_was_not_run() -> None:
    results = [
        {
            "instance": "u120_00",
            "items": 120,
            "best_known": 48,
            "runs": [{"solver": "engine", "bins": 48}, {"solver": "cp-sat", "bins": 49}],
        },
        {"instance": "u250_00", "items": 250, "best_known": 99, "runs": [{"solver": "engine", "bins": 100}]},
        {
            "instance": "t60_00",
            "items": 60,
            "best_known": 20,
            "runs": [{"solver": "engine", "bins": 21}, {"solver": "cp-sat", "bins": None, "status": "UNKNOWN"}],
        },
    ]
    rows = public_sets.bpp_dataset(results, 30)["sections"][0]["rows"]
    assert rows[0]["best"] == ["engine"] and rows[0]["reference"] == "48" and rows[0]["ref"] == 48
    assert rows[1]["cells"]["ortools"] == {"value": None, "status": "not run"} and rows[1]["best"] == []
    assert rows[2]["cells"]["ortools"] == {"value": None, "status": "no solution"} and rows[2]["best"] == ["engine"]
    block = public_sets.bpp_block(results, ARGS)
    assert "| u120_00 | 120 | 48 | **48** | 49 |" in block
    assert "| u250_00 | 250 | 99 | 100 | not run (size cap) |" in block
    assert "| t60_00 | 60 | 20 | **21** | no solution in time |" in block

    # A packing that breaks a rule is "infeasible", with no "in time": the solver did answer.
    broken = {"instance": "t60_01", "items": 60, "best_known": 20}
    broken["runs"] = [{"solver": "engine", "bins": 21}, {"solver": "cp-sat", "bins": 20, "feasible": False}]
    cells, texts = tables.count_cells(broken, "bins")
    assert cells["ortools"] == {"value": None, "status": "infeasible"} and texts["ortools"] == "infeasible"


def test_replace_block_keeps_the_text_around_the_markers(tmp_path) -> None:
    readme = tmp_path / "README.md"
    readme.write_text(
        "intro\n<!-- results:start -->\nstale table\n<!-- results:end -->\ntail\n<!-- qaplib:start -->\n<!-- qaplib:end -->\n"
    )
    tables.replace_block(readme, "new table\n")
    tables.replace_block(readme, "## QAPLIB", "qaplib")
    assert readme.read_text() == (
        "intro\n<!-- results:start -->\nnew table\n<!-- results:end -->\ntail\n"
        "<!-- qaplib:start -->\n## QAPLIB\n<!-- qaplib:end -->\n"
    )
    with pytest.raises(ValueError):
        tables.replace_block(readme, "x", "missing")


def test_homepage_file_round_trips_and_keeps_data_sets_a_run_did_not_measure(tmp_path) -> None:
    target = tmp_path / "benchmarks.ts"
    target.write_text("// an older file without data sets\n")
    assert homepage_files.current_datasets(target) == {}
    kept = {"slug": "qaplib", "date": "2025-12-01", "sections": []}
    homepage_files.write_homepage(target, {"ortools": "9.15"}, [kept])
    text = target.read_text()
    assert text.startswith("// GENERATED") and "export const datasets: Dataset[] = [" in text
    assert homepage_files.current_datasets(target) == {"qaplib": kept}


def test_a_use_case_that_scores_a_reward_is_shown_as_scores() -> None:
    reward = comparisons.compare_dataset(
        "knapsack", [_compared([0, 34333], [0, 34336]), _compared([0, 1569], [0, 1569])], 30
    )
    section = reward["sections"][0]
    assert section["metric"] == "reward"
    assert [row["cells"]["engine"]["value"] for row in section["rows"]] == [34333.0, 1569.0]
    assert section["rows"][0]["best"] == ["ortools"] and section["rows"][1]["best"] == ["engine", "ortools"]
    assert reward["command"] == "uv run knapsack-compare --seconds 30 --workers 8"

    penalty = comparisons.compare_dataset(
        "bed-allocation", [_compared([0, -30], [-2, -10]), _compared([0, 0], [0, 0])], 30
    )
    assert penalty["sections"][0]["metric"] == "penalty"
    assert penalty["sections"][0]["rows"][0]["cells"]["ortools"]["value"] == 2.0


def test_a_reward_table_stays_one_when_a_row_is_decided_on_a_hard_rule() -> None:
    # A roster scores a reward; on the largest instance one solver breaks hard rules.
    results = [_compared([0, 46080], [0, 32141]), _compared([0, 76800], [-45242, 70011])]
    section = comparisons.compare_dataset("employee-scheduling", results, 30)["sections"][0]

    assert section["metric"] == "reward"
    soft, hard = section["rows"]
    assert (soft["level"], soft["cells"]["engine"]["value"], soft["cells"]["ortools"]["value"]) == (
        "soft",
        46080.0,
        32141.0,
    )
    # The hard row shows the score on that level: no violation beside 45242 of them.
    assert (hard["level"], hard["cells"]["engine"]["value"], hard["cells"]["ortools"]["value"]) == (
        "hard",
        0.0,
        -45242.0,
    )
    assert str(hard["cells"]["engine"]["value"]) == "0.0" and hard["best"] == ["engine"]


def test_a_penalty_table_has_no_negative_value() -> None:
    # A tie at zero and a hard row do not make a penalty table a reward table.
    results = [_compared([0, 0], [0, 0]), _compared([0, -30], [-2, -10]), _compared([0, -7], [0, -9])]
    section = comparisons.compare_dataset("bed-allocation", results, 30)["sections"][0]
    assert section["metric"] == "penalty"
    values = [cell["value"] for row in section["rows"] for cell in row["cells"].values()]
    assert values == [0.0, 0.0, 0.0, 2.0, 7.0, 9.0]


def test_pickup_delivery_cells_follow_the_recorded_outcome() -> None:
    def run(outcome, status):
        return {"solver": "cp-sat", "vehicles": None, "distance": None, "outcome": outcome, "status": status}

    # The outcome decides, whatever the words of the status are.
    assert li_lim._pdp_cell(run("incomplete", "rejected: reworded"))[0] == {"value": None, "status": "incomplete"}
    assert li_lim._pdp_cell(run("infeasible", "rejected: time window violated at node 7"))[0]["status"] == "infeasible"
    assert li_lim._pdp_cell(run("no solution", "no solution: status=UNKNOWN"))[1] == "no solution in time"
    with pytest.raises(SystemExit, match="cannot be published"):
        li_lim._pdp_cell(run("mismatch", "mismatch: the solver reports 5, the independent scorer 6"))


def test_results_run_with_another_budget_or_worker_count_are_refused() -> None:
    engine, cpsat = {"solver": "engine"}, {"solver": "cp-sat"}
    harness_results.check_protocol("x", [{"instance": "a", "runs": [engine, cpsat]}], ARGS)  # nothing recorded
    harness_results.check_protocol(
        "x", [{"instance": "a", "budget": 30.0, "workers": 8, "runs": [engine, cpsat]}], ARGS
    )
    # An engine-only run has no CP-SAT workers to state.
    harness_results.check_protocol("x", [{"instance": "a", "budget": 30.0, "workers": 1, "runs": [engine]}], ARGS)
    with pytest.raises(SystemExit, match="10 s, not --seconds 30"):
        harness_results.check_protocol("x", [{"instance": "a", "budget": 10.0, "runs": [engine]}], ARGS)
    with pytest.raises(SystemExit, match="1 workers, not --workers 8"):
        harness_results.check_protocol(
            "x", [{"instance": "a", "budget": 30.0, "workers": 1, "runs": [engine, cpsat]}], ARGS
        )


def _qap(instance, objective, best):
    gap = None if best is None else 100 * (objective - best) / best
    run = {"solver": "engine", "objective": objective, "gap_to_qaplib_percent": gap}
    return {"instance": instance, "size": 30, "qaplib_best_known": best, "runs": [run]}


def test_qaplib_tables_leave_out_what_has_no_reference() -> None:
    results = [_qap("esc32a", 140, None), _qap("nug30", 6256, 6124), _qap("lipa30b", 151426, 151426)]
    block = public_sets.qaplib_block(results, ARGS)
    assert "no solution file for esc32a" in block
    assert "| esc32a | 30 | — | 140 | — |" in block and "| nug30 | 30 | 6,124 | 6,256 | 2.16% |" in block
    assert "Mean gap 1.08%, median 1.08%, worst 2.16%." in block
    rows = public_sets.qaplib_dataset(results, 30)["sections"][0]["rows"]
    assert [row["instance"] for row in rows] == ["nug30", "lipa30b"]
    assert rows[0]["cells"] == {"engine": {"value": 2.16, "detail": "6,256"}} and rows[0]["reference"] == "6,124"
    # Nothing but instances without a reference: a table, and no statistics to divide by zero.
    assert "Mean gap" not in public_sets.qaplib_block([_qap("esc32a", 140, None)], ARGS)


def test_sample_and_size_cap_in_the_prose_come_from_the_results() -> None:
    def station(instance, tasks, engine, cpsat=None):
        runs = [{"solver": "engine", "stations": engine}]
        if cpsat is not None:
            runs.append({"solver": "cp-sat", "stations": cpsat})
        return {"instance": instance, "tasks": tasks, "best_known": engine, "runs": runs}

    sets = {
        "large": [station("instance_n=100_1", 100, 24, 23), station("instance_n=100_500", 100, 14, 14)],
        "very-large": [station("instance_n=1000_1", 1000, 137), station("instance_n=1000_500", 1000, 555)],
    }
    block = public_sets.salbp_block(sets, ARGS)
    assert "SALBP-1: instances 1 and 500 of each data set." in block
    assert "(`--exact-max-size`, 100 tasks)" in block
    assert "| large | instance_n=100_1 | 100 | 24 | 24 | **23** |" in block
    assert "| very-large | instance_n=1000_1 | 1000 | 137 | 137 | not run (size cap) |" in block
    command = public_sets.salbp_dataset(sets, 30)["command"]
    assert command.endswith("--dataset large --instance instance_n=100_1 --instance instance_n=100_500 --seconds 30")

    def bins(instance, items):
        return {"instance": instance, "items": items, "best_known": 20, "runs": [{"solver": "engine", "bins": 21}]}

    sampled = [bins(f"{name}_{number}", 60) for name in ("u120", "t60") for number in ("00", "10", "19")]
    assert "Falkenauer: instances 00, 10 and 19 of each class." in public_sets.bpp_block(sampled, ARGS)
    assert "--sample-per-class 3 --seconds 30" in public_sets.bpp_dataset(sampled, 30)["command"]
    uneven = [bins("u120_00", 120), bins("u120_04", 120), bins("t60_00", 60)]
    assert "Falkenauer: 3 instances." in public_sets.bpp_block(uneven, ARGS)
    assert "--instance u120_00 --instance u120_04 --instance t60_00" in public_sets.bpp_dataset(uneven, 30)["command"]


def test_a_routing_file_of_another_budget_seed_or_of_chosen_instances_is_refused() -> None:
    def series(name, seconds=30.0, seed=0, only=None):
        return {
            "protocol": {"series": name, "seconds": seconds, "seed": seed, "only": only},
            "results": [_vrp("X-n101-k25", "engine", 100, 1.0), _vrp("X-n101-k25", "ortools", 100, 2.0)],
        }

    routing.check_vrp("vehicle-routing (Set X)", series("x"), ARGS)
    sampled = series("homberger") | {"protocol": series("homberger")["protocol"] | {"limit_per_bucket": 1}}
    with pytest.raises(SystemExit, match="sampled run"):
        routing.check_vrp("vehicle-routing (homberger)", sampled, ARGS)
    with pytest.raises(SystemExit, match="10 s, not --seconds 30"):
        routing.check_vrp("vehicle-routing (Set X)", series("x", seconds=10.0), ARGS)
    # A run of --only instances would read as the whole series in the tables and bucket means.
    with pytest.raises(SystemExit, match="chosen instances \\(X-n101-k25\\) is not published"):
        routing.check_vrp("vehicle-routing (Set X)", series("x", only=["X-n101-k25"]), ARGS)
    assert "seed 0, single-threaded" in routing.vrp_block(series("x"), series("a"), ARGS)
    with pytest.raises(SystemExit, match="different seeds"):
        routing.vrp_block(series("x"), series("a", seed=3), ARGS)


def test_the_footer_states_the_seed_the_results_record() -> None:
    def makespan(instance, seed=None):
        result = {"instance": instance, "tasks": 32, "resources": 4, "critical_path": 20}
        result["runs"] = [{"solver": "engine", "makespan": 66}, {"solver": "cp-sat", "makespan": 62}]
        return result if seed is None else result | {"seed": seed}

    # Results written before a harness recorded its seed: the harness default.
    assert "seed 0." in public_sets.rcpsp_block([makespan("Pat1")], ARGS)
    assert "seed 7." in public_sets.rcpsp_block([makespan("Pat1", 7), makespan("Pat2", 7)], ARGS)
    with pytest.raises(SystemExit, match="different seeds"):
        public_sets.rcpsp_block([makespan("Pat1", 0), makespan("Pat2", 7)], ARGS)


def test_a_run_whose_score_disagrees_with_the_scorer_is_not_published() -> None:
    run = {"solver": "cp-sat", "makespan": None, "outcome": "mismatch", "status": "mismatch: hard -1, excess 0"}
    result = {"instance": "Pat1", "tasks": 32, "resources": 4, "critical_path": 20, "runs": [run]}
    with pytest.raises(SystemExit, match="Pat1: a run cannot be published"):
        tables.count_cells(result, "makespan")


def test_a_pickup_delivery_file_of_one_backend_publishes_the_other_as_not_run() -> None:
    cases = [_pdp("lc101", 10, 53, (2, 155.4))]
    cases[0]["runs"] = [{"solver": "cp-sat", "vehicles": 2, "distance": 155.4, "status": ""}]
    block = li_lim.pdp_li_lim_block(cases)
    assert "| lc101 | first 10 of 53 requests | not run | 2 / 155.4 |" in block
    row = li_lim.pdp_li_lim_dataset(cases, 30)["sections"][0]["rows"][0]
    assert row["cells"]["engine"] == {"value": None, "status": "not run"} and row["best"] == []


def _half(solver, instance="demo", **changes):
    """One instance of a `--solver` run, as the comparison runner writes it."""
    whole = _compared((0, -3), (0, -5))
    run = next(run for run in whole["runs"] if run["solver"] == solver)
    return {**whole, "instance": instance, "budget": 30.0, "seed": 1, "workers": 8, "runs": [run], **changes}


def _files(directory, **files):
    directory.mkdir(exist_ok=True)
    for name, results in files.items():
        (directory / f"{name.replace('__', '.').replace('_', '-')}.json").write_text(json.dumps(results))
    return directory


def test_the_two_solver_runs_of_a_use_case_are_joined_into_its_comparison(tmp_path) -> None:
    engine, cpsat = [_half("engine", "a"), _half("engine", "b")], [_half("cp-sat", "a"), _half("cp-sat", "b")]
    compared = comparisons.load_compared(_files(tmp_path / "compare", knapsack__engine=engine, knapsack__cp_sat=cpsat))

    assert list(compared) == ["knapsack"]
    assert [result["instance"] for result in compared["knapsack"]] == ["a", "b"]
    assert [[run["solver"] for run in result["runs"]] for result in compared["knapsack"]] == [["engine", "cp-sat"]] * 2
    # The joined result is the one a run of both solvers writes (read back from JSON, like it).
    both = {**_half("engine", "a"), "runs": _compared((0, -3), (0, -5))["runs"]}
    assert compared["knapsack"][0] == json.loads(json.dumps(both))
    assert "| a | 3 jobs | **0hard/-3soft** | 0hard/-5soft |" in comparisons.compare_block(
        compared["knapsack"], "footer"
    )

    # `--workers` is CP-SAT's: the engine half may record another value, and the join keeps CP-SAT's.
    (joined,) = comparisons.join_solver_runs("knapsack", [_half("engine", workers=1)], [_half("cp-sat", workers=8)])
    assert joined["workers"] == 8


@pytest.mark.parametrize(
    ("cpsat", "message"),
    [
        ([_half("cp-sat", "a")], "different instances"),
        ([_half("cp-sat", "b"), _half("cp-sat", "a")], "different instances"),
        ([_half("cp-sat", "a", seed=2), _half("cp-sat", "b")], "a differs in seed"),
        ([_half("cp-sat", "a"), _half("cp-sat", "b", size="4 jobs")], "b differs in size"),
        ([_half("cp-sat", "a"), _half("cp-sat", "b", budget=10.0)], "b differs in budget"),
        ([_half("cp-sat", "a", case="another-case"), _half("cp-sat", "b")], "a differs in case"),
        ([_half("engine", "a"), _half("cp-sat", "b")], "a in the cp-sat file is not a run of cp-sat alone"),
        ([_half("cp-sat", "a"), {"instance": "b", "error": "Traceback"}], "b failed in one of the two runs"),
    ],
)
def test_solver_runs_that_do_not_belong_together_are_not_joined(cpsat, message) -> None:
    engine = [_half("engine", "a"), _half("engine", "b")]
    with pytest.raises(SystemExit, match=message):
        comparisons.join_solver_runs("knapsack", engine, cpsat)


def test_a_comparison_without_a_run_of_each_solver_is_refused(tmp_path) -> None:
    # Published as it is, the missing solver would read as one that found no solution.
    with pytest.raises(SystemExit, match=r"demo has runs of \['engine'\], not of both"):
        comparisons.load_compared(_files(tmp_path / "whole", knapsack=[_half("engine")]))
    with pytest.raises(SystemExit, match=r"knapsack\.cp-sat\.json is missing"):
        comparisons.load_compared(_files(tmp_path / "half", knapsack__engine=[_half("engine")]))
    with pytest.raises(SystemExit, match="keep one form"):
        comparisons.load_compared(
            _files(
                tmp_path / "both",
                knapsack=[_compared((0, -3), (0, -5))],
                knapsack__engine=[_half("engine")],
                knapsack__cp_sat=[_half("cp-sat")],
            )
        )
    with pytest.raises(SystemExit, match="expected <slug>.json"):
        comparisons.load_compared(_files(tmp_path / "other", knapsack__other=[_half("engine")]))
    # A failed instance has no runs to count; it is reported as failed, as before.
    failed = [{"case": "knapsack", "instance": "demo", "error": "Traceback"}]
    assert comparisons.load_compared(_files(tmp_path / "failed", knapsack=failed)) == {"knapsack": failed}


def _school(classes, engine, cpsat, budget=30.0):
    """A result of `school-timetabling-compare --json`: the shared runner's, scored (hard, soft) by validate.py."""
    result = _compared(engine, cpsat)
    result |= {"case": "school-timetabling", "instance": f"canonical_{classes}", "budget": budget, "seed": 1}
    return result | {"size": f"{classes} classes / {4 * classes} teachers / {11 * classes} courses", "workers": 8}


def test_school_timetabling_is_published_from_the_shared_runners_results(tmp_path, monkeypatch) -> None:
    results = [
        _school(3, [0, -120], [0, -118]),
        _school(9, [0, -500], None),
        _school(12, [0, -1151], [-2, -900]),
    ]
    (tmp_path / "compare").mkdir()
    (tmp_path / "compare" / "school-timetabling.json").write_text(json.dumps(results))
    target = tmp_path / "RESULTS.md"
    target.write_text("## The ladder\n\n<!-- results:start -->\nstale table\n<!-- results:end -->\n")
    place = comparisons.Elsewhere(target, "school-timetabling", heading=False)
    monkeypatch.setitem(comparisons.COMPARED_ELSEWHERE, "school-timetabling", place)
    argv = ["publish", str(tmp_path), "--date", "2026-01-02", "--machine", "m", "--machine-ko", "m"]
    monkeypatch.setattr("sys.argv", argv)
    publish_benchmarks.main()

    text = target.read_text()
    # The block keeps the file's own heading and has none of its own.
    assert text.startswith("## The ladder\n\n<!-- results:start -->\nEvery cell is the score")
    assert "## Results" not in text and "stale table" not in text
    assert "| canonical_3 | 3 classes / 12 teachers / 33 courses | 0hard/-120soft | **0hard/-118soft** |" in text
    assert (
        "| canonical_9 | 9 classes / 36 teachers / 99 courses | **0hard/-500soft** | — (no solution in time) |" in text
    )
    assert "| canonical_12 | 12 classes / 48 teachers / 132 courses | **0hard/-1151soft** | -2hard/-900soft |" in text

    # The homepage rows are the penalties of the level a row is decided on.
    dataset = comparisons.compare_dataset("school-timetabling", results, 30)
    assert (dataset["code"], dataset["command"]) == (
        "school-timetabling/cpsat",
        "uv run school-timetabling-compare --seconds 30 --workers 8",
    )
    rows = dataset["sections"][0]["rows"]
    assert dataset["sections"][0]["metric"] == "penalty"
    assert [(row["level"], row["cells"]["engine"]["value"], row["best"]) for row in rows] == [
        ("soft", 120, ["ortools"]),
        ("soft", 500, ["engine"]),
        ("hard", 0, ["engine"]),
    ]
    assert rows[1]["cells"]["ortools"] == {"value": None, "status": "no solution"}
    # It keeps its place among the instance sets on the homepage.
    assert "school-timetabling" not in comparisons.COMPARED
    assert homepage_files.ORDER.index("school-timetabling") < homepage_files.ORDER.index("pickup-delivery-synthetic")

    with pytest.raises(SystemExit, match="10 s, not --seconds 30"):
        harness_results.check_protocol("school-timetabling", [_school(3, [0, -1], [0, -1], budget=10.0)], ARGS)


def test_generated_pickup_delivery_is_published_from_the_shared_runners_results(tmp_path, monkeypatch) -> None:
    def plan(name, requests, engine, cpsat):
        result = _compared(engine, cpsat) | {"case": "pickup-delivery", "instance": name, "budget": 30.0, "seed": 1}
        for run in result["runs"]:
            if run["score"] is not None:
                # The runner's text of a distance in tenths (`cpsat_plugins.benchmark.Score`).
                run["score_text"] = "/".join(
                    f"{value:g}{name}" for value, name in zip(run["score"], ("hard", "soft"), strict=True)
                )
        return result | {"size": f"{requests} requests / {requests // 3} vehicles", "workers": 8}

    results = [
        plan("r10", 10, [0, -600.5], [0, -590]),
        plan("r40", 40, [0, -2776], [-3, -2100]),
        plan("r75", 75, [0, -4569.7], None),
    ]
    (tmp_path / "compare").mkdir()
    (tmp_path / "compare" / "pickup-delivery.json").write_text(json.dumps(results))
    target = tmp_path / "README.md"
    target.write_text("intro\n<!-- results:start -->\nstale table\n<!-- results:end -->\n")
    place = comparisons.COMPARED_ELSEWHERE["pickup-delivery"]
    assert (place.path, place.dataset, place.heading) == (
        tables.BENCHMARKS / "pickup-delivery" / "README.md",
        "pickup-delivery-synthetic",
        True,
    )
    monkeypatch.setitem(
        comparisons.COMPARED_ELSEWHERE,
        "pickup-delivery",
        comparisons.Elsewhere(target, place.dataset, True, place.after),
    )
    argv = [
        "publish",
        str(tmp_path),
        "--date",
        "2026-01-02",
        "--machine",
        "m",
        "--machine-ko",
        "m",
        "--homepage",
        str(tmp_path),
    ]
    (tmp_path / "src" / "data").mkdir(parents=True)
    (tmp_path / "src" / "data" / "benchmarks.ts").write_text("// an older file without data sets\n")
    monkeypatch.setattr("sys.argv", argv)
    publish_benchmarks.main()

    text = target.read_text()
    assert "<!-- results:start -->\n## Results\n\nEvery cell is the score" in text and "stale table" not in text
    assert "| r10 | 10 requests / 3 vehicles | 0hard/-600.5soft | **0hard/-590soft** |" in text
    assert (
        "| r40 | 40 requests / 13 vehicles | **0hard/-2776soft** | -3hard/-2100soft (incomplete: leaves requests unserved) |"
        in text
    )
    assert "| r75 | 75 requests / 25 vehicles | **0hard/-4569.7soft** | — (no solution in time) |" in text
    # The link to the Li & Lim tables follows the footer, inside the block.
    assert (
        text.index("Measured 2026-01-02")
        < text.index("The Li & Lim results are in")
        < text.index("<!-- results:end -->")
    )

    # The homepage data set keeps its slug and its place; the use case is pickup-delivery.
    homepage = (tmp_path / "src" / "data" / "benchmarks.ts").read_text()
    datasets = json.loads(
        homepage[homepage.index("= [", homepage.index("export const datasets")) + 2 :].rstrip().rstrip(";")
    )
    (dataset,) = datasets
    assert (dataset["slug"], dataset["useCase"], dataset["code"]) == (
        "pickup-delivery-synthetic",
        "pickup-delivery",
        "pickup-delivery/cpsat",
    )
    assert dataset["command"] == "uv run pickup-delivery-compare --seconds 30 --workers 8"
    rows = dataset["sections"][0]["rows"]
    # r40's CP-SAT plan leaves requests unserved: incomplete, and the row goes by distance.
    assert [(row["level"], row["cells"]["engine"]["value"]) for row in rows] == [
        ("soft", 600.5),
        ("soft", 2776.0),
        ("soft", 4569.7),
    ]
    assert rows[1]["cells"]["ortools"]["status"] == "incomplete"
    assert "pickup-delivery" not in comparisons.COMPARED and "pickup-delivery-synthetic" in homepage_files.ORDER


def test_generated_rcpsp_instances_are_a_second_table_of_the_data_set() -> None:
    def makespan(instance, activities, engine, cpsat):
        result = {"instance": instance, "tasks": activities + 2, "resources": 4, "critical_path": 20, "seed": 0}
        result["runs"] = [{"solver": "engine", "makespan": engine}, {"solver": "cp-sat", "makespan": cpsat}]
        return result

    public = [makespan("Pat1", 30, 66, 62)]
    generated = [
        makespan(f"synthetic-{size}-s{seed}", size, 100 + seed, 101) for size in (30, 60) for seed in (0, 1, 2)
    ]

    # On the homepage the generated instances are a data set of their own, so the public set counts
    # the instances from the literature alone.
    public_set = public_sets.rcpsp_dataset(public, 30)
    assert (public_set["slug"], public_set["kind"], len(public_set["sections"][0]["rows"])) == (
        "rg30-rcpsp",
        "public",
        1,
    )
    dataset = public_sets.rcpsp_synthetic_dataset(generated, 30)
    assert (dataset["slug"], dataset["kind"]) == ("rcpsp-synthetic", "generated")
    assert [(section["id"], len(section["rows"])) for section in dataset["sections"]] == [("instances", 6)]
    assert dataset["sections"][0]["rows"][3]["size"] == "60 activities / 4 resources"
    assert dataset["command"] == (
        "uv run project-job-scheduling-public-bench --synthetic 30 --synthetic 60 --synthetic-seeds 0,1,2 "
        "--seconds 30 --workers 8"
    )
    assert public_set["command"] == "uv run project-job-scheduling-public-bench --all --seconds 30 --workers 8"
    block = public_sets.rcpsp_block(public, ARGS, generated)
    assert "| Pat1 | 30 | 20 | 66 | **62** |" in block
    assert "(`--synthetic N`, instance seeds 0, 1 and 2):" in block
    assert "| synthetic-60-s1 | 60 | 20 | **101** | **101** |" in block
    assert block.count("| Instance | Activities |") == 2 and block.count("Measured ") == 1

    # Without generated results: the RG30 table alone, as before.
    assert "Generated" not in public_sets.rcpsp_block(public, ARGS)
    # Sizes and seeds are read from the names the runner gives its generated instances.
    with pytest.raises(SystemExit, match="Pat2: a generated instance is named synthetic-<size>-s<seed>"):
        public_sets.rcpsp_block(public, ARGS, [makespan("Pat2", 30, 1, 1)])
    # The two tables share one footer, so one seed.
    with pytest.raises(SystemExit, match="different seeds"):
        public_sets.rcpsp_block(public, ARGS, [makespan("synthetic-30-s0", 30, 1, 1) | {"seed": 4}])


def test_the_vrptw_series_are_published_together(tmp_path, monkeypatch) -> None:
    monkeypatch.setattr("sys.argv", ["publish", str(tmp_path), "--date", "d", "--machine", "m", "--machine-ko", "m"])
    (tmp_path / "vrptw-solomon.json").write_text(json.dumps({"protocol": {"series": "solomon", "seconds": 30.0}}))
    with pytest.raises(SystemExit, match="published together"):
        publish_benchmarks.main()


def test_the_generated_rcpsp_results_need_the_rg30_ones_and_stale_files_are_refused(tmp_path, monkeypatch) -> None:
    argv = ["publish", str(tmp_path), "--date", "2026-01-02", "--machine", "m", "--machine-ko", "m"]
    monkeypatch.setattr("sys.argv", argv)
    (tmp_path / "rcpsp-synthetic.json").write_text(json.dumps([{"instance": "synthetic-30-s0", "runs": []}]))
    with pytest.raises(SystemExit, match="published together with rcpsp.json"):
        publish_benchmarks.main()
    (tmp_path / "rcpsp-synthetic.json").unlink()
    for stale in ("extra.json", "timetabling.json", "pdp-synthetic.json"):
        (tmp_path / stale).write_text("{}")
        with pytest.raises(SystemExit, match=f"{stale} is replaced by compare/"):
            publish_benchmarks.main()
        (tmp_path / stale).unlink()


def _budget_x(seconds, seed, gaps, **protocol):
    """A `vrp_benchmark --backend engine` file of Set X: instance name -> (customers, gap)."""
    return {
        "protocol": {"series": "x", "seconds": seconds, "seed": seed, "backends": ["engine"], "jobs": 4, **protocol},
        "results": [
            _vrp(name, "engine", customers, gap, unassigned=0 if gap is not None else 1)
            for name, (customers, gap) in gaps.items()
        ],
    }


BUDGET_ARGS = argparse.Namespace(
    **vars(ARGS), machine_ko="m", engine="optimaru 0.0.0 (main at abc1234)", side_by_side=4
)


def test_budget_stats_count_every_run_and_average_the_complete_ones() -> None:
    runs, protocol = budgets.budget_runs(
        "vrp-x",
        _budget_x(10.0, 0, {"X-n101-k25": (100, 0.0), "X-n106-k14": (105, 1.5), "X-n401-k29": (400, None)}),
        10.0,
    )
    assert protocol == {"seed": 0, "jobs": 4, "unreferenced": 0}
    assert [run.group for run in runs] == ["100-200", "100-200", "400-600"]
    stats = budgets.budget_stats(runs)
    assert stats == {
        "instances": 3,
        "complete": 2,
        "meanGap": 0.75,
        "medianGap": 0.75,
        "atBest": 1,
        "within1": 1,
        "within2": 2,
    }


def test_budget_files_are_the_engines_alone_at_the_budget_their_name_says() -> None:
    data = _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)})
    with pytest.raises(SystemExit, match="run with 10 s"):
        budgets.budget_runs("vrp-x", data, 60.0)
    with pytest.raises(SystemExit, match="the engine's alone"):
        budgets.budget_runs("vrp-x", data | {"protocol": data["protocol"] | {"backends": ["engine", "ortools"]}}, 10.0)
    with pytest.raises(SystemExit, match="only as a spread file"):
        budgets.budget_runs("vrp-x", _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}, limit_per_bucket=2), 10.0)
    with pytest.raises(SystemExit, match="holds the x series"):
        budgets.budget_runs("vrptw-solomon", data, 10.0)
    # A public runner's list: every result at the budget, and no CP-SAT run.
    bpp = [
        {
            "instance": "u120_00",
            "items": 120,
            "best_known": 48,
            "budget": 10.0,
            "seed": 1,
            "runs": [{"solver": "engine", "bins": 49, "gap_to_best_known_percent": 100 / 48}],
        }
    ]
    runs, protocol = budgets.budget_runs("bpp", bpp, 10.0)
    assert runs[0].group == "u120" and runs[0].reference == "48" and protocol["seed"] == 1
    with pytest.raises(SystemExit, match="was run with 10.0 s, not 60"):
        budgets.budget_runs("bpp", bpp, 60.0)
    both = [bpp[0] | {"runs": [*bpp[0]["runs"], {"solver": "cp-sat", "bins": 48}]}]
    with pytest.raises(SystemExit, match="the engine's alone"):
        budgets.budget_runs("bpp", both, 10.0)


def test_li_lim_gaps_are_to_the_best_known_distance_of_whole_instances() -> None:
    case = {
        "instance": "lr202",
        "requests": 50,
        "total_requests": 50,
        "best_known": {"vehicles": 3, "distance": 1000.0},
        "budget": 10.0,
        "seed": 0,
        "runs": [{"solver": "engine", "vehicles": 4, "distance": 990.0, "outcome": "ok"}],
    }
    (run,), _ = budgets.budget_runs("pdp-li-lim", [case], 10.0)
    # Shorter than the best known, which ranks fewer vehicles first: a negative gap.
    assert run.group == "lr2" and run.gap == pytest.approx(-1.0) and run.reference == "3 / 1,000"
    with pytest.raises(SystemExit, match="cut to 10 requests"):
        budgets.budget_runs("pdp-li-lim", [case | {"requests": 10}], 10.0)


def _write_budgets(directory, files: dict[str, object]) -> None:
    directory.mkdir()
    for name, data in files.items():
        (directory / name).write_text(json.dumps(data))


def test_budgets_block_counts_one_instance_and_shows_no_negative_zero(tmp_path) -> None:
    _write_budgets(
        tmp_path / "budgets",
        {
            "vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, -0.001), "X-n401-k29": (400, 4.0)}),
            "vrp-x.60s.json": _budget_x(60.0, 0, {"X-n101-k25": (100, -0.001), "X-n401-k29": (400, 2.0)}),
        },
    )
    block = budgets.budgets_block("vrp-x", budgets.load_budgets(tmp_path / "budgets")["vrp-x"], BUDGET_ARGS)
    assert "from 10 s to 60 s 1 instance ended better and 0 worse." in block
    assert "| 100-200 | 1 | 0.00% | 0.00% |" in block


def test_budgets_block_has_a_row_per_budget_a_group_table_and_the_spread(tmp_path) -> None:
    x10 = {"X-n101-k25": (100, 2.0), "X-n401-k29": (400, 4.0)}
    x60 = {"X-n101-k25": (100, 1.0), "X-n401-k29": (400, 2.0)}
    _write_budgets(
        tmp_path / "budgets",
        {
            "vrp-x.10s.json": _budget_x(10.0, 0, x10),
            "vrp-x.60s.json": _budget_x(60.0, 0, x60),
            "vrp-x.10s.seed1.json": _budget_x(10.0, 1, {"X-n101-k25": (100, 3.0)}, limit_per_bucket=1, jobs=2),
            "vrp-x.60s.seed1.json": _budget_x(60.0, 1, {"X-n101-k25": (100, 0.5)}, limit_per_bucket=1, jobs=2),
        },
    )
    loaded = budgets.load_budgets(tmp_path / "budgets")
    assert list(loaded["vrp-x"]["budgets"]) == [10.0, 60.0]
    block = budgets.budgets_block("vrp-x", loaded["vrp-x"], BUDGET_ARGS)
    assert "| 10 s | 2/2 | 3.00% | 3.00% | 0/2 | 0/2 | 1/2 |" in block
    assert "| 60 s | 2/2 | 1.50% | 1.50% | 0/2 | 1/2 | 2/2 |" in block
    assert "| 100-200 | 1 | 2.00% | 1.00% |" in block and "| 400-600 | 1 | 4.00% | 2.00% |" in block
    assert "Gap = (distance − best known) / best known, over the runs" in block
    assert "Between budgets, same seed: from 10 s to 60 s 2 instances ended better and 0 worse." in block
    assert "**Spread over seeds** (0 and 1) on 1 of the instances" in block
    assert "| X-n101-k25 | 100 customers | 2.50% (2.00 – 3.00) | 0.75% (0.50 – 1.00) |" in block
    assert "by 1.00 points at 10 s and 0.50 points at 60 s on average" in block
    assert "with optimaru 0.0.0 (main at abc1234)" in block and "(seed 0), at most 4 runs side by side." in block

    summary = budgets.budgets_summary_block(loaded, BUDGET_ARGS)
    assert "| [CVRPLIB Set X](vehicle-routing/README.md) | 2 | 3.00% · 0% | 1.50% · 50% |" in summary

    homepage = budgets.budgets_dataset("vrp-x", loaded["vrp-x"], BUDGET_ARGS)
    assert homepage["seconds"] == [10, 60] and homepage["stats"][1]["within1"] == 1
    assert homepage["groups"][0] == {"label": "100-200", "instances": 1, "meanGaps": [2.0, 1.0]}
    path = tmp_path / "benchmarkBudgets.ts"
    homepage_files.write_homepage_budgets(path, [homepage])
    assert "export const budgetSets: BudgetSet[] = [" in path.read_text()


@pytest.mark.parametrize(
    ("files", "message"),
    [
        ({"vrp-x.10s.seed1.json": _budget_x(10.0, 1, {"X-n101-k25": (100, 1.0)})}, "needs vrp-x.10s.json"),
        (
            {
                "vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}),
                "vrp-x.60s.json": _budget_x(60.0, 3, {"X-n101-k25": (100, 1.0)}),
            },
            "different seeds",
        ),
        (
            {
                "vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}),
                "vrp-x.10s.seed1.json": _budget_x(10.0, 1, {"X-n106-k14": (105, 1.0)}),
            },
            "instances the main run has not",
        ),
        (
            {
                "vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}),
                "vrp-x.60s.json": _budget_x(60.0, 0, {"X-n101-k25": (100, 1.0), "X-n106-k14": (105, 1.0)}),
            },
            "the budgets hold different instances",
        ),
        (
            {
                "vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}),
                "vrp-x.10.0s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)}),
            },
            "same set, budget and seed",
        ),
        ({"vrp-x.10s.seed0.json": _budget_x(10.0, 1, {"X-n101-k25": (100, 1.0)})}, "file name says seed 0"),
        ({"cvrp.10s.json": {}}, "expected <set>"),
    ],
)
def test_budget_files_that_do_not_belong_together_are_refused(tmp_path, files, message) -> None:
    _write_budgets(tmp_path / "budgets", files)
    with pytest.raises(SystemExit, match=message):
        budgets.load_budgets(tmp_path / "budgets")


def test_the_budget_sets_are_published_together_and_name_their_engine(tmp_path, monkeypatch) -> None:
    argv = ["publish", str(tmp_path), "--date", "d", "--machine", "m", "--machine-ko", "m"]
    monkeypatch.setattr("sys.argv", argv)
    (tmp_path / "compare").mkdir()
    _write_budgets(tmp_path / "budgets", {"vrp-x.10s.json": _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)})})
    with pytest.raises(SystemExit, match="published together; budgets/ has none of vrptw-solomon"):
        publish_benchmarks.main()


def test_at_best_known_means_at_or_below_it_and_unreferenced_instances_are_named() -> None:
    runs, _ = budgets.budget_runs(
        "vrp-x", _budget_x(10.0, 0, {"X-n101-k25": (100, 0.004), "X-n106-k14": (105, -0.1)}), 10.0
    )
    assert budgets.budget_stats(runs)["atBest"] == 1
    qap = [
        {
            "instance": name,
            "size": 30,
            "qaplib_best_known": best,
            "budget": 10.0,
            "seed": 1,
            "runs": [{"solver": "engine", "objective": 10, "gap_to_qaplib_percent": None if best is None else 0.5}],
        }
        for name, best in (("tai30a", 9), ("esc32a", None))
    ]
    runs, protocol = budgets.budget_runs("qaplib", qap, 10.0)
    assert [run.instance for run in runs] == ["tai30a"] and protocol["unreferenced"] == 1
    entry = {"budgets": {10.0: {"runs": runs, **protocol}}, "spread": {}}
    assert "1 more instances of the run have no reference solution" in budgets.budgets_block(
        "qaplib", entry, BUDGET_ARGS
    )
    summary = budgets.budgets_summary_block({"qaplib": entry}, BUDGET_ARGS)
    assert "left out (1 of QAPLIB (30 to 50 facilities))" in summary
    assert budgets.budgets_dataset("qaplib", entry, BUDGET_ARGS)["leftOut"] == 1


def test_the_budget_tables_need_the_runs_side_by_side_and_refuse_more_than_it_says(tmp_path, monkeypatch) -> None:
    files = {}
    for name in budgets.BUDGET_SETS:
        if name.startswith("vrp"):
            series = {"vrp-x": "x", "vrptw-solomon": "solomon", "vrptw-homberger": "homberger"}[name]
            data = _budget_x(10.0, 0, {"X-n101-k25": (100, 1.0)})
            data["protocol"]["series"] = series
            for row in data["results"]:
                row["instance_class"] = "C1"
            files[f"{name}.10s.json"] = data
        else:
            files[f"{name}.10s.json"] = []
    _write_budgets(tmp_path / "budgets", files)
    argv = ["publish", str(tmp_path), "--date", "d", "--machine", "m", "--machine-ko", "m", "--engine", "e"]
    monkeypatch.setattr("sys.argv", argv)
    with pytest.raises(SystemExit, match="--side-by-side states"):
        publish_benchmarks.main()
    monkeypatch.setattr("sys.argv", [*argv, "--side-by-side", "2"])
    with pytest.raises(SystemExit, match="records 4 runs side by side, more than --side-by-side"):
        publish_benchmarks.main()
