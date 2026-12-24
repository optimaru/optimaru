# Food packaging: adding a constraint, step by step

Start by adjusting an existing constraint in Python. If you need a new constraint, the
remaining steps show how to implement it, test it and enable it by default. See [Extending a
use case](../../extending.md) for the engine interfaces. Details about the model and its five
constraints are in the [guide](README.md).

| Step | What you do | Files and code to change |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Configure or remove an existing constraint | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Check the score against expected values | two C++ test cases, five checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Reduce scoring time per move | the header, one field of the shared walk |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Measure search speed and solution quality | no code |

The example constraint `beforeIdealEndTimeCost` counts how many minutes early a job finishes.
Its counterpart, `afterIdealEndTimeCost`, measures lateness. What is packaged early has to be
stored until it is due. Every snippet below was compiled and run, and every figure measured,
on 0.20.0, the first with one scoring path. Timing results may vary with the solver version.

## How a schedule is scored

Every line has an ordered list of jobs. Jobs on no line are unassigned, and the engine
sees them as one more list, the unassigned pool. The score is kept per **unit**: one
list, a line or the pool, with its jobs in production order as its **members**. A move
changes one or two lists, and only those are scored again, each as a whole.

Every solve scores on an **assembly**: one component per constraint, `cpp/fp/score/constraint/`.

| | `fp.solve(schedule)` | `fp.solve(schedule, constraints=[...])` |
| --- | --- | --- |
| Constraints | the five, at their defaults | the ones you list, with your settings |
| Steps per second | 3.7 million | 3.7 million |
| Parallel starts | `parallel_solver_count`; where a solve runs several searches (next row), the starts of each go on from the best plan of the one before | the same, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |
| Operators of the lines | reassigned after the search where that cuts cleaning conflicts; with `run.operator_rounds` above 1 the time limit is split into that many searches, and it is done after each. Automatic (0): one search, and five from a plan you gave whose lines share operators | the same, where the new operators score better on your picks |

