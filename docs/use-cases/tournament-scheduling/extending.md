# Tournament scheduling: adding a constraint, step by step

Add a constraint to the tournament in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, one Python class |
| [3](#3-check-it) | Prove it right | one test file, one row in the guide |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the scores the tests state |
| [6](#6-measure) | Show what it costs and what it buys | no code |

You write no name into a list. The build makes the lists of constraints and moves from the files (`scripts/catalog.py`), in the order of the file names.

The example is `consecutiveDaysCost`: for every team, the pairs of its slots on two days in a row. It gives every team a day off between two matches. The figures below were measured on 0.20.0.

## How a schedule is scored

- A **unit** is one team; its **members** are the slots given to it. A slot without a team (`-1`) is in no unit and scores nothing.
- A move changes one or two slots, so only the teams they leave and join are scored again.
- The hard constraints keep one cost per team. The imbalance constraints compare teams or pairs, so they are **global**: one total each.
- Every solve searches on an assembly of these components (`cpp/ts/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. The moves and the speed are the same.
- The full recompute, `ScoreCalculator::score()` in [`score_calculator.cpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/calculation/score_calculator.cpp), scores a finished schedule with the same components, built from nothing. The tests compare the incremental score with it.
- The two hard constraints share `TeamDays` (`common.hpp`): how many slots each team holds on each day, kept current with every move.
- `TeamCountMove` aims for the team counts that suit the two imbalance constraints at their default weights (`idealPenaltyFor()`), whatever the assembly holds. The assembly's score then accepts or refuses the result.

## 1. Change a constraint that exists

```python
import optimaru.tournament_scheduling as ts
from optimaru.tournament_scheduling.constraints import ConfrontationCountImbalanceCost, TeamUnavailabilityCost, get_constraints
from optimaru.tournament_scheduling.models import generate_demo_data

schedule = generate_demo_data()
changed = {"confrontation_count_imbalance_cost", "team_unavailability_cost", "assignment_count_imbalance_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    ConfrontationCountImbalanceCost(weight=10),                         # heavier (default 1)
    TeamUnavailabilityCost(level="soft"),                               # hard by default
]                                                                       # assignment_count_imbalance_cost: dropped
result = ts.solve(schedule, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.tournament_scheduling.constraints import score

raw = ts.constraint_costs(result.to_core(), picks)  # raw cost of every constraint, per team or one total
print(score(raw, picks))                            # the score those picks give this schedule
```

[Constraints: names and knobs](../../constraints.md) explains `weight`, `level`, `exponent`, `offset` and `clip`.

## 2. A new constraint from one function

A constraint is a struct in its own header. It returns a **raw cost**: positive for a violation, 0 for none. The engine applies the weight and the level.

Pick the base ([`score/constraint/common.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/constraint/common.hpp)) by what the constraint is:

| The constraint is | Base | You write |
| --- | --- | --- |
| a sum per team, read off the team's own slots | `TsUnitConstraint` (`optimaru::UnitConstraint<TournamentSchedule>`) | `cost(schedule, unit, members)` |
| the same, with a delta from the team's slots per day | `TeamDaysConstraint` (the two hard constraints) | `cost()`, and `delta_cost()` from `days()` |
| a statistic across teams or team pairs | `MemberChangeGlobalConstraint` | `reset()`, `on_member_changed()` and `cost()` |

The example counts pairs inside one team, so it is the first.

**1. The component**, `optimaru/tournament_scheduling/cpp/ts/score/constraint/consecutive_days_cost.hpp`:

```cpp
#ifndef TS_SCORE_CONSTRAINT_CONSECUTIVE_DAYS_COST_HPP
#define TS_SCORE_CONSTRAINT_CONSECUTIVE_DAYS_COST_HPP

#include "ts/score/constraint/common.hpp"

namespace ts {

// Off by default (weight 0). A team playing on two days in a row. Per team: the pairs of its
// assignments on days whose dateIndex differs by one.
struct ConsecutiveDaysCost final : TsUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ConsecutiveDaysCost(double weight = kDefaultWeight)
        : TsUnitConstraint("consecutiveDaysCost", weight, kDefaultLevel) {}
    double cost(const TournamentSchedule& schedule, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t pairs = 0;
        for (std::size_t i = 0; i < members.size(); ++i) {
            for (std::size_t j = i + 1; j < members.size(); ++j) {
                if (inARow(schedule, members[i], members[j])) ++pairs;
            }
        }
        return static_cast<double>(pairs);
    }

private:
    static bool inARow(const TournamentSchedule& schedule, int left, int right) {
        const int gap = schedule.days[detail::dayOf(schedule, left)].dateIndex -
                        schedule.days[detail::dayOf(schedule, right)].dateIndex;
        return gap == 1 || gap == -1;
    }
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_CONSECUTIVE_DAYS_COST_HPP
```

Rules for the component:

- A slot's `day` is a position in `days`; time is `Day::dateIndex`. Two days next to each other in the list can be two dates apart.
- The name given to the base is the struct name with a lower-case first letter. Python derives `consecutive_days_cost` from it.
- `kDefaultWeight` and `kDefaultLevel` are declared here and nowhere else. The level is `Hard`, `Medium` or `Soft`.
- The weight is in units of that level. The engine applies the 10^6 of the medium level (`kMediumFold` in [`domain.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/model/domain.hpp)), so no weight carries it.
- A hard constraint returns whole numbers: a hard contribution is rounded.

**2. The Python spec**, `optimaru/tournament_scheduling/_constraints/consecutive_days_cost.py`:

```python
from ..._constraint import Constraint


class ConsecutiveDaysCost(Constraint):
    """Pairs of assignments one team has on two days in a row. Default: soft, weight 0 (off)."""

    name = "consecutive_days_cost"
    label_en = "Team plays on consecutive days"
    label_ko = "연속된 날의 경기"
    description_en = (
        "A team scheduled on two days in a row. Each pair of a team's assignments on days whose date indexes "
        "differ by one costs 1; 0 means every team has a day off between any two of its matches."
    )
    description_ko = (
        "한 팀이 이틀 연속 경기하는 경우입니다. 같은 팀의 배정 두 개가 날짜 인덱스로 1 차이 나면 그 쌍마다 "
        "비용이 1이며, 0이면 모든 팀이 경기 사이에 하루 이상 쉽니다."
    )
```

The file name is the class name in snake_case, for the header too. At weight 0 the constraint changes no default score.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=tournament_scheduling
uv sync                                    # rebuilds optimaru.tournament_scheduling._core
```

The build also rewrites `optimaru/tournament_scheduling/_catalog.py`, which imports the class and makes its instance `consecutive_days_cost`. Commit that file with yours.

```python
from optimaru.tournament_scheduling.constraints import ConsecutiveDaysCost

others = [spec for spec in get_constraints() if spec.name != "consecutive_days_cost"]
picks = [*others, ConsecutiveDaysCost(weight=1)]
for picked in (picks, others, None):
    config = ts.SolverConfig()
    config.stop.step_limit = 1_000_000
    config.run.random_seed = 1
    result = ts.solve(generate_demo_data(), config=config, constraints=picked)
    print(sum(ts.constraint_costs(result.to_core(), picks)["consecutive_days_cost"]["costs"]))
```

On the demo this prints 34 with the constraint, and 40 without it and for a default solve. All three use six teams of 12 slots: medium outweighs a weight of 1 on soft, so the constraint only chooses among the six-team schedules.

The engine calls `cost()` again for the team a slot leaves and the team it joins, so the constraint is right after any move.

## 3. Check it

**A test file of its own**, `tests/tournament_scheduling/test_consecutive_days_cost.py`: cases worked out by hand, one of them free of cost, and a solve that compares every score with a full recompute.

```python
"""consecutive_days_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.tournament_scheduling as ts
from optimaru.tournament_scheduling.constraints import ConsecutiveDaysCost, get_constraints, score

OTHERS = [spec for spec in get_constraints() if spec.name != "consecutive_days_cost"]


def played(slots, dates=(0, 1, 2, 3, 4)):
    """Two teams; every slot is (day, team), where a day is a position in `dates`."""
    return ts.TournamentSchedule(
        [ts.Team("A"), ts.Team("B")],
        [ts.Day(date) for date in dates],
        [],
        [ts.TeamAssignment(i, day, team=team) for i, (day, team) in enumerate(slots)],
    )


@pytest.mark.parametrize(
    ("schedule", "costs"),
    [
        (played([(0, 0), (1, 0), (2, 0), (3, 1), (4, 1)]), [2, 1]),
        (played([(0, 0), (2, 0), (4, 0), (1, 1)]), [0, 0]),
        (played([(0, 0), (1, 0)], dates=(0, 2)), [0, 0]),  # neighbours in the list, not in time
    ],
)
def test_the_cost_by_hand(schedule, costs):
    assert ts.constraint_costs(schedule)["consecutive_days_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    schedule = played([(0, 0), (1, 0), (2, 0), (4, 0)])
    raw = ts.constraint_costs(schedule)
    assert score(raw) == (0, 0)
    assert score(raw, [*OTHERS, ConsecutiveDaysCost(weight=3)]) == (0, -6)


def test_a_solve_keeps_the_score_right():
    config = ts.SolverConfig()
    config.stop.step_limit = 2_000
    picks = [*OTHERS, ConsecutiveDaysCost(weight=2)]
    schedule = played([(day, -1) for day in range(4)])
    ts.solve(schedule, config=config, constraints=picks, full_assert=True)
    assert (schedule.score.hard, schedule.score.soft) == (0, 0)  # the two teams take turns
```

```sh
uv run pytest -q tests/tournament_scheduling tests/test_constraints_contract.py
cmake -B build -DOPTIMARU_USE_CASES=tournament_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure        # ts_test and ts_plugin_test
```

The other tests find the new constraint by themselves. `ts_plugin_test` walks at random with every constraint at a weight and compares the score with a fresh calculation.

**The row in the guide.** Add one to the constraint table of [README.md](README.md), equal to `ts.constraint_info()`, and a line to `CHANGELOG.md`.

A maintainer adds the constraint to the independent scorer, `tests/tournament_scheduling/reference_tournament_scheduling.py`, after your pull request.

**On a schedule of your own**, solve with every score checked the same way. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ts.solve(generate_demo_data(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here, as `picks` does. At weight 0 a stale cost scores the same and nothing fails.

## 4. Make it cheaper per move

A move costs one call for the team a slot leaves and one for the team it joins, for every constraint with a weight. A unit constraint at weight 0 costs a move nothing.

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum per team that is not a sum of per-slot terms (a clamp, an "at least one") | `cost()` alone, `scoped_units()` if only some teams can be charged | `cost()` over the team | [`team_unavailability_cost.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/constraint/team_unavailability_cost.hpp) |
| a sum over pairs of one team's slots | `cost()`, `supports_delta()` and `delta_cost()` | one pass over the team's other slots | [`team_conflict_cost.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/constraint/team_conflict_cost.hpp) |
| a statistic across teams or team pairs | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs | [`assignment_count_imbalance_cost.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/constraint/assignment_count_imbalance_cost.hpp), [`confrontation_count_imbalance_cost.hpp`](../../../optimaru/tournament_scheduling/cpp/ts/score/constraint/confrontation_count_imbalance_cost.hpp) |

The example is the second row. With `cost()` alone the engine compares every pair of a touched team: 780 pairs for a team of 40 slots, twice per move.

- **`delta_cost()`** returns what one slot adds given the others. It must equal `cost(with the slot) - cost(without it)` exactly. The slot itself may or may not be in `members`, so skip it.
- **Compute once per solve.** The facts never change during a solve, so the date of each slot can be a table. `on_reset()` runs when the objective is rebuilt.
- **Keep raw costs whole numbers**, so that sums stay exact.

In the header, after the constructor; `cost()` keeps the loop of step 2 and calls `inARow(members[i], members[j])`:

```cpp
    void on_reset(const TournamentSchedule& schedule) override {
        dateOf_.clear();
        dateOf_.reserve(schedule.teamAssignments.size());
        for (const TeamAssignment& assignment : schedule.teamAssignments)
            dateOf_.push_back(schedule.days[assignment.day].dateIndex);
    }
    // One assignment adds a pair for each of the team's others a day before or after it.
    bool supports_delta() const override { return true; }
    double delta_cost(const TournamentSchedule& /*schedule*/, int /*unit*/,
                      const std::vector<int>& members, int entity) const override {
        std::int64_t pairs = 0;
        for (int assignment : members) {
            if (assignment != entity && inARow(assignment, entity)) ++pairs;
        }
        return static_cast<double>(pairs);
    }

private:
    bool inARow(int left, int right) const {
        const int gap = dateOf_[left] - dateOf_[right];
        return gap == 1 || gap == -1;
    }

    std::vector<int> dateOf_;  // per assignment: the dateIndex of its day
```

Million steps per second on the instance of step 6, with `custom_moves.team_count` off (with it on, that move takes most of each step, and both columns read 0.34 on the first row):

| Picked | Step 2: `cost()` alone | Step 4: delta and table |
| --- | --- | --- |
| the four and the constraint at weight 1 | 1.11 | 2.71 |
| `get_constraints()`, the constraint at its default weight 0 | 3.65 | 3.65 |
| the four, without the constraint | 3.67 | 3.64 (the same code) |

A `MemberChangeGlobalConstraint` with a count per (team, date) would need no pass over the team, but it means something else: `exponent` and `offset` then shape the one total instead of each team's count.

## 5. Put it on the default path

Do this when every solve should use the constraint. Set the weight in the component: `static constexpr double kDefaultWeight = 1.0;`. What states a score at the defaults changes with it:

- Expected scores in `ts_test.cpp`, `ts_plugin_test.cpp` and the Python tests, and the check of step 3 that says the constraint is off.
- `verifyTeamCountMove()` in `ts_test.cpp` and `ts_plugin_test.cpp`: its best schedule has four teams that play every day, which this constraint charges. A default constraint that pulls against the imbalance constraints is worth teaching `idealPenaltyFor()` in `move/custom/team_count_targets.hpp`.
- The independent scorer, `tests/tournament_scheduling/reference_tournament_scheduling.py`, which the tests compare the default score with.
- The tables in [README.md](README.md) and [python.md](python.md), the C++ comments and the Python docstrings, which say weight 0.
- The published results of [`benchmarks/tournament-scheduling`](../../../benchmarks/tournament-scheduling) and `CHANGELOG.md`. The CP-SAT model of the benchmark stays as it is, because [external-solver](https://github.com/optimaru/external-solver) is frozen. Say so in the pull request: the benchmark then compares two objectives.

## 6. Measure

**Steps per second**: the same number of steps and one seed. The demo is too small to show the cost of a pair loop, so the script builds the benchmark's `xlarge` instance (800 slots, 20 teams, 100 days):

```python
import random
import time

import optimaru.tournament_scheduling as ts
from optimaru.tournament_scheduling.constraints import get_constraints


def tournament(day_count=100, per_day=8, penalty_count=200, team_count=20):
    """The benchmark's xlarge instance: the same seeded draw of unavailable days."""
    rng = random.Random(0)
    penalties = []
    while len(penalties) < penalty_count:
        team, day = int(rng.random() * team_count), int(rng.random() * day_count)
        if (team, day) not in penalties:
            penalties.append((team, day))
    return ts.TournamentSchedule(
        [ts.Team(f"Team {t + 1}") for t in range(team_count)],
        [ts.Day(d) for d in range(day_count)],
        [ts.UnavailabilityPenalty(team, day) for team, day in penalties],
        [ts.TeamAssignment(d * per_day + i, d, i) for d in range(day_count) for i in range(per_day)],
    )


def solve(steps, picked, team_count_moves=True):
    schedule = tournament()
    config = ts.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    config.custom_moves.team_count = team_count_moves
    start = time.process_time()
    ts.solve(schedule, config=config, constraints=picked)
    return time.process_time() - start, (schedule.score.hard, schedule.score.soft)


steps = 1_000_000
for label, picked in (("default", None), ("get_constraints", get_constraints())):
    start_up, _ = solve(1, picked)  # the construction heuristic
    seconds, score = solve(steps, picked)
    print(f"{label:16s} {steps / (seconds - start_up) / 1e6:5.2f} M steps/s  {score}")
```

Both lines end on the same score. If they differ after a change, the default assembly and `get_constraints()` no longer agree.

Measured on `xlarge`, 1 million steps, CPU time, median of five runs, one thread of an Apple M4 Max, 0.20.0. A figure moved by up to 5% between runs.

| Solve | Million steps per second | with `custom_moves.team_count` off |
| --- | --- | --- |
| default, four constraints | 0.56 | 3.60 |
| `get_constraints()`, four constraints | 0.56 | |
| four + the constraint at weight 1, step 2 | 0.34 | 1.11 |
| four + the constraint at weight 1, step 4 | 0.34 | 2.71 |
| default, five constraints (step 5) | 0.35 | 2.72 |

`TeamCountMove` takes most of the step time and buys a better end: after 1 million seeded steps the default solve ends on soft -6.8313 with it and on -9.94194 without.

**What it buys**: compare the scores at the same budget over several seeds, with and without the constraint, on the script's instance: `ts.solve(tournament(), time_limit_seconds=10, random_seed=seed)`. Against CP-SAT, at the defaults ([README](../../../benchmarks/tournament-scheduling/README.md)):

```sh
cd benchmarks/tournament-scheduling/cpsat
export OPTIMARU_USE_CASES=tournament_scheduling    # keep it set: uv rebuilds when it changes
uv sync
uv run tournament-scheduling-compare --seconds 10 --workers 8
```

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/ts/score/constraint/<subject>_cost.hpp` | new | | table, delta | weight |
| `_constraints/<subject>_cost.py` | new | | | "off" in the text |
| `_catalog.py` | rewritten by the build | | | |
| `tests/tournament_scheduling/test_<subject>_cost.py` | | new | | expected scores |
| `docs/use-cases/tournament-scheduling/README.md`, `CHANGELOG.md` | | a row, a line | | defaults |
| the other tests in `tests/tournament_scheduling/`, the reference scorer | | | | expected scores, cases |
| `benchmarks/tournament-scheduling` | | | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
