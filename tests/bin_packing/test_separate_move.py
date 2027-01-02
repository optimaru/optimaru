"""The separate move: what it does on a small packing, and on and off with the same seeds and steps."""

import pytest

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import ColorConflictCost, ItemConflictCost, UsedBinsCost

from .._settings import step_limited
from .test_solve import coloured_instance


def solve_with_separate(
    problem: bp.BinPackingProblem, on: bool, steps: int, seed: int, constraints=None, **moves: float
) -> bp.BinPackingProblem:
    """A search from the problem's own packing with the change, swap and separate moves only, every score checked."""
    problem.warm_start = True
    config = step_limited(bp, steps)
    config.run.random_seed = seed
    config.perturbation.enabled = False
    config.custom_moves.empty_bin = config.custom_moves.repack = config.custom_moves.trade = False
    config.custom_moves.separate = on
    for name, value in moves.items():
        setattr(config.moves, name, value)
    return bp.solve(problem, config=config, constraints=constraints, full_assert=True)


def clashes_left(on: bool, seed: int) -> int:
    """The clashes after 300 steps from a packing into 44 bins that ignores them. The weight does not count here."""
    problem = coloured_instance()
    problem.set_assignment([index % 44 for index in range(problem.item_count())])
    picks = [ColorConflictCost(), ItemConflictCost(), UsedBinsCost()]
    return -solve_with_separate(problem, on, 300, seed, picks).score.hard


@pytest.mark.parametrize(("on", "score"), [(False, bp.Score(-1, -1)), (True, bp.Score(0, -2))])
def test_it_takes_two_reds_apart(on, score):
    """Both reds are in one bin. A swap trades two items between bins, so only the new move can part them."""
    problem = bp.BinPackingProblem(10, [bp.Item("A", 3, color="red"), bp.Item("B", 5, color="red")])
    problem.set_assignment([0, 0])
    assert solve_with_separate(problem, on, 1_000, 1, change_weight=0).score == score


def test_it_clears_the_clashes_in_fewer_steps():
    on = [clashes_left(True, seed) for seed in range(5)]
    off = [clashes_left(False, seed) for seed in range(5)]
    assert sum(on) < sum(off)
