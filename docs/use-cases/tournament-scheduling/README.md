# Tournament scheduling

Give every match slot of a tournament a team, so that no team plays twice on one day or on a day it cannot, all teams play equally often, and every two teams meet equally often.

Derived from the Timefold Quickstarts `tournament-scheduling` example (Apache-2.0), translated and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import tournament_scheduling as ts
from optimaru.tournament_scheduling.models import generate_demo_data

schedule = generate_demo_data()
result = ts.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_soft)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per slot: its `team`, a position in the `teams` list (None = unassigned).

| Field | Meaning |
|---|---|
| team `name` | a team; every team needs its own |
| day `date_index` (>= 0) | a match day |
| `unavailability_penalties`: `team`, `day` | a team that cannot play on a day |
| `team_assignments`: `id`, `day`, `index_in_day` (0) | the slots; `day` is a position in `days` |
| slot `pinned` (false) | the slot keeps its team; it must have one |

A repeated slot id or team name, and a position out of range, raise `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `team_conflict_cost` | `TeamConflictCost` | hard | 1 | per team: pairs of its slots on the same day (`C(c, 2)` per day) |
| `team_unavailability_cost` | `TeamUnavailabilityCost` | hard | 1 | per team: its unavailability entries whose day holds at least one of its slots (per entry, not per slot) |
| `assignment_count_imbalance_cost` | `AssignmentCountImbalanceCost` | medium | 1 | total: unfairness of the number of slots per team, over the teams with at least one |
| `confrontation_count_imbalance_cost` | `ConfrontationCountImbalanceCost` | soft | 1 | total: unfairness of how often each pair of teams meets (both have a slot on one day), over the pairs that meet |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per team: slots the reference plan gave it that now hold another team or none ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard, medium or soft (`level=`).

**Unfairness** is `sqrt(sum(load^2) - sum(load)^2 / n)`, rounded to 6 significant digits (half to even), over the `n` teams or pairs with a load of at least 1. 0 means they all carry the same load.

**A team can end up with no match.** Teams without a slot are not counted in `n`, so leaving a team out can be fairer. The demo has 72 slots and 7 teams: with 7 teams the best medium cost is 1.19523, with 6 teams of 12 slots it is 0, and the solver returns 6. If every team must play, add a constraint for it.

**Medium** counts between hard and soft: one medium unit is 1,000,000 soft (`MEDIUM_SCALE`), and `score_soft` holds both. A weight is in units of the constraint's own level.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape the cost of each team for the first two, and the one total for the two imbalance constraints. `clip=False` on `team_unavailability_cost` charges only the teams that have an unavailability entry.

```python
from optimaru.tournament_scheduling.constraints import ConfrontationCountImbalanceCost, get_constraints

result = ts.solve(schedule, constraints=[
    *get_constraints(),
    ConfrontationCountImbalanceCost(exponent=2, offset=2),   # + (imbalance beyond 2)^2
])
```

## How it searches

- **Start**: slots are filled one by one, in list order, each with its best team.
- **Moves**: change the team of one slot, swap the teams of two, ruin and recreate, and `TeamCountMove`.
- **`TeamCountMove`** (`custom_moves.team_count`, on by default) empties or refills whole teams in one move. It reaches the fairer number of teams that single changes cannot. It assumes the two imbalance constraints at their default weights: turn it off when your picks leave both out, because it then only costs time. Picks without both hard constraints search without it.
- A solve from nothing runs [late acceptance in stages](../../solving.md#late-acceptance-in-stages).

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)).

```python
solved = ts.solve(schedule, time_limit_seconds=5.0, random_seed=42)
seeded = ts.with_initial_solution(schedule, solved.model_dump(mode="json"))
result = ts.solve(seeded, time_limit_seconds=5.0, random_seed=43)
print(result.score_hard, result.score_soft)
```

- Pinned slots keep the team they have on `problem`, whatever the solution says.
- `team` is a position in `teams`. A solution that lists other teams, or the same ones in another order, raises `ValueError`.

`recommend_placements` and `explain_placements` say what giving a slot to another team does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/tournament_scheduling/cpp/ts/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is a team), the medium scale |
| `score/constraint/` | one component per constraint, and the shared `TeamDays` counts in `common.hpp` |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | `validate()`, and the score of a finished schedule built from nothing |
| `solver.hpp`, `solver.cpp` | the engine setup, and `MoveContext`, what a move can read. `construction.difficulty` in the engine settings places the hardest slots first |
| `move/custom/` | one move per file, `<subject>_move.hpp`. The build registers it in every start and gives it a switch in `custom_moves` ([Adding a move](../../adding-a-move.md)). `TeamCountMove` is the example to copy |
| `move/custom/team_count_targets.hpp` | the numbers of teams `TeamCountMove` aims for; a move of your own can include it |

Build and test:

```sh
OPTIMARU_USE_CASES=tournament_scheduling uv sync && uv run pytest -q tests/tournament_scheduling
cmake -B build -DOPTIMARU_USE_CASES=tournament_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/tournament_scheduling/ts_demo 10      # solves the demo for 10 s
```

## Benchmark

[`benchmarks/tournament-scheduling`](../../../benchmarks/tournament-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances. In the latest run (2026-12-27, 30 s per solver, 20 instances) the engine was better on 9 (among them all 8 with 180 slots or more), CP-SAT on 1, and 10 were ties. CP-SAT minimizes a whole-number stand-in for the two imbalance costs ([why](../../../benchmarks/tournament-scheduling/cpsat/README.md#constraints-and-parity-with-the-engine)); both answers are scored by the engine.
