#!/usr/bin/env python3
"""Check that the installed optimaru takes a move library: build two here and solve with them.

    python3 scripts/check_move_library.py     # the compiler: $CXX, or c++

They are compiled against the headers in the installed package, so this fails when those are not the ones the
extension was built from, or when this machine's compiler lays out objects differently. The first is the guide's
example; the second, tests/moves/any_solution.cpp, counts what its move did, so that a library that is never
asked is noticed.

Run as a script, it imports the installed package and not the checkout's.
"""

from __future__ import annotations

import ctypes
import sys
from pathlib import Path

import optimaru
from optimaru import knapsack, moves
from optimaru.knapsack.models import ItemModel, KnapsackProblemModel

CHECKOUT = Path(__file__).resolve().parent.parent
MODEL = ['-DMODEL_HEADER="ks/model/domain.hpp"', "-DMODEL_SOLUTION=ks::KnapsackProblem"]


def main() -> int:
    problem = KnapsackProblemModel(
        capacity=300,
        items=[
            ItemModel(
                id=f"item-{i}",
                weight=11 + 7 * i % 31,
                value=23 + 13 * i % 37,
                requires=[f"item-{i - 1}"] if i % 3 else [],
            )
            for i in range(60)
        ],
    )
    print(f"the optimaru in {Path(optimaru.__file__).parent}")
    example = moves.build(CHECKOUT / "examples" / "moves" / "knapsack_moves.cpp")
    counting = moves.build(CHECKOUT / "tests" / "moves" / "any_solution.cpp", use_case="knapsack", flags=MODEL)
    before = knapsack.solve(problem, time_limit_seconds=0)
    for library in (example, counting):
        config = knapsack.SolverConfig()
        config.stop.step_limit = 5000
        config.custom_moves.libraries = [library]
        config.custom_moves.library_share = 1.0
        after = knapsack.solve(problem, full_assert=True, config=config)
        scores = [(solution.score_hard, solution.score_soft) for solution in (before, after)]
        print(f"{library}: score {scores[0]} before the search, {scores[1]} after it")
        if scores[1] <= scores[0]:
            print("the search improved nothing", file=sys.stderr)
            return 1
    found = counting.handle.found_count
    found.restype = ctypes.c_long
    print(f"the second one's move found {found()} changes")
    return 0 if found() > 0 else 1


if __name__ == "__main__":
    sys.exit(main())
