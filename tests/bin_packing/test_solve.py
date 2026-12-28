import json
import random
from pathlib import Path

import pytest

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import (
    BinCapacityCost,
    ColorConflictCost,
    ItemConflictCost,
    UsedBinsCost,
    get_constraints,
)
from optimaru.bin_packing.models import BinPackingProblemModel

from .._picks import replace_default
from .._settings import set_setting

WEB_DEMO = Path(__file__).parent / "fixtures" / "web_demo.json"


# Also the small problem of tests/_problems.py.
def web_demo() -> bp.BinPackingProblem:
    return BinPackingProblemModel.model_validate(json.loads(WEB_DEMO.read_text())).to_core()


def test_web_sample_reaches_the_eight_bin_lower_bound():
    """746 total weight on capacity 100 needs 8 bins."""
    problem = web_demo()
    assert sum(item.weight for item in problem.items) == 746
    config = bp.SolverConfig()
    config.stop.time_limit_seconds = 10
    config.stop.target_score = (0, -8.0)
    config.run.random_seed = 7
    assert bp.solve(problem, config=config).score == bp.Score(0, -8.0)
    assert problem.bins_used() == 8
    assert all(load > 0 for load in problem.bin_loads())  # compacted, no gaps


def test_web_sample_with_constraints_reaches_the_same_optimum():
    problem = web_demo()
    config = bp.SolverConfig()
    config.stop.time_limit_seconds = 10
    config.stop.target_score = (0, -8.0)
    config.run.random_seed = 7
    assert bp.solve(problem, config=config, constraints=get_constraints()).score == bp.Score(0, -8.0)


def test_on_new_best_reports_step_and_score():
    seen = []
    problem = web_demo()
    bp.solve(problem, time_limit_seconds=1.0, random_seed=3, on_new_best=lambda step, score: seen.append((step, score)))
    assert seen
    assert all(isinstance(step, int) and isinstance(score, bp.Score) for step, score in seen)
    assert [score for _, score in seen] == sorted(score for _, score in seen)
    assert seen[-1][1] == problem.score


def test_stop_at_first_feasible_stops_early():
    problem = web_demo()
    bp.solve(problem, time_limit_seconds=30.0, random_seed=3, stop_at_first_feasible=True)
    assert problem.score.hard == 0


def test_step_count_limit_makes_the_search_deterministic():
    def run():
        problem = web_demo()
        config = bp.SolverConfig()
        config.stop.step_limit = 3000
        config.run.random_seed = 9
        bp.solve(problem, config=config)
        return problem.assignment(), problem.score

    assert run() == run()


def test_constraints_path_scores_with_the_picks():
    problem = web_demo()
    picks = replace_default(get_constraints(), "used_bins_cost", UsedBinsCost(weight=5))
    config = bp.SolverConfig()
    config.stop.step_limit = 2000
    config.run.random_seed = 2
    score = bp.solve(problem, config=config, constraints=picks).score
    assert score == bp.calculate_score(problem, picks)
    assert score.soft == -5 * problem.bins_used()


def test_empty_problem_scores_zero_and_clears_the_seed():
    problem = bp.BinPackingProblem(10, [], warm_start=True)
    assert bp.solve(problem, time_limit_seconds=0.0).score == bp.Score()
    assert problem.warm_start is False


@pytest.mark.parametrize(
    ("attribute", "value"),
    [
        ("run.parallel_solver_count", 0),
        ("acceptance.late_acceptance_size", -1),
        ("stop.time_limit_seconds", -1.0),
        ("custom_moves.empty_bin_candidates", 0),
        ("custom_moves.repack_partner_bins", -1),
        ("ruin_recreate.rewards", [1.0]),
    ],
)
def test_solver_config_refuses_bad_values(attribute, value):
    with pytest.raises(ValueError):
        set_setting(bp.SolverConfig(), attribute, value)


def test_solver_config_takes_its_settings_by_group():
    assert bp.SolverConfig(stop={"time_limit_seconds": 0}).stop.time_limit_seconds == 0
    with pytest.raises(TypeError, match=r"spent_limit_seconds is now SolverConfig\.stop\.time_limit_seconds"):
        bp.SolverConfig(spent_limit_seconds=0)


