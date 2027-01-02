# Sports league scheduling

Give every match of a league a round, so that no team plays twice in one round, no team plays at home or away too often in a row, and the teams travel as little as possible.

Derived from the Timefold Quickstarts `sports-league-scheduling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import sports_league_scheduling as sl

schedule = sl.generate_demo_data()       # 14 teams, 32 rounds, 182 matches
sl.solve(schedule, time_limit_seconds=5.0, random_seed=42)
print(schedule.score)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per match: its `round`, a position in the `rounds` list (-1 = unassigned).

| Field | Meaning |
|---|---|
| team `id`, `name` | a team |
| round `index` (>= 0) | the round's number. Two rounds are consecutive when their indices are |
| round `weekend_or_holiday` (false) | whether derbies belong here |
| match `id`, `home_team`, `away_team` | a match; the teams are positions in `teams` |
| match `classic_match` (false) | the match is a derby |
| `distance_to_team` | km between the teams' home grounds, as a matrix `[from][to]`; empty = all 0 |

- "Next round" means `index + 1`, not the next entry of the list. With the indices 0, 1 and 4 there is a gap after 1, and the teams travel home in it.
- Indices may be far apart (dates written as numbers): only the number of rounds costs memory.
- Two teams or two matches with one id, and a `round` outside -1..number of rounds - 1, raise `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `start_to_away_hop_cost` | `StartToAwayHopCost` | soft | 1 | per round: km the away teams travel to its matches when there is no round `index - 1` (the first round, or the first after a gap) |
| `away_to_end_hop_cost` | `AwayToEndHopCost` | soft | 1 | per round: km the away teams travel home after its matches when there is no round `index + 1` (the last round, or the last before a gap) |
| `workday_classic_matches_cost` | `WorkdayClassicMatchesCost` | soft | 1000 | per round: the derbies in it when it is neither a weekend nor a holiday |
| `team_conflict_cost` | `TeamConflictCost` | hard | 1 | total: match pairs on one round index that share a team (a pair that shares both teams counts once) |
| `consecutive_home_matches_cost` | `ConsecutiveHomeMatchesCost` | hard | 1 | total: the length of every run of 4 or more consecutive home rounds, over all teams (a run of 4 costs 4) |
| `consecutive_away_matches_cost` | `ConsecutiveAwayMatchesCost` | hard | 1 | total: the same for away runs |
| `repeat_match_on_next_day_cost` | `RepeatMatchOnNextDayCost` | hard | 1 | total: matches whose return match is in the next round (once per match) |
| `home_to_away_hop_cost` | `HomeToAwayHopCost` | soft | 1 | total: km from a team's home to the next host after a home round |
| `away_to_away_hop_cost` | `AwayToAwayHopCost` | soft | 1 | total: km between two consecutive hosts of a team that plays away twice |
| `away_to_home_hop_cost` | `AwayToHomeHopCost` | soft | 1 | total: km back home after an away round |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per round: matches the reference plan put there that are now in another round or unassigned ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Each can be hard or soft (`level=`). There is no medium level: `level="medium"` raises `ValueError`.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). They shape each round's cost for the constraints marked "per round", and the one total for the others.

```python
from optimaru.sports_league_scheduling.constraints import AwayToAwayHopCost, get_constraints

sl.solve(schedule, constraints=[
    *get_constraints(),                                        # the defaults
    AwayToAwayHopCost(weight=0.01, exponent=2, offset=1000),  # + 0.01 x (km beyond 1000)^2
])
```

## How it searches

- **Start**: matches are placed one by one, in list order, each in its best round.
- **Moves**: change the round of one match, swap the rounds of two, ruin and recreate, and a [Kempe chain](../../adding-a-move.md#a-kempe-chain-move).
- **The Kempe chain** (`custom_moves.kempe_chain`, on by default) lets two rounds trade a ring of matches that share teams, so every team still plays once in both. A single change or swap would break a full round.
- **Which match to move** (`selection.costliest_match_sample`, 4): of 4 random matches, the one that carries the most soft cost. While a hard constraint is violated, and at 1, the pick is uniform.
- **Which match to swap with** (`selection.nearby_size`, `selection.nearby_probability`): mostly one that shares a team. `nearby_size` 0 (the default) covers all of them; a negative value turns this off.
- The history of late acceptance grows [in stages](../../solving.md#late-acceptance-in-stages).

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)).

```python
from optimaru.sports_league_scheduling.models import LeagueScheduleModel

problem = LeagueScheduleModel.from_core(sl.generate_demo_data())
solved = LeagueScheduleModel.from_core(schedule)                # `schedule` solved above
restart = sl.with_initial_solution(problem, solved).to_core()
sl.solve(restart, time_limit_seconds=5.0, random_seed=43)
print(restart.score)
```

`round` is a position in `rounds`, not a `Round.index`. A solution that lists other rounds, or the same ones in another order, raises `ValueError`.

`recommend_placements` and `explain_placements` say what putting a match in another round does to the score. The `value` of a row is a `Round.index`: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/sports_league_scheduling/cpp/sls/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is a round position) |
| `score/constraint/` | one component per constraint; `common.hpp` has the shared bases |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished schedule built from nothing |
| `move/custom/` | the moves of this use case, one per file ([Adding a move](../../adding-a-move.md)). The build registers each and gives it a switch in `custom_moves`. `kempe_chain_move.hpp` has who clashes with whom |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `construction.difficulty` in its settings places the hardest matches first |

Build and test:

```sh
OPTIMARU_USE_CASES=sports_league_scheduling uv sync && uv run pytest -q tests/sports_league_scheduling
cmake -B build -DOPTIMARU_USE_CASES=sports_league_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/sports_league_scheduling/sls_demo 10      # solves the demo league for 10 s
```

## Benchmark

[`benchmarks/sports-league-scheduling`](../../../benchmarks/sports-league-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances. In the latest run (2026-12-27, 30 s per solver, 20 instances) the engine's score was better on 17 and CP-SAT's on 3, all three with 6 teams.
