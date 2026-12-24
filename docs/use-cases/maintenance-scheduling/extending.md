# Maintenance scheduling: adding a constraint, step by step

Six steps, from a change that needs no build to a constraint every solve scores by default.
Each step is complete by itself, so stop at the first one that does what you need.
The engine contracts behind the steps are in [Extending a use case](../../extending.md);
the model and its six constraints are in the [guide](README.md).

| Step | What you do | What it touches |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | Reweight, drop, re-level or shape a constraint that exists | a Python call |
| [2](#2-a-new-constraint-from-one-function) | Add a constraint, off by default | one header, two lines of C++, one Python class |
| [3](#3-check-it) | Prove it right | two C++ test cases, six checks that count or list the catalog |
| [4](#4-make-it-cheaper-per-move) | Cut what it costs per move | the header |
| [5](#5-turn-it-on-by-default) | Turn it on by default | the full recompute |
| [6](#6-measure) | Show what it costs and what it buys | no code |

The steps build one example: `weekendSpanCost`, the Saturdays and Sundays a job stays open across,
between its first and its last working day. A job left open over a weekend keeps its site out of
service on days nobody works on it. Every snippet below was compiled and run, and every figure
measured, on 0.20.0, the first with one scoring path. A later change to the solver moves the
figures, not the steps.

## How a schedule is scored

A job is assigned a crew and a start date, packed into one value, `crewDate` (see
[Domain encoding](README.md#domain-encoding)). The score is kept per **unit**: one
`crewDate`, a (start date, crew) cell of the grid, with the jobs placed there as its
**members**. An unassigned job belongs to no unit and scores nothing. A move changes
one or two jobs, so only the cells they leave and join are scored again.

Every solve scores on an **assembly**: one component per constraint, `cpp/mnt/score/constraint/`,
kept current move by move.

| | `mnt.solve(schedule)` | `mnt.solve(schedule, constraints=[...])` |
| --- | --- | --- |
| Constraints | the six, at their defaults | the ones you list, with your knobs |
| Steps per second | 5.24 million | 5.70 million |
| Parallel starts | `parallel_solver_count` | `parallel_solver_count`, each start on its own copy of the picks (the C++ overload `Solver::solve(problem, calculator)`: one start) |
| Guided moves | `selection.window_value_probability`, `selection.hot_job_probability` | none |

The speeds are the benchmark's `large` instance (48 jobs, 5 crews, 80 start dates),
2 million steps, one thread of an Apple M4 Max; [step 6](#6-measure) has the script.
The guided moves (a start date from the job's own window, a job from a tag conflict) aim at the
six defaults, which your picks may leave out or price differently, so a solve with picks
searches without them ([`solver.cpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/solver.cpp)).

`ScoreCalculator` (`cpp/mnt/score/calculation/score_calculator.cpp`) computes the default score from
nothing. It gives `calculate_score` and the final score of a default solve, and `mnt_plugin_test`
checks the default assembly against it on 400 random assignments.

## 1. Change a constraint that exists

To configure existing constraints in Python, pass the constraints with any settings you want to override:

```python
import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import AfterIdealEndDateCost, TagConflictCost, get_constraints

schedule = mnt.generate_demo_data("LARGE", 20_454)  # a fixed Monday; the default is next Monday
changed = {"after_ideal_end_date_cost", "tag_conflict_cost", "before_ideal_end_date_cost"}
picks = [
    *[spec for spec in get_constraints() if spec.name not in changed],  # the others as they are
    AfterIdealEndDateCost(weight=10_000),                               # lighter (default 1,000,000)
    TagConflictCost(level="hard"),                                      # soft by default
]                                                                       # before_ideal_end_date_cost: dropped
result = mnt.solve(schedule, time_limit_seconds=10, constraints=picks)
```

To try weights without solving again, score a finished schedule with other picks:

```python
from optimaru.maintenance_scheduling.constraints import score

raw = mnt.constraint_costs(result, picks)  # raw cost of every constraint, per cell or one total
print(score(raw, picks))                   # the score those picks give this schedule
```

The knobs (`weight`, `level`, `exponent`, `offset`, `clip`) and picking a constraint twice
are described in [`constraints.py`](../../../optimaru/maintenance_scheduling/constraints.py).
`level` is `"hard"` or `"soft"`: this use case has no medium level, and
`level="medium"` raises `ValueError`. Stop here if the constraint you need is one of the six.

## 2. A new constraint from one function

A constraint is a component: a struct in its own header that returns a **raw cost**, a
number that is positive for a violation and 0 for none. Weight and level are
applied by the engine.

[`score/constraint/common.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp)
has two bases, one per kind of constraint here. Pick by what the constraint compares:

| The constraint | Base | You write | Example to copy |
| --- | --- | --- | --- |
| a sum of one term per job, from the job and its cell (crew, start date, end date) | `PerJobConstraint` | `jobCost(job, days)` | [`before_ideal_end_date_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/before_ideal_end_date_cost.hpp) |
| jobs that share an owner (a crew, a tag) on the same day, which spans cells | `DayOverlapConstraint<Days>` | nothing but the constructor for crews (`CrewDays`) and tags (`TagDays`); for another owner, a context like them | [`tag_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/tag_conflict_cost.hpp) |

The four date constraints use the first, the two conflict constraints the second. A constraint that
fits neither is the engine's `UnitConstraint` or `GlobalConstraint` directly ([Extending a use
case](../../extending.md)). `days` is the `[start, end)` run of calendar days the job covers in the
cell; the end date is exclusive and skips weekends, so a five-day job from a Monday ends on the
Saturday.

The example is a term per job. Four edits:

**1. The component**, `optimaru/maintenance_scheduling/cpp/mnt/score/constraint/weekend_span_cost.hpp`:

```cpp
#ifndef MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP
#define MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Soft, off by default (weight 0): weekendSpanCost — the weekend days a job
// stays open across. Raw cost per (start date, crew) cell = the summed
// calendar days its jobs span beyond their working days, i.e. the Saturdays
// and Sundays between a job's first and last working day; 0 = every job
// there starts and ends within one working week. A job left open over a
// weekend keeps its site out of service on days nobody works on it.
struct WeekendSpanCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit WeekendSpanCost(double weight = kDefaultWeight)
        : PerJobConstraint("weekendSpanCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return days.length() - job.durationInDays;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_WEEKEND_SPAN_COST_HPP
```

The name passed to the base, `"weekendSpanCost"`, is the struct name with a lower-case
first letter. Python derives `weekend_span_cost` from it.

The defaults live in these two constants and nowhere else; Python reads them through
`mnt.constraint_info()`, and so does the CP-SAT model of the benchmark. `kDefaultLevel`
is `Hard` or `Soft`; the domain maps 1:1 onto the engine's score (`int64` hard, `double`
soft) and has no medium level to fold. The weight is in units of that level, and the
soft weights of the six constraints make a ladder: a day early costs 1, a tag-conflict day
1,000, a day late 1,000,000. A new soft constraint takes its place on that ladder by its
weight. `jobCost` returns whole days, so both totals stay exact.

**2. The assembly**, `cpp/mnt/constraints.hpp`: include the header, and add one
line at the end of `defaultConstraints()`:

```cpp
    assembly.emplace<WeekendSpanCost>();
```

A constraint has to be in `defaultConstraints()` for Python to see it. With
`kDefaultWeight = 0.0` it is there and scores nothing until a caller gives it a
weight, so no default solve changes and the full recompute stays as it is.
`list_constraints()` lists the per-job constraints first and the two global ones after them,
wherever the `emplace` line sits.

**3. The Python spec**, a file of its own (one spec class per file), `optimaru/maintenance_scheduling/_constraints/weekend_span_cost.py`:

```python
from ..._constraint import Constraint


class WeekendSpanCost(Constraint):
    """Weekend days a job stays open across. Opt-in: soft, weight 0."""

    name = "weekend_span_cost"
    label_en = "Jobs open over a weekend"
    label_ko = "주말에 걸친 작업"
    description_en = (
        "Weekend days between the first and the last working day of an assigned job, summed over the "
        "jobs. One unit of cost is one Saturday or Sunday a job stays open across; 0 means every job "
        "starts and ends within one working week."
    )
    description_ko = (
        "배정된 작업마다 첫 작업일과 마지막 작업일 사이에 낀 주말 날수를 모두 더합니다. 작업이 걸쳐 있는 "
        "토요일이나 일요일 하루가 비용 1이며, 0이면 모든 작업이 한 주의 평일 안에서 시작하고 끝납니다."
    )
```

**4. Its default instance**, in `optimaru/maintenance_scheduling/constraints.py`: the import `from ._constraints.weekend_span_cost import WeekendSpanCost`, `weekend_span_cost = WeekendSpanCost()`
with the other instances, that instance in `_DEFAULTS` before `crew_conflict_cost` (the
per-job constraints come first, the two globals last, as `list_constraints()` reports them),
and both names in `__all__`.

Build and use it:

```sh
export OPTIMARU_USE_CASES=maintenance_scheduling
uv sync                                    # rebuilds optimaru.maintenance_scheduling._core
```

```python
from optimaru.maintenance_scheduling.constraints import WeekendSpanCost

others = [spec for spec in get_constraints() if spec.name != "weekend_span_cost"]
picks = [*others, WeekendSpanCost(weight=10)]
config = mnt.SolverConfig()
config.stop.step_limit = 2_000_000
config.run.random_seed = 1
result = mnt.solve(mnt.generate_demo_data("LARGE", 20_454), config=config, constraints=picks)
print(sum(mnt.constraint_costs(result, picks)["weekend_span_cost"]["costs"]))
```

On the `large` instance that sum is 56. A default solve of the same length
(`constraints=None`) leaves it at 88, 44 weekends: at weight 10 a weekend day costs
as much as ten days of finishing early.

What the base gave you: `cost()` of a cell is the sum of `jobCost` over its jobs, and
`delta_cost()` is `jobCost` of the job that joins or leaves. The constraint also joins the other
per-job constraints in one group, `JobDeltaGroup`, which looks up the job's days once for all of
them, and which prices a change before it is made. The constraint is already incremental.

## 3. Check it

**Cases worked out by hand**, in `tests/maintenance_scheduling/cpp/mnt_plugin_test.cpp`.
One next to the other single-component cases in `verifyPartialAssemblies()`:

```cpp
    {  // weekendSpanCost alone: 3 working days from a Thursday are Thu, Fri
        // and Mon, so the job stays open over one weekend: 2 days, at
        // weight 3.
        MaintenanceSchedule s = makeBase();
        addJob(s, 3);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(3, 0);  // DAY_1 + 3, a Thursday
        DecomposedCalculator calculator;
        calculator.emplace<WeekendSpanCost>(3.0);
        checkScore("weekendSpanCost alone (3 * 2)", scoreWith(calculator, s), 0, -6.0);
    }
```

And, in `verifyRawCostsByHand()`, a violating and a clean case of the raw cost per cell,
as every constraint has there: six working days from a Wednesday cost 2 in their cell,
five from a Monday cost 0.

```sh
cmake -B build -DOPTIMARU_USE_CASES=maintenance_scheduling && cmake --build build -j
ctest --test-dir build --output-on-failure
```

**The counts.** A seventh constraint fails six checks that count or list the catalog.
Update them:

- `mnt_plugin_test.cpp`: `constraint_totals().size() == 6` in
  `verifyConstraintTotals()`, and `rows.size() == 6` in `verifyCatalog()`. Add the new
  row there, before `crewConflictCost`. `rowIs()` expects a constraint that is on by default,
  so check the new row's fields directly (`!rows[4].default_enabled`);
- `tests/maintenance_scheduling/test_constraint_specs.py`:
  `test_list_constraints_matches_the_spec_names` (the list),
  `test_module_level_instances_keep_every_default` (the instances) and
  `test_constraint_info_reports_the_cpp_defaults` (the rows);
- `tests/maintenance_scheduling/test_parameter_costs.py`:
  `test_a_parameter_left_at_its_default_needs_no_cost` (the length of `get_constraints()`).

`test_offset_zero_reproduces_the_plain_scores` picks every default, so it covers the new
constraint without a change.

**Incremental against full.** Solve with every score checked against a full recompute. It raises
`RuntimeError` ("Score corruption: ...", the engine's `ScoreMismatchError`) if a move leaves the
score stale:

```python
mnt.solve(schedule, time_limit_seconds=1, random_seed=1, constraints=picks, full_assert=True)
```

Run it once more with the constraint picked twice (`WeekendSpanCost(weight=10),
WeekendSpanCost(weight=1, exponent=2)`). `mnt_plugin_test` makes the same comparison
on the default assembly (3,000 random moves, and a 2-second solve under
`ScoreChecks::Full`), where the constraint is at weight 0, so its value is not part of it.

**The tables.** The constraint table in [README.md](README.md) must equal
`mnt.constraint_info()`; add the row, and the file to the component list under
[C++](README.md#c). The notebook `examples/maintenance-scheduling.ipynb` prints the
constraint list.

## 4. Make it cheaper per move

Most moves change one job, and most of those are rejected. The assembly prices such a change
without making it: the group calls `jobCost` once for the cell the job would leave and once for
the cell it would join, and the two conflict constraints read the jobs on those days from their
counts. Only a change the search keeps, and a swap of two jobs, is written. In 2 million steps on
the `large` instance the example's `jobCost` ran 7.1 million times at weight 10, 3.5
times a step. In this use case a constraint at weight 0 is still priced with the rest of its
group: `get_constraints()`, which includes the example at weight 0, ran at 5.57 million steps per
second, and the six at 5.70.

What one move costs depends on the constraint:

| The constraint is | Use | Per move | Example to copy |
| --- | --- | --- | --- |
| a sum of per-job terms | `PerJobConstraint` | one `jobCost` call for each cell | step 2 |
| a pair count over jobs that share a crew or a tag on a day | `DayOverlapConstraint`: a shared context keeps a count per (crew, day) or (tag, day) | the days of the job, times its tags | [`crew_conflict_cost.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/crew_conflict_cost.hpp) |
| any other statistic across cells | `MemberChangeGlobalConstraint`: keep your own totals in `on_member_changed()` | what your update costs, and see the next paragraph | [Extending a use case](../../extending.md#2-the-component) |

**Answer previews.** One constraint at a non-zero weight that cannot price a change before it is
made sends every move back to being written and undone. `PerJobConstraint` and
`DayOverlapConstraint` answer. A global of your own opts in with `supports_change_preview()` and
writes `change_preview_cost(schedule, job, from_unit, to_unit)`, its total after the change;
`overlapAfter()` in [`common.hpp`](../../../optimaru/maintenance_scheduling/cpp/mnt/score/constraint/common.hpp)
is the example.

A pair constraint written as a unit constraint with `cost()` alone would be wrong here, not
just slow: two jobs of one crew that start on different dates sit in different cells,
so the overlap is not inside one unit. That is why both conflict constraints are global.

**Compute once per solve.** The facts never change during a solve, so a term that walks a
job's days or its tags can be a table, built in `on_reset()` (which runs when the objective is
rebuilt) and read in `jobCost`. The example is two subtractions and gains nothing from one.

**Say which cells the constraint can charge.** `scoped_units()` returns the units a constraint is
ever non-zero for, and the engine skips it on the others. `PerJobConstraint` keeps
the default, `nullptr`: every cell. A constraint about one crew could return its cells.

## 5. Turn it on by default

Do this when the constraint should be on in every solve (`kDefaultWeight > 0`). The search
follows the weight by itself, since it scores on the assembly. The full recompute must follow too:
`mnt_plugin_test` compares the two on random assignments, so it fails from the moment the
weight is not 0 until both sides agree.

**1. The weight.** In the component: `static constexpr double kDefaultWeight = 10.0;`.
It must be a whole number, because the full recompute adds in `int64`.

**2. The term.** `cpp/mnt/score/calculation/score_calculator.cpp` reads the weight off the component,
as it does for the six: include the header, add `constexpr auto kWeekendWeight =
static_cast<std::int64_t>(WeekendSpanCost::kDefaultWeight);`, and add the weight and the
level to the two `static_assert`s. In the loop over the jobs in `ScoreCalculator::score()`, after
the ideal-date terms, with `std::int64_t weekendSpan = 0;` declared before the loop:

```cpp
        // soft 7: the weekend days between the job's first and last working day.
        weekendSpan += endDate - startDate - job.durationInDays;
```

and `+ kWeekendWeight * weekendSpan` in `score.soft`.

The default solve ran at 5.22 million steps per second with the seventh constraint in it
(5.24 with six). With the guidance off it ended on the score the picks gave at weight 10.

**3. What else moves.** A constraint that is on by default changes every default score:

- six checks failed here. `mnt_plugin_test.cpp`: the catalog row of step 3, and
  `verifyAssemblyBuilder()`, whose assembly "listed by hand" has six constraints.
  `mnt_test.cpp`, the hand-computed scores: "crewConflictCost
  overlap counts weekend days" (two six-day jobs from a Friday, soft 0 becomes -40) and
  "endDate skips weekend (after)" (-1,000,000 becomes -1,000,020).
  `test_constraint_specs.py`: `test_constraint_info_reports_the_cpp_defaults`, and
  `test_weight_none_means_the_component_default` with its six explicit weights;
- the tables, the score formula and the "six" in [README.md](README.md),
  [python.md](python.md), `constraints.py`, `__init__.py`, `common.hpp`,
  `constraints.hpp`, `score_calculator.hpp` and the soft-weight note in `domain.hpp`;
- the CP-SAT model the benchmark compares against,
  [`external_solver.maintenance_scheduling.constraints`](https://github.com/optimaru/external-solver/blob/v0.3.1/src/external_solver/maintenance_scheduling/constraints.py)
  in external-solver: plugins that subclass the Python specs and take their defaults from
  `constraint_info()`. The four date constraints share `_DateBoundaryPlugin`, one term per (crew,
  start date) cell from `raw(job, start, end)`; the example is one more boundary there. Without the
  same constraint there,
  [`benchmarks/maintenance-scheduling`](../../../benchmarks/maintenance-scheduling) no longer
  compares one objective;
- the published results in `benchmarks/maintenance-scheduling/README.md`, and
  `CHANGELOG.md`.

## 6. Measure

**Steps per second.** The same number of steps with one seed:

```python
import time

import optimaru.maintenance_scheduling as mnt
from optimaru.maintenance_scheduling.constraints import get_constraints

steps = 2_000_000
for label, picked, guided in (
    ("default", None, True),
    ("default, unguided", None, False),
    ("picks", get_constraints(), True),
):
    config = mnt.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 600
    config.run.random_seed = 1
    if not guided:  # a solve with picks has no guided moves
        config.selection.window_value_probability = 0.0
        config.selection.hot_job_probability = 0.0
    schedule = mnt.generate_demo_data("LARGE", 20_454)
    start = time.perf_counter()
    result = mnt.solve(schedule, config=config, constraints=picked)
    seconds = time.perf_counter() - start
    print(f"{label:18s} {steps / seconds / 1e6:5.2f} M steps/s  {result.score}")
```

The last two lines end on the same score: with the guidance off, the default solve
is the solve with the default picks. The first line is the default solve as it ships; it ends
elsewhere because it searches differently.

| Measured on `large` | Million steps per second |
| --- | --- |
| default solve, six constraints | 5.24 |
| default solve, six constraints, guidance off | 5.68 |
| picks, six constraints | 5.70 |
| picks, six + the constraint of step 2 at weight 0 | 5.57 |
| picks, six + the constraint at weight 10 | 5.49 |
| default solve, seven constraints (step 5) | 5.22 |

Each is the median of five runs of 2 million steps on one thread of an Apple M4 Max.
`large` is `mnt.generate_demo_data("LARGE", 20_454)`, the `large` instance of
[`benchmarks/maintenance-scheduling`](../../../benchmarks/maintenance-scheduling).

**Quality at a fixed time.** A constraint changes what the search can reach, so compare
scores at the same budget over several seeds, before and after:

```python
for seed in range(1, 6):
    result = mnt.solve(mnt.generate_demo_data("LARGE", 20_454), time_limit_seconds=5, random_seed=seed)
    print(seed, result.score)
```

This use case has no C++ quality bench (`mnt_demo` solves the demo for a number of
seconds and checks hard 0). Run the loop from two checkouts, each with its own build,
with `constraints=None` for the default solve after step 5 or your picks before it.
Against CP-SAT: `uv run maintenance-scheduling-compare --seconds 10 --workers 8` in
`benchmarks/maintenance-scheduling/cpsat`
([README](../../../benchmarks/maintenance-scheduling/README.md)).

## What each step touched

| File | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- |
| `cpp/mnt/score/constraint/<subject>_cost.hpp` | new | | table, preview | weight |
| `cpp/mnt/constraints.hpp` | include, `emplace` | | | the list in the comment |
| `_constraints/weekend_span_cost.py`, `constraints.py` | spec (new file); import, instance, `_DEFAULTS`, `__all__` | | | counts in the text |
| `tests/maintenance_scheduling/cpp/mnt_plugin_test.cpp` | | cases, counts | | catalog row, builder |
| `tests/maintenance_scheduling/test_constraint_specs.py`, `test_parameter_costs.py` | | lists, count | | defaults |
| `docs/use-cases/maintenance-scheduling/README.md`, `python.md` | | table row | | defaults, score |
| `cpp/mnt/score/calculation/score_calculator.cpp` | | | | the term |
| `tests/maintenance_scheduling/cpp/mnt_test.cpp` | | | | expected scores |
| external-solver, `benchmarks/maintenance-scheduling` | | | | the same constraint, results |

Moves and the construction heuristic are a different subject: see
[Extending](README.md#extending) in the guide.
