# Sports league scheduling: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its ten
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | three C++ test cases, five checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `workdayAwayTripCost` sums the distances in kilometres between teams'
home venues for matches scheduled outside weekends and holidays. It moves the long away trips
to the weekends. Every snippet below was compiled and run, and every figure measured, on
0.20.0, the first release with a single scoring path. Timing results may vary with the solver
version.

## How a schedule is scored

A match is assigned a round. The score is kept per **unit**: one round position (its
place in `rounds`), with the matches assigned to it as its **members**. A match
without a round (`-1`) is in no unit and scores nothing. A move changes one or two
matches, so only the rounds they leave and join are scored again. Most constraints here
compare matches on the same or the next round index (`Round.index`), which no single
unit owns: three of the ten constraints keep one cost per round, seven keep one total.

Every solve scores on an **assembly**: one component per constraint, `cpp/sls/score/constraint/`,
kept current move by move.

| | `sl.solve(schedule)` | `sl.solve(schedule, constraints=[...])` |
| --- | --- | --- |
| Constraints | the ten, at their defaults | the ones you list, with your settings |
| Steps per second | 3.30 million | 3.20 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |

The search is the same for both. Each move takes the costliest of
`selection.costliest_match_sample` random matches (4), a match's cost being what it carries of
the soft constraints at their weights, yours included. A seeded solve with
`get_constraints()` therefore ends on the score of the default solve of the same length.

The speeds are the demo league (14 teams, 32 rounds, 182 matches), 5 million steps,
one thread of an Apple M4 Max; [step 6](#6-measure) has the script.

`ScoreCalculator` (`cpp/sls/score/calculation/score_calculator.cpp`) computes the default score from
nothing. It gives `calculate_score` and the final score of a default solve, and `sls_plugin_test`
checks the default assembly against it on 500 random assignments.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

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
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
    WorkdayClassicMatchesCost(weight=5000),                             # heavier (default 1000)
    RepeatMatchOnNextDayCost(level="soft", weight=500),                 # hard by default
    AwayToAwayHopCost(exponent=2, weight=0.001),                        # the total, squared
]                                                                       # away_to_end_hop_cost: dropped
sl.solve(schedule, time_limit_seconds=10, constraints=picks)
```

`sl.solve()` solves a `LeagueSchedule` in place, and a schedule solved again starts
from the solution it holds: take a new `generate_demo_data()` for every solve you compare.
To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.sports_league_scheduling.constraints import score

raw = sl.constraint_costs(schedule, picks)  # raw cost of every constraint: per round, or one total
print(score(raw, picks))                    # the score those picks give this schedule
```

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/sports_league_scheduling/constraints.py).
Stop here if the constraint you need is one of the ten.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

