# Sports league scheduling: adding a constraint, step by step

Add a constraint to the league in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `workdayAwayTripCost`: the kilometres between the two teams' homes for every match in a round that is neither a weekend nor a holiday. It moves the long away trips to the weekends. The figures below were measured on 0.20.0.

## How a schedule is scored

- The score is kept per **unit**: one round position (its place in `rounds`) with the matches in it as its **members**. A match without a round (`-1`) is in no unit and scores nothing.
- A move changes one or two matches, so only the rounds they leave and join are scored again.
- Most constraints here compare matches on the same or the next round index, which no single unit owns. Those are **global** and keep one total. The others keep one cost per round.
- Every solve searches on an **assembly**: one component per constraint (`cpp/sls/score/constraint/`), kept current move by move. It is the default one, or the ones you pass as `constraints=`. The search is the same for both.
- The full recompute, `ScoreCalculator::score()` in `cpp/sls/score/calculation/score_calculator.cpp`, scores a finished schedule with the same components, built from nothing. It gives `calculate_score` and the final score of a default solve. The tests compare the incremental score with a fresh one.
- `tests/sports_league_scheduling/cpp/sls_reference.hpp` counts the default score a second way, without the components. `sls_plugin_test` compares the default assembly with it on random plans.

## 1. Change a constraint that exists

```python
import optimaru.sports_league_scheduling as sl
from optimaru.sports_league_scheduling.constraints import (
    AwayToAwayHopCost,
    RepeatMatchOnNextDayCost,
    WorkdayClassicMatchesCost,
    get_constraints,
)

schedule = sl.generate_demo_data()
changed = {
    "workday_classic_matches_cost",
    "repeat_match_on_next_day_cost",
    "away_to_away_hop_cost",
    "away_to_end_hop_cost",
}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    WorkdayClassicMatchesCost(weight=5000),                             # heavier (default 1000)
    RepeatMatchOnNextDayCost(level="soft", weight=500),                 # hard by default
    AwayToAwayHopCost(exponent=2, weight=0.001),                        # the total, squared
]                                                                       # away_to_end_hop_cost: dropped
sl.solve(schedule, time_limit_seconds=10, constraints=picks)
```

`sl.solve()` solves a `LeagueSchedule` in place, and one solved again starts from the solution it holds. Take a new `generate_demo_data()` for every solve you compare.

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.sports_league_scheduling.constraints import score

raw = sl.constraint_costs(schedule, picks)  # raw cost of every constraint: per round, or one total
print(score(raw, picks))                    # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

