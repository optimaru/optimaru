# Extending a use case

This is the reference for adding a move, a cost, a ruin, a repair or a construction in C++ to one of
the 24 use cases under `optimaru/`. You need it when you change the source of optimaru and build it.

[A notebook](../examples/custom-contribution.ipynb) does it from start to finish in bin packing: a cost and a move, the
build, and what they bring.

New to this? Start with the tutorial, [Extending, step by step](extending-step-by-step.md), or follow
one constraint into one use case in `use-cases/<slug>/extending.md`, such as
[bed allocation's](use-cases/bed-allocation/extending.md). A move for an installed optimaru needs no
source: [Moves of your own in C++](move-libraries.md). A problem that is none of the use cases starts in
Python: [Modeling your own problem in Python](modeling.md).

<!-- The ids keep links of released package descriptions to this page's old sections working. -->

| You need | Section |
| --- | --- |
| The whole job in a few lines | [In short](#in-short) |
| A file, a build, a test run | [Where things are](#where-things-are), [The edit, build, test loop](#the-edit-build-test-loop) |
| <a id="adding-a-move"></a>A move | [Built-in moves](adding-a-move.md#first-check-the-built-in-moves), [write it](adding-a-move.md#1-write-the-operator), [name its switch](adding-a-move.md#2-name-its-switch), [test](adding-a-move.md#3-test-it) |
| A swap over a chain of conflicts | [A Kempe chain move](adding-a-move.md#a-kempe-chain-move) |
| A large step: what it removes, how it is put back | [Ruin](adding-a-move.md#a-ruin-instead-of-a-move), [repair](adding-a-move.md#a-repair-of-your-own), [both as one move](adding-a-move.md#a-ruin-and-a-repair-as-one-move) |
| <a id="constructions-of-your-own"></a>Another initial solution | [Construction instead of search](adding-a-move.md#construction-instead-of-search); several of them: [Constructions of your own](build-extensions.md#constructions-of-your-own) |
| Another end of a solve | [A stop rule of your own](adding-a-move.md#a-stop-rule-of-your-own) |
| <a id="adding-a-cost"></a>A constraint, and its rules, base classes and speed-ups | [2. The component](adding-a-cost.md#2-the-component) |
| A constraint that is on by default | [3. Opt-in or on by default](adding-a-cost.md#3-opt-in-or-on-by-default) |
| <a id="a-builds-own-moves"></a>Additions in a build, with no file of this repository changed | [Moves](build-extensions.md#a-builds-own-moves), [constraints](build-extensions.md#constraints-beyond-the-default-assembly), [settings and hooks](build-extensions.md#a-builds-own-run-settings-and-search-hooks) |
| <a id="moved-headers"></a>New include paths for code from an earlier version | [Moved headers](moved-headers.md) |

`<uc>` is a use case's package name (`vehicle_routing`), `<ns>` its C++ namespace (`vrp`), `<slug>`
its folder in the docs (`vehicle-routing`).

## In short

A cost and a move are independent of each other, and neither changes the engine in `core/`. Two draft
pull requests show all the files of one each: [Example of adding a cost](https://github.com/optimaru/optimaru/pull/376) and
[Example of adding a move](https://github.com/optimaru/optimaru/pull/377).

You write no list: the build makes the lists of constraints and moves from the files, in the order of the
file names (`scripts/catalog.py`).

**A cost** that callers opt in to:

1. Write the component in `optimaru/<uc>/cpp/<ns>/score/constraint/my_rule_cost.hpp`
   ([details](adding-a-cost.md#2-the-component)).
2. Add a [test](adding-a-cost.md#5-tests).

The build writes the [Python class](adding-a-cost.md#4-the-python-spec) and the row in the guide from the header.
Python then picks the constraint with `solve(problem, constraints=get_constraints([..., MyRuleCost(weight=5)]))`.
`constraint_costs`, `recommend_placements` and `explain_placements` show it with no further step.

**A move:**

1. Write the operator in `optimaru/<uc>/cpp/<ns>/move/custom/my_move.hpp`
   ([details](adding-a-move.md#1-write-the-operator)).
2. Give it the [name of its switch](adding-a-move.md#2-name-its-switch), so that Python can write
   `config.custom_moves.my = False`.
3. [Test it](adding-a-move.md#3-test-it).

`uv sync` brings `optimaru/<uc>/_catalog.py`, the switches in `_core.pyi` and the tables of the guide up to date. You
do not have to commit those changes: a maintainer does, and CI writes its own.

## Where things are

| What | Where |
| --- | --- |
| Problem facts, decision, `SolutionTraits`, score type | `optimaru/<uc>/cpp/<ns>/model/domain.hpp` |
| Settings, construction, the engine setup | `optimaru/<uc>/cpp/<ns>/solver.hpp`, `solver.cpp` |
| One file per constraint | `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp` |
| One file per move | `optimaru/<uc>/cpp/<ns>/move/custom/<subject>_move.hpp` |
| The lists of both, written by the build | `optimaru/<uc>/_catalog.py` for Python, `<ns>/catalog/*.hpp` in the build folder for C++ |
| The default constraint set (`defaultConstraints()`) | `optimaru/<uc>/cpp/<ns>/constraints.hpp` |
| The full recompute | `optimaru/<uc>/cpp/<ns>/score/calculation/score_calculator.cpp` |
| The Python module `optimaru.<uc>._core`, and its stub | `optimaru/<uc>/cpp/bindings.cpp`, `optimaru/<uc>/_core.pyi` |
| Constraint specs | `optimaru/<uc>/constraints.py`, `optimaru/<uc>/_catalog.py`; those with parameters or texts of their own in `optimaru/<uc>/_constraints/` |
| Python models (`to_core()`, `from_core()`) | `optimaru/<uc>/models.py` |
| Python shared by the use cases | `optimaru/_constraint.py`, `_enterprise_constraint.py`, `_scoring.py`, `_solve.py`, `_models.py`, `_config.py`, `_api.py` |
| Tests | `tests/<uc>/cpp/<ns>_test.cpp`, `tests/<uc>/cpp/<ns>_plugin_test.cpp`, `tests/<uc>/test_*.py` |
| Guide | `docs/use-cases/<slug>/README.md`, `python.md` |

The score type is `optimaru::Score`, or `optimaru::HardMediumSoftScore` where there is a medium level.
The bindings use the engine's helpers: `opy::bind_score`, `opy::bind_solver_config`,
`opy::bind_constraints` and `opy::solve_with_constraints`. The last one makes one `Solver` per start,
so the `Solver` needs a constructor from its `Config` and a `config()` that returns it.

Exceptions:

- **School timetabling** has its default set in `st/canonical_constraints.hpp`, its
  solver in `canonical_solver.cpp`, its constraints also in subfolders of `st/score/constraint/`, and its
  plugin tests in `st_canonical_plugin_test.cpp`.
- **Employee scheduling** has only `es_plugin_test.cpp`, and a second set of opt-in constraints with
  parameters, `catalogConstraints()`, built by the factory in its `bindings.cpp`.

[How a solve runs, in the code](how-it-solves.md) names the engine file of each step of a solve.

## The edit, build, test loop

From the repository root:

```sh
cmake -B build -DOPTIMARU_USE_CASES=<uc> && cmake --build build -j
ctest --test-dir build --output-on-failure      # the engine tests and <uc>'s C++ tests

export OPTIMARU_USE_CASES=<uc>                  # keep it exported for the test run too
uv sync                                         # builds optimaru.<uc>._core in place
uv run pytest -q tests/<uc>
```

- `uv sync` rebuilds when a `.cpp` or `.hpp` under `optimaru/` changes. If `_core` is stale, run
  `uv sync --reinstall-package optimaru`.
- The extensions are built in place, so every environment that installs this checkout shares them.
  With `OPTIMARU_USE_CASES` set, the other use cases keep their old binaries. After a change in
  `core/`, run `uv sync` without the variable before you test other use cases.
