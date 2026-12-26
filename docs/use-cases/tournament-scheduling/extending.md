# Tournament scheduling: adding a constraint, step by step

Add a constraint to the tournament in six steps, from a change in Python to one that every solve uses by default.
Each step is complete by itself: stop at the first one that does what you need.
The engine's contracts are in [Extending a use case](../../extending.md);
the model and its four constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | tests that work a case out by hand or list the constraints |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-put-it-on-the-default-path) | Turn it on by default | the weight, the term in the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The example is `consecutiveDaysCost`: for every team, the pairs of its slots on two days in a row. It gives every team a day off between two matches. The figures below were measured on 0.20.0.

## How a schedule is scored

- A **unit** is one team; its **members** are the slots given to it. A slot without a team (`-1`) is in no unit and scores nothing.
- A move changes one or two slots, so only the teams they leave and join are scored again.
- The two hard constraints keep one cost per team. The two imbalance constraints compare teams or pairs, so they are **global**: one total each.
- Every solve searches on an assembly of these components (`cpp/ts/score/constraint/`): the default one, `defaultConstraints()`, or the ones you pass as `constraints=`. The moves and the speed are the same.
- A default solve reports the score of the full recompute, `ScoreCalculator::score()` in `cpp/ts/score/calculation/score_calculator.cpp`: the four written out by hand. Tests check that both give the same score.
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

[Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains `weight`, `level`, `exponent`, `offset` and `clip`.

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

// Soft, off by default (weight 0): consecutiveDaysCost — a team playing on
// two days in a row. Raw cost per team = the number of pairs of assignments
// it holds on days whose dateIndex differ by one, so 0 = the team has a day
// off between any two of its matches.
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

**2. The assembly**, `cpp/ts/constraints.hpp`: include the header, and add one line to `defaultConstraints()` after `TeamUnavailabilityCost`:

```cpp
    assembly.emplace<ConsecutiveDaysCost>();
```

Python sees only constraints listed here. At weight 0 it changes no default score. The catalog lists the unit constraints first, so this one is the third row wherever its line goes.

**3. The Python spec**, `optimaru/tournament_scheduling/_constraints/consecutive_days_cost.py`:

```python
from ..._constraint import Constraint


class ConsecutiveDaysCost(Constraint):
    """Pairs of assignments one team has on two days in a row. Opt-in: soft, weight 0."""

    name = "consecutive_days_cost"
    label_en = "Team plays on consecutive days"
    label_ko = "연속된 날의 경기"
    description_en = (
        "A team scheduled on two days in a row. Each pair of a team's assignments on days whose date indexes "
        "differ by one costs 1; 0 means every team has a day off between any two of its matches."
    )
    description_ko = (
        "한 팀이 연속된 이틀에 경기하는 경우입니다. 한 팀의 배정 가운데 날짜 인덱스가 1 차이 나는 두 날의 "
        "배정 쌍마다 비용 1이며, 0이면 모든 팀이 경기와 경기 사이에 하루 이상 쉽니다."
    )
```

**4. Its default instance**, in `optimaru/tournament_scheduling/constraints.py`: the import `from ._constraints.consecutive_days_cost import ConsecutiveDaysCost`, `consecutive_days_cost = ConsecutiveDaysCost()` with the other instances, that instance in `_DEFAULTS` after `team_unavailability_cost` (`_DEFAULTS` is in catalog order), and both names in `__all__`.

Build and use it (`get_constraints` is from step 1):

```sh
export OPTIMARU_USE_CASES=tournament_scheduling
uv sync                                    # rebuilds optimaru.tournament_scheduling._core
```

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

**Cases worked out by hand**, in `verifyRawCostsByHand()` of `tests/tournament_scheduling/cpp/ts_plugin_test.cpp`. `makeBase()` gives day `d` the date `d`:

```cpp
    {  // consecutiveDaysCost, per team: T0 on D0, D1, D2 -> 2 pairs; T1 on
        // D3, D4 -> 1.
        TournamentSchedule positive = makeBase(/*teams*/ 2, /*days*/ 5);
        for (int day : {0, 1, 2}) addAssignment(positive, day, 0);
        for (int day : {3, 4}) addAssignment(positive, day, 1);
        checkRaw("consecutiveDaysCost: 2 and 1 pairs", positive, "consecutiveDaysCost", {2.0, 1.0});
        // Neighbours in the list, not in time: D1 is dateIndex 2.
        TournamentSchedule zero = makeBase(/*teams*/ 2, /*days*/ 2);
        zero.days[1].dateIndex = 2;
        addAssignment(zero, 0, 0);
        addAssignment(zero, 1, 0);
        checkRaw("consecutiveDaysCost: a day off between", zero, "consecutiveDaysCost", {0.0, 0.0});
    }
```

Add a weighted score in `verifyPartialAssemblies()`: T0 on days 0, 1, 2 and 4, `calculator.emplace<ConsecutiveDaysCost>(1.0)`, expected `0hard/-2soft`.

```sh
cmake -B build -DOPTIMARU_USE_CASES=tournament_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The lists of constraints.** The tests list every constraint, so they fail until you add the fifth:

| File | What to add |
| --- | --- |
| `ts_plugin_test.cpp` | the two counts of 4 (`verifyConstraintTotals()`, `verifyCatalog()`); the globals move to `rows[3]` and `rows[4]`. `rowIs()` expects a constraint that is on by default, so check the fields of the new row directly (`!rows[2].default_enabled`) |
| `tests/tournament_scheduling/test_constraint_specs.py` | the name, the instance, the row `("soft", 0.0, True, False, False)`, the name in `UNIT_CONSTRAINTS`, and `[1, 1, 0, 1, 1]` in `test_weight_none_means_the_component_default` |
| [README.md](README.md) | the row in the constraint table, equal to `ts.constraint_info()`, and the text that says which are on by default |
| `constraints.py` | the docstring's "every default is 1" |
| [external-solver](https://github.com/optimaru/external-solver), `external_solver.tournament_scheduling` | a plugin for it, also while it is off: its test compares its list with `ts.list_constraints()`. Say in [`benchmarks/tournament-scheduling/cpsat`](../../../benchmarks/tournament-scheduling/cpsat) whether its cost is the same as the engine's |

**Incremental against full.** Solve with every score checked against a full recompute. A move that leaves the score stale raises `RuntimeError` ("Score corruption: ..."):

```python
ts.solve(generate_demo_data(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Give the constraint a weight here. At weight 0 a stale cost scores the same and nothing fails.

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
    // Once per solve: the date of every assignment, so a pair is one
    // subtraction.
    void on_reset(const TournamentSchedule& schedule) override {
        dateOf_.clear();
        dateOf_.reserve(schedule.teamAssignments.size());
        for (const TeamAssignment& assignment : schedule.teamAssignments)
            dateOf_.push_back(schedule.days[assignment.day].dateIndex);
    }
    // A sum over pairs inside one team, so one assignment adds the others
    // it sits next to in time. The engine then updates the cached cost by
    // this delta instead of calling cost() again.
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

Do this when every solve should use the constraint. `ts_plugin_test` and `ts_test` fail from the moment the weight is not 0 until the full recompute adds the constraint too.

**1. The weight**, in the component: `static constexpr double kDefaultWeight = 1.0;`. It must be a whole number, because the full recompute weighs in `int64`: `kHardWeight<>`, `kMediumWeight<>` and `kSoftWeight<>` in `common.hpp` do not compile otherwise, nor for a constraint on another level.

**2. The neighbours of a day.** The full recompute counts per (team, day), so it needs the days one date away. Add a static function to the component, after `delta_cost()`:

```cpp
    // Per day: the days whose dateIndex differs from its own by one. The
    // full recompute counts the same pairs from it.
    static std::vector<std::vector<int>> neighbourDays(const TournamentSchedule& schedule) {
        std::vector<std::vector<int>> neighbours(schedule.days.size());
        for (std::size_t day = 0; day < schedule.days.size(); ++day) {
            for (std::size_t other = 0; other < schedule.days.size(); ++other) {
                const int gap = schedule.days[day].dateIndex - schedule.days[other].dateIndex;
                if (gap == 1 || gap == -1) neighbours[day].push_back(static_cast<int>(other));
            }
        }
        return neighbours;
    }
```

**3. The full recompute**, in `ScoreCalculator::score()` after the confrontation unfairness, from the per-(team, day) counts `cellCnt`. Then add the weighted total to the soft penalty:

```cpp
    // soft 5: consecutiveDaysCost — per team, the pairs of its assignments on
    // days whose dateIndex differ by one (each pair of days counted once).
    std::int64_t consecutivePairs = 0;
    const std::vector<std::vector<int>> neighbours = ConsecutiveDaysCost::neighbourDays(schedule);
    for (int d = 0; d < dayCount; ++d) {
        for (int next : neighbours[d]) {
            if (next < d) continue;
            for (int t = 0; t < teamCount; ++t) {
                consecutivePairs += static_cast<std::int64_t>(
                                            cellCnt[static_cast<std::size_t>(t) * dayCount + d]) *
                                    cellCnt[static_cast<std::size_t>(t) * dayCount + next];
            }
        }
    }
```

```cpp
    score.soft = combinedSoft(
            static_cast<double>(kMediumWeight<AssignmentCountImbalanceCost>) * medium,
            static_cast<double>(kSoftWeight<ConfrontationCountImbalanceCost>) * soft +
                    static_cast<double>(kSoftWeight<ConsecutiveDaysCost> * consecutivePairs));
```

**4. What states a score at the defaults**, and changes with it

- The row and the weights of step 3.
- Hand-computed scores that put a team on two days in a row, in `ts_test.cpp`, `test_constraints.py`, `verifyMediumLevel()` of `ts_plugin_test.cpp` and `test_the_medium_level_folds_into_soft_at_1e6`.
- `verifyTeamCountMove()` in `ts_test.cpp` and `ts_plugin_test.cpp`: its best schedule has four teams that play every day, which this constraint charges. A default constraint that pulls against the two imbalance constraints is worth teaching `idealPenaltyFor()` in `move/custom/team_count_targets.hpp`.
- The tables and the counts ("four", "2 hard + 1 medium + 1 soft") in [README.md](README.md), [python.md](python.md), `constraints.py`, `__init__.py`, `_core.pyi`, `score_calculator.hpp` and `common.hpp`.
- The published results of [`benchmarks/tournament-scheduling`](../../../benchmarks/tournament-scheduling) and `CHANGELOG.md`.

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
| `cpp/ts/score/constraint/<subject>_cost.hpp` | new | | table, delta | weight, `neighbourDays()` |
| `cpp/ts/constraints.hpp` | include, `emplace` | | | |
| `_constraints/consecutive_days_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/tournament_scheduling/cpp/ts_plugin_test.cpp` | | two cases, counts | | the row, medium fixtures, team-count instance |
| `tests/tournament_scheduling/test_constraint_specs.py` | | lists | | the row, the weights |
| `docs/use-cases/tournament-scheduling/README.md`, `python.md` | | table row | | defaults, counts |
| `cpp/ts/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/tournament_scheduling/cpp/ts_test.cpp`, `test_constraints.py` | | | | expected scores, team-count instance |
| external-solver, `benchmarks/tournament-scheduling` | | the plugin | | results |

Moves and the construction are a different subject: [Extending](README.md#extending) in the guide.