[`score/constraint/common.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/common.hpp) has a base for each kind of constraint. Pick it by what the constraint compares:

| The constraint is | Base | You write |
| --- | --- | --- |
| a sum of one term per match, read off the match and its own round | `PerMatchConstraint` | `matchCost(schedule, unit, matchIndex)` |
| a sum over pairs of matches on the same or the next round index | `RoundIndexPairConstraint` | `forEachPair(schedule, matchIndex, index, sink)` |
| a penalty on a team's run of home (or away) round indices | `TeamSideRunConstraint` | `teamOf(match)` |
| anything else | `optimaru::MemberChangeGlobalConstraint<LeagueSchedule>` | `reset()`, `on_member_changed()`, `cost()` |

The first is a unit constraint: one raw cost per round. The others are global: one total, and `exponent`, `offset` and `clip` shape that total.

**1. The component**, `optimaru/sports_league_scheduling/cpp/sls/score/constraint/workday_away_trip_cost.hpp`:

```cpp
#ifndef SLS_SCORE_CONSTRAINT_WORKDAY_AWAY_TRIP_COST_HPP
#define SLS_SCORE_CONSTRAINT_WORKDAY_AWAY_TRIP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Off by default (weight 0). Kilometres between the two teams' homes for matches on a workday. Per
// round that is neither a weekend nor a holiday: the summed dist(away, home) of its matches.
struct WorkdayAwayTripCost final : PerMatchConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit WorkdayAwayTripCost(double weight = kDefaultWeight)
        : PerMatchConstraint("workdayAwayTripCost", weight, kDefaultLevel) {}
    double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const override {
        if (schedule.rounds[unit].weekendOrHoliday) return 0.0;
        const Match& match = schedule.matches[matchIndex];
        return static_cast<double>(schedule.distance(match.awayTeam, match.homeTeam));
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_WORKDAY_AWAY_TRIP_COST_HPP
```

Rules for the component:

- The name given to the base is the struct name with a lower-case first letter. Python derives `workday_away_trip_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard` or `Soft`; this use case has no medium level.
- A hard constraint returns whole numbers: a hard contribution is rounded per round, or per total.

**2. The Python spec**, `optimaru/sports_league_scheduling/_constraints/workday_away_trip_cost.py`:

```python
from ..._constraint import Constraint


class WorkdayAwayTripCost(Constraint):
    """Km between the two teams' homes for matches on a workday. Default: soft, weight 0 (off)."""

    name = "workday_away_trip_cost"
    label_en = "Away trip on a workday"
    label_ko = "평일 원정 이동"
    description_en = (
        "Kilometres from the away team's home to the home team's, for every match in a round that is neither "
        "a weekend nor a holiday. One unit of cost is one kilometre; 0 means no away team travels to a "
        "workday match. Off by default (weight 0)."
    )
    description_ko = (
        "평일(주말과 공휴일 제외) 라운드의 경기마다 원정 팀 연고지에서 홈 팀 연고지까지의 거리(km)를 더합니다. "
        "1km가 비용 1이며, 0이면 평일 경기 때문에 이동하는 원정 팀이 없습니다. "
        "기본 가중치가 0이라 가중치를 지정해야 점수에 반영됩니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=sports_league_scheduling
uv sync                                    # rebuilds optimaru.sports_league_scheduling._core
```

The build also rewrites `optimaru/sports_league_scheduling/_catalog.py`, which imports the class and makes its instance `workday_away_trip_cost`. Commit that file with yours.

```python
from optimaru.sports_league_scheduling.constraints import WorkdayAwayTripCost

others = [spec for spec in get_constraints() if spec.name != "workday_away_trip_cost"]
picks = [*others, WorkdayAwayTripCost(weight=1)]
config = sl.SolverConfig()
config.stop.step_limit = 5_000_000
config.run.random_seed = 1
schedule = sl.generate_demo_data()
sl.solve(schedule, config=config, constraints=picks)
print(sum(sl.constraint_costs(schedule, picks)["workday_away_trip_cost"]["costs"]))
```

On the demo league this prints 120,588 km (0.22.0). A default solve of the same length leaves 142,471 km. Only 9 of the 32 rounds are weekends, so most trips stay on workdays whatever the weight.

The constraint is already incremental: the base asks `matchCost` once for the round a match leaves and once for the round it joins.

## 3. Check it

**A test file of its own**, `tests/sports_league_scheduling/test_workday_away_trip_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""workday_away_trip_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.sports_league_scheduling as sl
from optimaru.sports_league_scheduling.constraints import WorkdayAwayTripCost, get_constraints, score


def schedule(*rounds):
    """Team 1 visits team 0 (21 km), team 3 visits team 2 (43 km). Round 1 is the weekend."""
    distance = [[0 if a == b else 10 * (a + 1) + b + 1 for b in range(4)] for a in range(4)]
    return sl.LeagueSchedule(
        [sl.Team(str(t)) for t in range(4)],
        [sl.Round(0), sl.Round(1, weekend_or_holiday=True), sl.Round(2)],
        [sl.Match("a", 0, 1, round=rounds[0]), sl.Match("b", 2, 3, round=rounds[1])],
        distance,
    )


@pytest.mark.parametrize(
    ("rounds", "costs"),
    [
        ((0, 1), [21, 0, 0]),
        ((2, 2), [0, 0, 21 + 43]),
        ((1, -1), [0, 0, 0]),  # on the weekend, and without a round
    ],
)
def test_the_cost_by_hand(rounds, costs):
    assert sl.constraint_costs(schedule(*rounds))["workday_away_trip_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    raw = sl.constraint_costs(schedule(0, 1))
    others = [spec for spec in get_constraints() if spec.name != "workday_away_trip_cost"]
    assert score(raw, [*others, WorkdayAwayTripCost(weight=2)]).soft == score(raw, others).soft - 42


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "workday_away_trip_cost"]
    config = sl.SolverConfig()
    config.stop.step_limit = 5_000
    solved = schedule(-1, -1)
    sl.solve(solved, config=config, constraints=[*others, WorkdayAwayTripCost(weight=2)], full_assert=True)
    # Both matches fit on the weekend.
    assert solved.assignment() == [1, 1]
```

```sh
uv run pytest -q tests/sports_league_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=sports_league_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

The other tests find the new constraint by themselves. `sls_plugin_test` walks at random and solves with every constraint at a weight, and compares each score, and the previewed one, with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `sl.constraint_info()`, and a line to `CHANGELOG.md`.

**On a league of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
sl.solve(sl.generate_demo_data(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a wrong value scores the same.

## 4. Make it cheaper per move

The assembly prices a change of one match's round without making it. A swap of two matches is made, and undone when it is rejected.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-match terms | `PerMatchConstraint` | one `matchCost` call per round | step 2 |
| a sum over pairs of matches on the same or the next round index | `RoundIndexPairConstraint`. It keeps each team's matches by round index (`RoundBuckets`); you hand each pair to `sink` | the two teams' matches on the round indices the match can pair with | [`team_conflict_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/team_conflict_cost.hpp), [`home_to_away_hop_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/home_to_away_hop_cost.hpp) |
| a run of round indices per team | `TeamSideRunConstraint` | the run around the round index that turned occupied or empty; nothing when it stays occupied | [`consecutive_home_matches_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/consecutive_home_matches_cost.hpp) |
| anything else across rounds | `optimaru::MemberChangeGlobalConstraint<LeagueSchedule>`, with your own counters in `on_member_changed()` | what your update costs | [`repeat_match_on_next_day_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/repeat_match_on_next_day_cost.hpp) |

The example is the first row, and nothing is cheaper.

**A global of your own**

- **Answer previews.** One constraint with a weight that cannot price a change before it is made sends every move back to being made and undone. The three bases answer. A global of your own returns true from `supports_change_preview()` and writes `change_preview_cost(schedule, match, from_unit, to_unit)`: its total after the change. The match is still in the round it leaves when this is asked, so leave it out of what you count.
- **Be exactly reversible.** The engine undoes a rejected swap by sending the opposite joins and leaves. `full_assert` (step 3) checks both this and the preview.
- **Sit out at weight 0.** A global at weight 0 is still told about every change, unless it declares `idle_at_weight_zero()` ([`global_constraint.hpp`](../../../core/optimaru/score/constraint/global_constraint.hpp)). A unit constraint at weight 0 costs a move nothing.

**Any constraint** ([Adding a cost](../../adding-a-cost.md#2-the-component) has the full contract)

- **Compute once per solve.** The facts never change during a solve. Build a table in `on_reset()` (call the base's first) for a term that walks a list or a map.
- **Say which units it can charge.** `scoped_units()` returns the units a constraint is ever non-zero for, and the engine skips it on the others. `sl.constraint_costs()` then lists its `units`, and `clip=False` charges only those rounds. No constraint here uses it.
- **Keep raw costs whole numbers**, so that sums stay exact: `static_cast<double>` of an integer.

## 5. Turn it on by default

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- `score()` in `tests/sports_league_scheduling/cpp/sls_reference.hpp`. Add the cost there, without calling the component. `sls_plugin_test` fails until both agree.
- `sls_test.cpp`: the scores of the cases with distances, such as `startToAwayHopCost` (-21).
- `test_constraint_specs.py`: `test_the_hand_instance`; `test_constraints.py`: `test_hops`.
- A line for the constraint in `verifyCatalog()` of `sls_plugin_test.cpp`.
- The table in [README.md](README.md), the score formula in `__init__.py` and the Python docstrings.
- The published results of [`benchmarks/sports-league-scheduling`](../../../benchmarks/sports-league-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed.

```python
import time

import optimaru.sports_league_scheduling as sl
from optimaru.sports_league_scheduling.constraints import get_constraints

steps = 5_000_000
for label, picked, sample in (
    ("default", None, 4),
    ("default, uniform pick", None, 1),
    ("picks", get_constraints(), 4),
):
    schedule = sl.generate_demo_data()
    config = sl.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    config.selection.costliest_match_sample = sample  # 4 is the default
    start = time.perf_counter()
    sl.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:22s} {steps / seconds / 1e6:5.2f} M steps/s  soft {schedule.score.soft}")
```

The first and the last line end on the same soft score: the search is the same. The second makes other moves.

Measured on the demo league (14 teams, 32 rounds, 182 matches), 5 million steps, one thread of an Apple M4 Max, median of five runs, 0.20.0:

| Solve | Million steps per second |
| --- | --- |
| default | 3.30 |
| default, `selection.costliest_match_sample = 1` | 3.54 |
| picks | 3.20 |
| picks and the example at weight 0 | 3.18 |
| picks and the example at weight 1 | 3.04 |
| default with the example (step 5) | 2.99 |

**What it buys**: solve `sl.generate_demo_data()` at the same `time_limit_seconds` over several seeds, with and without the constraint in `constraints`, and compare the scores.

After step 5, `./build/sports_league_scheduling/sls_demo 10` prints every new best of a ten-second solve. Against CP-SAT: `uv run sports-league-scheduling-compare --seconds 10 --workers 8` in `benchmarks/sports-league-scheduling/cpsat` ([README](../../../benchmarks/sports-league-scheduling/README.md)). Both run the default solve only.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/sls/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/sports_league_scheduling/test_<subject>_cost.py` | | new | | |
| `docs/use-cases/sports-league-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| `tests/sports_league_scheduling/cpp/`, `test_constraint_specs.py`, `test_constraints.py` | | | | expected scores |
| `tests/sports_league_scheduling/cpp/sls_reference.hpp` | | | | the same cost |
| `benchmarks/sports-league-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