def test_a_raising_on_new_best_stops_every_parallel_worker():
    """Four workers and a 30 s budget: the callback's exception stops the other workers too and reaches the caller
    at once.
    """
    import time

    def boom(_step, _score):
        raise RuntimeError("boom")

    started = time.monotonic()
    with pytest.raises(RuntimeError, match="boom"):
        bp.solve(web_demo(), time_limit_seconds=30.0, parallel_solver_count=4, on_new_best=boom)
    assert time.monotonic() - started < 10.0


def test_a_worker_thread_that_cannot_start_raises_instead_of_aborting():
    """Worker thread 1 fails to start (a test seam): the running worker is joined and the error raised at once."""
    import time

    from optimaru.bin_packing import _core

    _core._fail_worker_thread_start(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            bp.solve(web_demo(), time_limit_seconds=30.0, parallel_solver_count=4)
        assert time.monotonic() - started < 10.0
    finally:
        _core._fail_worker_thread_start(-1)


def coloured_instance(seed: int = 20261031, count: int = 120) -> bp.BinPackingProblem:
    """Weights 10..60 on capacity 100, about 40% of the items in one of 4 colours, 10 conflict pairs. Seed 20261031
    needs at least 43 bins (4288 / 100).
    """
    rng = random.Random(seed)
    for _ in range(60):  # a burn-in, kept so the instance stays the same
        rng.randint(1, 10)
    for j in range(1, 60):
        rng.sample(range(j), min(j, rng.choice([0, 1, 1, 2])))
    items = []
    for index in range(count):
        item = {"id": f"I{index:03d}", "weight": rng.randint(10, 60)}
        if rng.random() < 0.4:
            item["color"] = rng.choice(["red", "blue", "green", "yellow"])
        items.append(item)
    conflicts = []
    for _ in range(10):
        first, second = rng.sample(range(count), 2)
        conflicts.append({"first": items[first]["id"], "second": items[second]["id"]})
    data = {"bin_capacity": 100, "items": items, "conflicts": conflicts}
    return BinPackingProblemModel.model_validate(data).to_core()


def test_repack_moves_close_the_bins_colours_and_conflicts_keep_open():
    """EmptyBinMove alone ends at 45 or 46 bins on this instance. TradeMove is off, because it closes these bins
    too.
    """
    bins = {}
    for repack in (True, False):
        problem = coloured_instance()
        config = bp.SolverConfig()
        config.stop.step_limit = 50_000
        config.run.random_seed = 1
        config.custom_moves.repack = repack
        config.custom_moves.trade = False
        config.acceptance.fill_tie_break = False
        score = bp.solve(problem, config=config).score
        assert score.hard == 0
        bins[repack] = problem.bins_used()
    assert bins[True] <= 44
    assert bins[True] < bins[False]


def clashes_left(separate: bool, seed: int) -> int:
    """The hard cost after 300 steps from all items in as few bins as their weight needs,
    colours and conflicts ignored, with the change, swap and separate moves only."""
    problem = coloured_instance()
    problem.set_assignment([index % 44 for index in range(problem.item_count())])
    problem.warm_start = True
    config = bp.SolverConfig()
    config.stop.step_limit = 300
    config.run.random_seed = seed
    config.perturbation.enabled = False
    config.custom_moves.empty_bin = config.custom_moves.repack = config.custom_moves.trade = False
    config.custom_moves.separate = separate
    bp.solve(problem, config=config, constraints=[ColorConflictCost(), ItemConflictCost(), UsedBinsCost()])
    return -problem.score.hard


def test_separate_moves_clear_the_clashes_in_fewer_steps():
    """Same seeds and steps, the move on and off."""
    on = [clashes_left(True, seed) for seed in range(5)]
    off = [clashes_left(False, seed) for seed in range(5)]
    assert all(with_move <= without for with_move, without in zip(on, off, strict=True))
    assert sum(on) < sum(off)


def test_separate_moves_keep_the_incremental_score_right():
    problem = coloured_instance()
    config = bp.SolverConfig()
    config.stop.step_limit = 20_000
    config.run.random_seed = 1
    config.custom_moves.separate = True
    score = bp.solve(problem, config=config, full_assert=True).score
    assert score == bp.calculate_score(problem)


def triplets(triples: int, seed: int) -> bp.BinPackingProblem:
    """Items that fill `triples` bins of capacity 1000 three at a time, as in Falkenauer's triplets: 380..490, then
    250..half of the rest, then the rest.
    """
    rng = random.Random(seed)
    weights = []
    for _ in range(triples):
        first = rng.randint(380, 490)
        second = rng.randint(250, (1000 - first) // 2)
        weights += [first, second, 1000 - first - second]
    rng.shuffle(weights)
    items = [{"id": f"I{index:03d}", "weight": weight} for index, weight in enumerate(weights)]
    return BinPackingProblemModel.model_validate({"bin_capacity": 1000, "items": items}).to_core()


def test_trades_and_the_fill_tie_break_fill_every_bin_of_a_triplet_instance():
    """Without TradeMove and the fill tie-break the search stays at 11 bins, where the construction ends."""
    problem = triplets(10, seed=1)
    config = bp.SolverConfig()
    config.stop.step_limit = 20_000
    config.run.random_seed = 1
    assert bp.solve(problem, config=config).score == bp.Score(0, -10.0)
    assert problem.bins_used() == 10


def test_parallel_starts_each_follow_their_own_packing():
    """The tie-break reads the packing its own start searches."""
    problem = triplets(10, seed=1)
    config = bp.SolverConfig()
    config.stop.step_limit = 20_000
    config.run.random_seed = 1
    config.run.parallel_solver_count = 2
    assert bp.solve(problem, config=config).score == bp.Score(0, -10.0)
    assert sorted(problem.bin_loads()) == [1000] * 10


def test_parallel_starts_construct_their_own_packing_with_and_without_a_list():
    """Start i > 0 shuffles the items of equal weight, so four starts without a search can beat one."""

    def constructed(seed, starts, constraints=None):
        problem = web_demo()
        options = {"random_seed": seed, "parallel_solver_count": starts, "constraints": constraints}
        return bp.solve(problem, time_limit_seconds=0, **options).score, problem.assignment()

    one = [constructed(seed, 1) for seed in range(6)]
    four = [constructed(seed, 4) for seed in range(6)]
    assert any(several[0] > single[0] for several, single in zip(four, one))
    assert [constructed(seed, 1, get_constraints()) for seed in range(6)] == one
    assert [constructed(seed, 4, get_constraints()) for seed in range(6)] == four


def test_the_fill_tie_break_keeps_on_new_best_to_the_score():
    """The fill decides between equal scores inside the search only: every reported score is a whole number of
    bins, better than the one before.
    """
    seen = []
    problem = triplets(10, seed=1)
    config = bp.SolverConfig()
    config.stop.step_limit = 20_000
    config.run.random_seed = 1
    config.run.on_new_best = lambda _step, score: seen.append(score)
    bp.solve(problem, config=config)
    assert seen[-1] == bp.Score(0, -10.0)
    assert all(score.soft == int(score.soft) for score in seen)
    assert all(later > earlier for earlier, later in zip(seen, seen[1:], strict=False))


@pytest.mark.parametrize("shaped", [False, True])
def test_full_assert_solve_with_the_macro_moves(shaped):
    """Checks the incremental score after every move, on the default and on a re-weighted assembly."""
    problem = coloured_instance(seed=7, count=40)
    picks = (
        [BinCapacityCost(weight=2), ColorConflictCost(exponent=2.0), ItemConflictCost(), UsedBinsCost(weight=3)]
        if shaped
        else None
    )
    config = bp.SolverConfig()
    config.run.full_assert = True
    config.stop.step_limit = 3000
    config.run.random_seed = 3
    score = bp.solve(problem, config=config, constraints=picks).score
    assert score == bp.calculate_score(problem, picks)
    assert all(item.bin >= 0 for item in problem.items)


def test_stop_at_first_feasible_stops_whatever_the_soft_total():
    """Soft weights of 1e21 put the score far below -1e18 at the first feasible solution. The solve must still stop
    there: only the hard level counts.
    """
    import dataclasses
    import time

    import optimaru.bin_packing as package
    from optimaru.bin_packing.constraints import get_constraints

    info = {row.name: row for row in package.constraint_info()}

    def heavy(spec):
        row = info[spec.name]
        soft_penalty = row.default_level == "soft" and row.default_enabled and not row.reward
        return dataclasses.replace(spec, weight=1e21) if soft_penalty else spec

    seen = []
    started = time.monotonic()
    package.solve(
        web_demo(),
        time_limit_seconds=30.0,
        random_seed=1,
        stop_at_first_feasible=True,
        on_new_best=lambda _step, score: seen.append(score),
        constraints=[heavy(spec) for spec in get_constraints()],
    )
    assert time.monotonic() - started < 20.0
    assert seen[-1].hard == 0 and seen[-1].soft < -1e18
