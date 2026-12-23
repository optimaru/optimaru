#!/usr/bin/env python3
"""Check that the installed optimaru takes a move library: build one here and solve with it.

    python3 scripts/check_move_library.py     # the compiler: $CXX, or c++

It compiles examples/moves/knapsack_moves.cpp against the headers that the installed package
carries, loads it and lets it take every step of a small knapsack, with every score checked.
So the headers have to be the ones the package's extension was built from, and the compiler
of this machine has to agree with the one that built it on every object the two share.

Python runs a script with the script's own directory on its path and not the current one, so
this imports the installed package and never the checkout's.
"""

from __future__ import annotations

import sys
from pathlib import Path

import optimaru
from optimaru import knapsack, moves
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

EXAMPLE = Path(__file__).resolve().parent.parent / "examples" / "moves" / "knapsack_moves.cpp"


def main() -> int:
    problem = KnapsackProblemModel(
        capacity=300,
        items=[ItemModel(id=f"item-{i}", weight=11 + 7 * i % 31, value=23 + 13 * i % 37) for i in range(60)],
    )
    library = moves.build(EXAMPLE)
    print(f"{library}\nfor the optimaru in {Path(optimaru.__file__).parent}")

    config = knapsack.SolverConfig()
    config.stop.step_limit = 5000
    config.perturbation.enabled = False  # so that the library's move takes every step
    config.custom_moves.libraries = [library]
    config.custom_moves.library_share = 1.0
    before = knapsack.solve(problem, time_limit_seconds=0)
    after = knapsack.solve(problem, full_assert=True, config=config)
    print(f"value {before.total_value} before the search, {after.total_value} after it")
    if after.score_hard != 0 or after.total_value <= before.total_value:
        print("the library's move improved nothing", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