The speeds are the demo plant (100 jobs, 5 lines), 2 million steps, one thread of an Apple M4 Max;
[step 6](#6-measure) has the script and a larger plant.

The five read one shared context, `LineTimes`
([`line_times.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/line_times.hpp)). It
walks a changed line once and keeps what all five need: the lateness past the two deadlines, the end
of the last job, the minutes produced and the cleaning windows, after every job of the line. Before
a move is made, the engine asks what the changed lines would cost (a **move preview**), and the
context walks each candidate line once, from the first job that is not where it was. A move that is
rejected is never written.

`ScoreCalculator` (`cpp/fp/score/calculation/score_calculator.cpp`) computes the default score from
nothing. It gives `calculate_score` and the final score of a default solve, and `fp_plugin_test`
checks the default assembly against it on 200 random list layouts and over 1,500 random moves.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import AfterIdealEndTimeCost, UnassignedJobsCost, get_constraints

schedule = fp.generate_demo_data()
changed = {"after_ideal_end_time_cost", "unassigned_jobs_cost", "operator_cleaning_conflict_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # keep the other defaults
    AfterIdealEndTimeCost(weight=3),                                    # heavier (default 1)
    UnassignedJobsCost(level="hard"),                                   # medium by default
]                                                                       # operator_cleaning_conflict_cost: dropped
fp.solve(schedule, time_limit_seconds=10, constraints=picks)            # solves the schedule in place
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.food_packaging.constraints import score

raw = fp.constraint_costs(schedule, picks)  # raw cost of every constraint, per line
print(score(raw, picks))                    # the score those picks give this schedule
```

The scoring options (`weight`, `level`, `exponent`, `offset`, `clip`) and repeated constraints
are described in [`constraints.py`](../../../optimaru/food_packaging/constraints.py).
Stop here if the constraint you need is one of the five.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

[`score/constraint/common.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/common.hpp)
has a base for the constraints of one line and a walk that derives the job times. Pick by
what the constraint reads:

| The constraint | Build on | You write | Example to copy |
| --- | --- | --- | --- |
| reads the jobs of one line and their times | `detail::PerLineConstraint` (a `UnitConstraint` of the engine) and `detail::walkChain()` | `cost()` with a callback per job | below |
| spans lines, or counts the jobs on no line | `detail::LineTimesGlobal` (a `GlobalConstraint` of the engine that reads `LineTimes`) | `reset()`, `on_unit_changed()`, `cost()`, and the two preview functions of [step 4](#4-make-it-cheaper-per-move) | [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |

The example reads one line, so it is one function. Four edits:

**1. The component**, `optimaru/food_packaging/cpp/fp/score/constraint/before_ideal_end_time_cost.hpp`:

```cpp
#ifndef FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP
#define FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Soft, off by default (weight 0): beforeIdealEndTimeCost — the minutes a job
// is done before the time it should ideally be done by (Job::idealEndTime),
// the mirror of afterIdealEndTimeCost. Raw cost per line = the sum over its
// jobs of max(0, idealEndTime - end), so 0 = no job on the line ends early.
// What is packaged early has to be stored until it is due.
struct BeforeIdealEndTimeCost final : detail::PerLineConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BeforeIdealEndTimeCost(double weight = kDefaultWeight)
        : detail::PerLineConstraint("beforeIdealEndTimeCost", weight, kDefaultLevel) {}
    double cost(const PackagingSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(schedule, unit)) return 0.0;
        std::int64_t early = 0;
        detail::walkChain(schedule, unit, members,
                          [&](int jobIndex, Minutes /*startCleaning*/, Minutes /*startProduction*/,
                              Minutes end) {
                              const Job& job = schedule.jobs[jobIndex];
                              if (end < job.idealEndTime) early += job.idealEndTime - end;
                          });
        return static_cast<double>(early);
    }
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_BEFORE_IDEAL_END_TIME_COST_HPP
```

The name passed to the base, `"beforeIdealEndTimeCost"`, is the struct name with a
lower-case first letter. Python derives `before_ideal_end_time_cost` from it.

Three things here are this use case's own:

- `cost()` reads the line from `members`, not from the schedule: a move preview asks for a list the
  schedule does not hold yet. The engine hides the pinned jobs at the head of a line and numbers the
  rest its own way, so `members` is neither the whole line nor a list of job indices.
  `detail::walkChain()` takes it as it comes, walks the pinned jobs first and hands the callback job
  indices.
- `detail::walkChain()` gives the cleaning start, the production start and the end of
  every job. A constraint must not read `Job::endDateTime` and the other derived fields: the
  search does not keep them up to date.
- `PerLineConstraint` scopes the constraint to the lines, so the pool is never asked.

The defaults live in the two constants and nowhere else; Python reads them through
`fp.constraint_info()`. `kDefaultLevel` is `Hard`, `Medium` or `Soft`, and the weight is
in units of that level. A medium constraint states its weight in medium units
(`afterIdealEndTimeCost`, `unassignedJobsCost`: 1): the domain folds the medium level
into the engine's score itself (`kMediumFold` in `domain.hpp`:
`engine.soft = medium * 10^10 + soft`), so no weight carries the 10^10. A hard constraint
returns whole numbers, because a hard contribution is rounded per line.

**2. The assembly**, `cpp/fp/constraints.hpp`: include the header, and add
one line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<BeforeIdealEndTimeCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/food_packaging/_constraints/before_ideal_end_time_cost.py`:

```python
from ..._constraint import Constraint


class BeforeIdealEndTimeCost(Constraint):
    """Minutes by which a job is done before its ideal end time. Opt-in: soft, weight 0.

    The mirror of `after_ideal_end_time_cost`: what is packaged early has to be stored."""

    name = "before_ideal_end_time_cost"
    label_en = "Job done before its ideal end time"
    label_ko = "이상적 종료 시각보다 이른 종료"
    description_en = (
        "Minutes by which an assigned job ends before its ideal end time (ideal_end_time), summed "
        "over the jobs of every line. One unit of cost is one minute early; 0 means no assigned job "
        "ends before its ideal time."
    )
    description_ko = (
        "라인에 배정된 작업이 이상적인 종료 시각(ideal_end_time)보다 일찍 끝난 시간(분)을 모든 라인에 걸쳐 "
        "더합니다. 1분 일찍 끝날 때마다 비용 1이며, 0이면 이상적인 종료 시각보다 일찍 끝나는 작업이 없습니다."
    )
```

**4. Its default instance**, in `optimaru/food_packaging/constraints.py`: the import `from ._constraints.before_ideal_end_time_cost import BeforeIdealEndTimeCost`, `before_ideal_end_time_cost =
BeforeIdealEndTimeCost()` with the other instances, that instance in `_DEFAULTS`
after `squared_makespan_cost` (the per-line constraints come first, the two globals last,
as `list_constraints()` reports them), and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=food_packaging
uv sync                                    # rebuilds optimaru.food_packaging._core
```

```python
from optimaru.food_packaging.constraints import BeforeIdealEndTimeCost

others = [spec for spec in get_constraints() if spec.name != "before_ideal_end_time_cost"]
picks = [*others, BeforeIdealEndTimeCost(weight=1000)]
config = fp.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
schedule = fp.generate_demo_data()
fp.solve(schedule, config=config, constraints=picks)
print(sum(fp.constraint_costs(schedule, picks)["before_ideal_end_time_cost"]["costs"]))
```

On the demo plant that sum is 72,795 minutes. A default solve of the same length
(`constraints=None`) leaves it at 185,821. The price is on the same soft level: the
squared makespans grow from 97 to 150 million, because a job can only end later by
queueing behind more jobs.

What the engine does with the one function: for a move preview it writes out each changed line's
candidate members and calls `cost()` on them; when the move is made it calls `cost()` again for the
lines it changed and replaces what they contributed. Nothing else is asked of the constraint.

## 3. Check it

**Cases worked out by hand**, in `tests/food_packaging/cpp/fp_plugin_test.cpp`, next
to the other raw costs in `verifyRawCostsByHand()`: one violating and one clean, as
every constraint has there. `rawCosts()` returns one cost per list, the lines and then
the pool:

```cpp
    {
        // Line 0: J0 ends 200 (ideal 500) -> 300 early, J1 ends 350 (ideal
        // 400) -> 50 early. Line 1's job ends at 100, exactly when it is due.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 500, BIG}, {PA_S, 150, 400, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "beforeIdealEndTimeCost") == Costs{350.0, 0.0, 0.0},
              "beforeIdealEndTimeCost: [300 + 50, 0, pool 0]");
    }
    {
        // The same chain with each job due no later than it ends.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 250, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "beforeIdealEndTimeCost") == Costs{0.0, 0.0, 0.0},
              "beforeIdealEndTimeCost: [0, 0, 0] no job ends before its ideal time");
    }
```

```sh
cmake -B build -DOPTIMARU_USE_CASES=food_packaging && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The counts.** A sixth constraint fails five checks that count or list the catalog.
Update them:

- `fp_plugin_test.cpp`: `constraint_totals().size() == 5` in `verifyConstraintTotals()`,
  and `rows.size() == 5` in `verifyCatalog()`. Add the new row there, before
  `operatorCleaningConflictCost`. `rowIs()` expects a constraint that is on by default, so
  check the new row's fields directly (`!rows[3].default_enabled`);
- `tests/food_packaging/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list), and `EXPECTED_INFO`, which
  `test_constraint_info_reports_the_cpp_defaults` and
  `test_weight_none_means_the_component_default` read. The first of the two also
  asserts that every row is on by default.

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
schedule = fp.generate_demo_data()
fp.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Run it once more with the constraint picked twice (`BeforeIdealEndTimeCost(weight=1000),
BeforeIdealEndTimeCost(weight=1, exponent=2)`): the engine computes the raw cost of a
repeated pick once, and this checks that too. The 1,500 random moves of
`fp_plugin_test` run on the default assembly, where the constraint is at weight 0 and asked
on no move, so they say nothing about it.

**The tables.** The constraint tables in [README.md](README.md) and
[python.md](python.md) must equal `fp.constraint_info()`; add the row, and the file to
the list in [cpp.md](cpp.md). The notebook `examples/food-packaging.ipynb` prints the
constraint list, and the docstrings of `_core.pyi` name the constraints.

## 4. Make it cheaper per move

The component of step 2 walks each candidate line itself, after `LineTimes` has walked it for the
other five. The times are the same, so the term can be summed in that one walk. Measured with the
constraint at weight 1000 (million steps per second):

| The constraint as | demo | 300 jobs, 10 lines |
| --- | --- | --- |
| step 2: a walk of its own | 2.9 | 2.2 |
| a field of the shared walk, below | 4.0 | 3.2 |
| the five constraints without it, for reference | 3.7 | 2.6 |

A solve with another constraint visits other schedules, so the last row is a reference, not a
baseline. The first two make the same moves and end on the same score.

**Sum it in the shared walk.** In
[`line_times.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/line_times.hpp), a field
of `LineTimes::State`:

```cpp
        std::int64_t beforeIdealEnd = 0;
```

and its term at the end of `Walker::step()`, where `state.end` is the end of the job:

```cpp
            state.beforeIdealEnd += std::max<Minutes>(0, job.idealEnd - state.end);
```

`State` is what the context keeps after every job, so a candidate line starts from the right sum
without another line of code. The component then reads the field. Its base becomes
`detail::LineTimesConstraint<BeforeIdealEndTimeCost>`, in the struct and in the constructor, and
`cost()` gives way to:

```cpp
    static std::int64_t of(const Line& /*line*/, const detail::LineTimes::State& times) {
        return times.beforeIdealEnd;
    }
```

The base answers both `cost()` and the preview from it. The walk now adds the term in every solve,
also where the constraint is not picked. That is one subtraction per job; a term that costs more
than that is better left in a component of its own.

What each kind of constraint costs:

| The constraint is | Use | Per preview | Example to copy |
| --- | --- | --- | --- |
| a sum over one line's jobs, with work of its own | `PerLineConstraint` and `walkChain()` | the candidate line written out, and one walk of it | step 2 |
| a sum over one line's jobs and their times | `LineTimesConstraint` and a field of `LineTimes::State` | a term in the walk all share | [`after_ideal_end_time_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/after_ideal_end_time_cost.hpp) |
| a total over the lines | `LineTimesGlobal` that keeps one number per line in `on_unit_changed()` | one subtraction per changed line | [`unassigned_jobs_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/unassigned_jobs_cost.hpp) |
| about pairs of jobs on different lines | `LineTimesGlobal` that keeps a number per pair of lines and reprices only the changed lines' pairs | the changed lines' pairs with the lines they meet | [`operator_cleaning_conflict_cost.hpp`](../../../optimaru/food_packaging/cpp/fp/score/constraint/operator_cleaning_conflict_cost.hpp) |

**Answer the preview in a global.** The engine prices a move before it is made only when every global
constraint in the assembly says what its total would be: `supports_preview()` and `preview_cost()`,
or, without writing the candidate lists out, `supports_piecewise_preview()` and
`piecewise_preview_cost()`. One global that does not answer sends the whole assembly back to
applying every move, scoring it and undoing the rejected ones. The scores stay right; the
speed does not: with that answer taken out of `unassignedJobsCost`, the demo plant ran at 1.2
million steps per second instead of 3.7.

**Leave out a constraint that cannot fire.** `operatorCleaningConflictCost` is 0 by construction
when every line has an operator of its own, which is the demo plant: 5 lines, 5 operators. It
says so with `costs_nothing()`, looked up once per solve, and the previews then do not ask it.

**Compute once per solve.** A term that reads only facts can be a table built in
`on_reset()`. Call the base's `on_reset()` first: it builds the scope.

**Keep raw costs whole numbers.** Every constraint here counts minutes, so sums stay exact
and a hard total is never rounded. Return `static_cast<double>` of an integer count.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search follows
the weight by itself, since it scores on the assembly. The full recompute must follow too:
`fp_plugin_test` compares the two on random layouts and random moves, so it fails from the moment
the weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 1000.0;`.
It must be a whole number, because the full recompute adds in `int64`, and it
must keep the soft total below 10^10, where the medium level starts (`domain.hpp`).

**2. The full recompute**, `cpp/fp/score/calculation/score_calculator.cpp` and its header. Include the
component, read its weight next to the others (`kBeforeIdealEndWeight`), add it and
its level to the two `static_assert`s, give `ConstraintBreakdown` a member named after
the constraint, add `kBeforeIdealEndWeight * beforeIdealEndTimeCost` to the soft level in
`toScore()`, and add the term to the loop over the jobs in `ScoreCalculator::analyze()`:

```cpp
        // beforeIdealEndTimeCost (soft): the mirror image.
        if (job.endDateTime < job.idealEndTime)
            breakdown.beforeIdealEndTimeCost += job.idealEndTime - job.endDateTime;
```

`fp_plugin_test` has a check per component against `ConstraintBreakdown` in
`verifyConstraintTotals()`; add the new member's.

The default solve ran at 4.0 million steps per second with the sixth constraint in it, against
3.7 with five: it visits other schedules, so the two speeds are not the cost of the term.

**3. What else moves.** A constraint that is on by default changes every default score:

- twelve checks failed here beside the catalog row of step 3 and
  `test_constraint_info_reports_the_cpp_defaults`: five hand-computed scores in
  `tests/food_packaging/cpp/fp_test.cpp`, four in `test_constraints.py`, two in
  `test_models.py` and one in `test_initial_solution.py`. Their jobs end before their ideal end
  times, most of which are set far in the future, and the expected results did not count that;
- the tables and the "five" in [README.md](README.md), [python.md](python.md),
  [cpp.md](cpp.md), `constraints.py`, `__init__.py`, `_core.pyi`, `common.hpp` and
  `score_calculator.hpp`;
- the CP-SAT model the benchmark compares against, `external_solver.food_packaging` in
  [external-solver](https://github.com/optimaru/external-solver): a plugin that
  subclasses the Python spec and takes its defaults from `constraint_info()`. Without
  the same constraint there,
  [`benchmarks/food-packaging`](../../../benchmarks/food-packaging) no longer compares
  one objective;
- the published results in `benchmarks/food-packaging/README.md`, and `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps with one seed:

```python
import time

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import get_constraints

steps = 2_000_000
for label, picked in (("default", None), ("picks", get_constraints())):
    schedule = fp.generate_demo_data()  # solve() works in place, so every run gets a fresh plant
    config = fp.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    start = time.perf_counter()
    fp.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:8s} {steps / seconds / 1e6:5.2f} M steps/s  {schedule.score}")
```

Both lines end on the same score: same seed, same steps, same scoring.

| Measured, median of seven runs, by CPU time (million steps per second) | Demo plant: 100 jobs, 5 lines | `generate_demo_data(10, 300)`: 300 jobs, 10 lines |
| --- | --- | --- |
| default solve, five constraints | 3.7 | 2.5 |
| picks, five constraints | 3.7 | 2.6 |
| picks, five + the constraint of step 2 at weight 0 (`get_constraints()`) | 3.7 | 2.6 |
| picks, five + the constraint of step 2 at weight 1000 | 2.9 | 2.2 |
| picks, five + the constraint of step 4 at weight 1000 | 4.0 | 3.2 |
| default solve, six constraints (step 5) | 4.0 | 3.3 |

All rows were taken in one session on a machine that was not idle, which is why they count CPU time
and not the wall time the script prints; read a difference of a few percent as noise. Compare two
rates only when the two solves end on the same score: then they made the same moves, and the
difference is the scoring.

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    schedule = fp.generate_demo_data()
    fp.solve(schedule, time_limit_seconds=5, random_seed=seed, constraints=picks)
    print(seed, schedule.score)
```

This use case has no C++ quality bench. Pass `constraints=None` to compare the default
solve after step 5, from two checkouts, each with its own build. Against CP-SAT:
`uv run food-packaging-compare --seconds 10 --workers 8` in
`benchmarks/food-packaging/cpsat`
([README](../../../benchmarks/food-packaging/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/fp/score/constraint/<subject>_cost.hpp` | new | | base, `of()` | weight |
| `cpp/fp/score/constraint/line_times.hpp` | | | the field and its term | |
| `cpp/fp/constraints.hpp` | include, `emplace` | | | |
| `_constraints/before_ideal_end_time_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/food_packaging/cpp/fp_plugin_test.cpp` | | cases, counts | | breakdown check, catalog row |
| `tests/food_packaging/test_constraint_specs.py` | | lists | | defaults |
| `docs/use-cases/food-packaging/README.md`, `python.md`, `cpp.md` | | table row | | defaults |
| `cpp/fp/score/calculation/score_calculator.cpp`, `cpp/fp/score/calculation/score_calculator.hpp` | | | | the term |
| `tests/food_packaging/cpp/fp_test.cpp`, `test_constraints.py`, `test_models.py`, `test_initial_solution.py` | | | | expected scores |
| external-solver, `benchmarks/food-packaging` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