[`score/constraint/common.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/common.hpp)
has a base for each kind of constraint. Pick the base by what the constraint compares:

| The constraint is | Base | You write |
| --- | --- | --- |
| a sum of one term per match, read off the match and its own round | `PerMatchConstraint` | `matchCost(schedule, unit, matchIndex)` |
| a sum over pairs of matches on the same or the next round index | `RoundIndexPairConstraint` | `forEachPair(schedule, matchIndex, index, sink)` |
| a penalty on a team's run of home (or away) round indices | `TeamSideRunConstraint` | `teamOf(match)` |
| anything else | `optimaru::MemberChangeGlobalConstraint<LeagueSchedule>` | `reset()`, `on_member_changed()`, `cost()` |

The first is a unit constraint: one raw cost per round position. The other three
are global constraints with one total, so a pick's `exponent`, `offset` and `clip`
shape that total and not each round.

The example reads a match and its round, so it is one function. Four edits:

**1. The component**, `optimaru/sports_league_scheduling/cpp/sls/score/constraint/workday_away_trip_cost.hpp`:

```cpp
#ifndef SLS_SCORE_CONSTRAINT_WORKDAY_AWAY_TRIP_COST_HPP
#define SLS_SCORE_CONSTRAINT_WORKDAY_AWAY_TRIP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Soft, off by default (weight 0): workdayAwayTripCost — the kilometres between
// the two teams' homes for a match played on a workday, i.e. a round that is
// neither a weekend nor a holiday: a long away trip belongs on a weekend. Raw
// cost per round position = the summed dist(away, home) of its matches when
// the round is not a weekend/holiday, else 0; 0 = no away team travels to a
// workday match.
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

The name passed to the base, `"workdayAwayTripCost"`, is the struct name with a
lower-case first letter. Python derives `workday_away_trip_cost` from it.

The defaults live in the two constants and nowhere else; Python reads them through
`sl.constraint_info()`. `kDefaultLevel` is `Hard` or `Soft`: this use case has no
medium level, and a pick with `level="medium"` raises `ValueError`. A hard constraint
returns whole numbers, because a hard contribution is rounded per round (or per
total).

**2. The assembly**, `cpp/sls/constraints.hpp`: include the header, name
the constraint in the comment above `defaultConstraints()`, and add one line at its end:

```cpp
    assembly.emplace<WorkdayAwayTripCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.
The catalog lists the unit constraints first and the globals after them, each group
in `emplace` order, so the constraint is the fourth name of `sl.list_constraints()`.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/sports_league_scheduling/_constraints/workday_away_trip_cost.py`:

```python
from ..._constraint import Constraint


class WorkdayAwayTripCost(Constraint):
    """Km between the two teams' homes for matches in a round that is neither a weekend nor a holiday.
    Opt-in: soft, weight 0."""

    name = "workday_away_trip_cost"
    label_en = "Away trip on a workday"
    label_ko = "평일 원정 이동"
    description_en = (
        "Kilometres from the away team's home to the home team's, for every match in a round that is neither "
        "a weekend nor a holiday. One unit of cost is one kilometre; 0 means no away team travels to a "
        "workday match. Opt-in: the default weight is 0."
    )
    description_ko = (
        "주말도 공휴일도 아닌 라운드의 경기마다 원정 팀 연고지에서 홈 팀 연고지까지의 거리(km)를 더합니다. "
        "1km가 비용 1이며, 0이면 평일 경기를 위해 이동하는 원정 팀이 없습니다. "
        "기본 가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
```

**4. Its default instance**, in `optimaru/sports_league_scheduling/constraints.py`: the import `from ._constraints.workday_away_trip_cost import WorkdayAwayTripCost`, `workday_away_trip_cost =
WorkdayAwayTripCost()` with the other instances, that instance in `_DEFAULTS` after
`workday_classic_matches_cost` (the order of `list_constraints()`), and both names
in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=sports_league_scheduling
uv sync                                    # rebuilds optimaru.sports_league_scheduling._core
```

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

On the demo league that sum is 127,370 km. A default solve of the same length
(`constraints=None`) leaves it at 143,522 km. Only 9 of the 32 rounds are weekends,
so most trips stay on workdays whatever the weight.

What the base gave you: `cost()` of a round is the sum of `matchCost` over its
matches, and a move asks `matchCost` once for the round a match leaves and once for the
round it joins, before the match is moved. The constraint is already incremental. The base also adds
the term to the cost of the match that the choice of the next match reads.

## 3. Check it

**Cases worked out by hand**, in `tests/sports_league_scheduling/cpp/sls_plugin_test.cpp`.
One with the other single-component cases in `verifyPartialAssemblies()`:

```cpp
    {  // workdayAwayTripCost alone: team 1 travels d(1,0) = 21 km to the
        // weekday round 0; the match on the weekend round 1 is free.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        s.rounds[1].weekendOrHoliday = true;
        addMatch(s, 0, 1, /*round*/ 0);
        addMatch(s, 2, 3, /*round*/ 1);
        DecomposedCalculator calculator;
        calculator.emplace<WorkdayAwayTripCost>(1.0);
        checkScore("workdayAwayTripCost, a trip on a weekday", scoreWith(calculator, s), 0, -21.0);
    }
```

And two in `verifyRawCostsByHand()`, where every constraint has a case that costs and a
case that costs 0, read with `checkRaw()`.

```sh
cmake -B build -DOPTIMARU_USE_CASES=sports_league_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The counts.** An eleventh constraint fails five checks that count or list the catalog.
Update them:

- `sls_plugin_test.cpp`: `constraint_totals().size() == 10`, and `rows.size() == 10`
  in `verifyCatalog()`. Add the new row there as `rows[3]`; the globals move down by
  one. `rowIs()` expects a constraint that is on by default; make it expect
  `row.default_enabled == (weight > 0.0)`, as vehicle routing's test does;
- `tests/sports_league_scheduling/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list), and `CATALOG`, which
  `test_constraint_info_reports_the_cpp_defaults` and
  `test_constraint_info_matches_the_raw_cost_metadata` read. The first of the two
  also says that every row is on by default.

**Incremental against full.** Solve with every score checked against a full
recompute. It raises `RuntimeError` ("Score corruption: incremental score ... !=
full recompute ...") if a move leaves the score stale:

```python
sl.solve(sl.generate_demo_data(), time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Pick the constraint with a weight for this, as `picks` does. `sls_plugin_test` walks 3,000
random moves and solves under full checks on the default assembly, but there the new
constraint has weight 0 and adds 0 whatever its raw cost is: with a `delta_cost()` made
wrong on purpose, both C++ tests and a `full_assert` solve of `get_constraints()`
still passed, and the solve above raised. To keep the check, add a pick list with
the constraint to `test_full_assert_solves_with_repeats_and_offsets`, and a case by hand
to `tests/sports_league_scheduling/test_constraints.py`.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `sl.constraint_info()`; add the row. Both, the
docstrings in `_core.pyi` and `constraints.py`, and
`benchmarks/sports-league-scheduling/cpsat/README.md` say "the three unit
constraints". The notebook `examples/sports-league-scheduling.ipynb` prints the list.

## 4. Make it cheaper per move

Most moves change the round of one match, and most of those are rejected. The assembly prices
such a change without making it and writes only the ones the search keeps; a swap of two matches
is written, and undone when it is rejected. Either way a constraint is asked once for the round a
match leaves and once for the round it joins. What that call is depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-match terms | `PerMatchConstraint` | one `matchCost` call | step 2 |
| a sum over pairs of matches on the same or the next round index | `RoundIndexPairConstraint`: a shared context, `RoundBuckets`, keeps the matches each team hosts and visits on every round index; you hand each pair to `sink` in `forEachPair()` | one pass over the two teams' matches on the round indices the match can pair with | [`team_conflict_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/team_conflict_cost.hpp), [`home_to_away_hop_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/home_to_away_hop_cost.hpp) |
| a run of round indices per team | `TeamSideRunConstraint` | a walk over the run through the round index that turned occupied or empty (`optimaru::RunRows`); nothing when it stays occupied | [`consecutive_home_matches_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/consecutive_home_matches_cost.hpp) |
| anything else across rounds | `optimaru::MemberChangeGlobalConstraint<LeagueSchedule>`: keep your own counters in `on_member_changed()` | what your update costs | [`repeat_match_on_next_day_cost.hpp`](../../../optimaru/sports_league_scheduling/cpp/sls/score/constraint/repeat_match_on_next_day_cost.hpp) |

**Answer previews.** One constraint at a non-zero weight that cannot price a change before it is
made sends every move back to being written and undone. The three bases answer. A global of your
own opts in with `supports_change_preview()` and writes
`change_preview_cost(schedule, match, from_unit, to_unit)`, its total after the change, as
`repeat_match_on_next_day_cost.hpp` does. The match is still in the round it leaves when
this is asked, so leave it out of what you count.

A global's update must also be exactly reversible: the engine undoes a rejected swap by
sending the opposite joins and leaves. `full_assert` (step 3) checks both.

The example is in the first row, and one call per round is as cheap as a constraint gets.

**Compute once per solve.** The facts never change during a solve, so a term that walks a list
or a map can be a table, built in `on_reset()` (call the base's first) and read in `matchCost`.
The example is three array reads and gains nothing from one.

**Say which units the constraint can charge.** `scoped_units()` returns the units a constraint
is ever non-zero for, and the engine skips it on the others. It changes what a caller sees:
`sl.constraint_costs()` then lists the constraint's `units`, and a pick with `clip=False` charges
those rounds instead of all 32. None of the ten constraints is scoped, and the example is not either.

**A constraint at weight 0 costs a move nothing.** The assembly asks a unit constraint
at weight 0 only when a solve starts and when `sl.constraint_costs()` reports it:
`get_constraints()` now returns eleven constraints, and a solve with them ran at 3.18
million steps per second, against 3.20 with the ten. A global at weight 0 is still sent every
change, unless it declares `idle_at_weight_zero()` (see
[`global_constraint.hpp`](../../../core/optimaru/score/constraint/global_constraint.hpp));
the example is a unit constraint and needs nothing.

**Keep raw costs whole numbers.** Every constraint here counts matches or kilometres, so
sums stay exact and a hard total is never rounded. Return `static_cast<double>` of
an integer.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search
follows the weight by itself, since it scores on the assembly. The full recompute must follow too:
`sls_plugin_test` compares the two on random assignments, so it fails from the moment the
weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1.0;`.
The full recompute reads it as `kSoftWeight<WorkdayAwayTripCost>`, which
fails to compile if the weight is not a whole number or the level is not soft
(`kHardWeight<>` for a hard constraint; both are in `common.hpp`).

**2. The term.** `Breakdown` in `cpp/sls/score/calculation/score_calculator.hpp`
has one member per constraint, named like the constraint: add
`std::int64_t workdayAwayTripCost = 0;`. In `cpp/sls/score/calculation/score_calculator.cpp`, add
`kSoftWeight<WorkdayAwayTripCost> * workdayAwayTripCost` to `Breakdown::softTotal()`,
and the term to the loop over the matches in `computeBreakdown()`:

```cpp
        // soft 11: the away trip to a round outside weekends/holidays.
        if (!schedule.rounds[match.round].weekendOrHoliday)
            b.workdayAwayTripCost += schedule.distance(match.awayTeam, match.homeTeam);
```

The default solve ran at 2.99 million steps per second with the eleventh constraint in it.

**3. What else moves.** A constraint that is on by default changes every default score.
With the edits above the parity checks pass and these fail:

- `sls_test`: six hand-computed scores, "startToAwayHopCost", the three
  "...HopCost (+start/end)", "awayToEndHopCost on the only round" and "sparse
  indices: both boundary hops";
- `sls_plugin_test`: "named edits == the same assembly listed by hand" (the named
  side drops one constraint from the defaults and now keeps the new one), and the catalog
  row of step 3 (weight 0, off by default);
- `test_constraint_specs.py`: `test_the_hand_instance`, and through `CATALOG`
  `test_constraint_info_reports_the_cpp_defaults` and
  `test_weight_none_means_the_component_default`; `test_hops` in
  `test_constraints.py`;
- the tables, the score formula and the "ten" in [README.md](README.md),
  [python.md](python.md), `constraints.py`, `__init__.py`, `_core.pyi`,
  `score_calculator.hpp` and `common.hpp`;
- the CP-SAT model the benchmark compares against,
  `external_solver.sports_league_scheduling` in
  [external-solver](https://github.com/optimaru/external-solver): a plugin class that
  subclasses the spec, in its `constraints.py`, and its entry in `REGISTRY`. Without
  it [`benchmarks/sports-league-scheduling`](../../../benchmarks/sports-league-scheduling)
  no longer compares one objective. Its published results and `CHANGELOG.md` follow.

## 6. Measure

**Steps per second.** The same number of steps with one seed:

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

The first and the last line end on the same soft score. The second makes other moves, so it
ends elsewhere.

| Measured on the demo league, 5 million steps | Million steps per second |
| --- | --- |
| default solve, ten constraints | 3.30 |
| default solve, ten constraints, `selection.costliest_match_sample = 1` | 3.54 |
| picks, ten constraints | 3.20 |
| picks, ten constraints and the constraint of step 2 at weight 0 | 3.18 |
| picks, ten constraints and the constraint of step 2 at weight 1 | 3.04 |
| default solve, eleven constraints (step 5) | 2.99 |

Each figure is the median of five runs.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after: solve
`sl.generate_demo_data()` with `time_limit_seconds` and `random_seed`, with and without
the constraint in `constraints`. `./build/sports_league_scheduling/sls_demo 10` solves the
C++ demo league for ten seconds and prints every new best. Against CP-SAT:
`uv run sports-league-scheduling-compare --seconds 10 --workers 8` in
`benchmarks/sports-league-scheduling/cpsat`
([README](../../../benchmarks/sports-league-scheduling/README.md)). The last two run
the default solve only, so they measure a constraint after step 5.

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/sls/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `cpp/sls/constraints.hpp` | include, `emplace`, comment | | | comment |
| `_constraints/workday_away_trip_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/sports_league_scheduling/cpp/sls_plugin_test.cpp` | | three cases, count, catalog rows | | builder case, catalog row |
| `tests/sports_league_scheduling/test_constraint_specs.py`, `test_constraints.py` | | list, `CATALOG`, cases with the constraint picked | | default scores |
| `docs/use-cases/sports-league-scheduling/README.md`, `python.md`, `_core.pyi` | | table row, lists | | defaults, formula |
| `cpp/sls/score/calculation/score_calculator.hpp`, `cpp/sls/score/calculation/score_calculator.cpp` | | | | `Breakdown` member, the term |
| `tests/sports_league_scheduling/cpp/sls_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/sports-league-scheduling` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
