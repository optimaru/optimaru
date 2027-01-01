"""The separate move: what it does on a small packing, and on and off with the same seeds and steps."""

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import ColorConflictCost, ItemConflictCost, UsedBinsCost

from .test_solve import coloured_instance


def solve_with_separate(
    problem: bp.BinPackingProblem, on: bool, steps: int, seed: int, constraints=None
) -> bp.BinPackingProblem:
    """A search from the problem's own packing with the change, swap and separate moves only, every score checked."""
    problem.warm_start = True
    config = bp.SolverConfig()
    config.stop.step_limit = steps
    config.run.random_seed = seed
    config.perturbation.enabled = False
    config.custom_moves.empty_bin = config.custom_moves.repack = config.custom_moves.trade = False
    config.custom_moves.separate = on
    return bp.solve(problem, config=config, constraints=constraints, full_assert=True)


def clashes_left(on: bool, seed: int) -> int:
    """The clashes after 300 steps from a packing into 44 bins that ignores them. The weight does not count here."""
    problem = coloured_instance()
    problem.set_assignment([index % 44 for index in range(problem.item_count())])
    picks = [ColorConflictCost(), ItemConflictCost(), UsedBinsCost()]
    return -solve_with_separate(problem, on, 300, seed, picks).score.hard


def test_it_takes_two_reds_apart():
    items = [bp.Item("A", 3, color="red"), bp.Item("B", 5, color="red"), bp.Item("C", 4, color="red"), bp.Item("D", 6)]
    problem = bp.BinPackingProblem(10, items)
    problem.set_assignment([0, 0, 1, 2])  # only D's bin takes a red, and by weight only A
    solved = solve_with_separate(problem, True, 1_000, 1)
    assert solved.score == bp.Score(0, -3)


def test_it_clears_the_clashes_in_fewer_steps():
    on = [clashes_left(True, seed) for seed in range(5)]
    off = [clashes_left(False, seed) for seed in range(5)]
    assert sum(on) < sum(off)
