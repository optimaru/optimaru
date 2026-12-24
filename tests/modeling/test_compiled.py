"""A model's Python functions are compiled when it is solved (optimaru/modeling/_compiled.py): when they are, that a
solve goes as it does in Python, what is said where a function stays there, and that no wrong copy is used.

Which functions can be compiled, and that they answer as Python does, is `test_compiler.py`'s. These tests need a
C++ compiler, which a machine that runs them has: it built the extension.
"""

import ctypes
import importlib
import inspect
import math
import os
import random
import re
import subprocess
import sys
import textwrap
import time
import warnings
from pathlib import Path

import pytest

from optimaru import _native

from .._build import use_case_module

om = use_case_module("modeling")
compiled = importlib.import_module("optimaru.modeling._compiled")

pytestmark = pytest.mark.skipif(sys.platform == "win32", reason="functions are not compiled on Windows yet")

HERE = Path(__file__).name


@pytest.fixture(scope="module", autouse=True)
def native_cache(tmp_path_factory):
    """A cache of this run's own: what is compiled here is compiled by this code."""
    directory = tmp_path_factory.mktemp("native")
    with pytest.MonkeyPatch.context() as patch:
        patch.setenv(_native.CACHE_VARIABLE, str(directory))
        yield directory


@pytest.fixture
def no_compiler(monkeypatch):
    monkeypatch.setenv("CXX", "no-such-compiler")


def steps(count: int, **settings) -> om.SolverConfig:
    config = om.SolverConfig()
    config.stop.step_limit = count
    config.stop.time_limit_seconds = 600.0  # a loaded machine must not end the solve before the steps do
    config.run.random_seed = 0
    for name, value in settings.items():
        setattr(config.run, name, value)
    return config


def line_of(function, text: str) -> int:
    """The line of this file that has ``text`` in ``function``."""
    lines, first = inspect.getsourcelines(function)
    return first + next(number for number, line in enumerate(lines) if text in line)


# -- models with every kind of function --------------------------------------------------------


def staffing(seed: int = 0) -> om.AssignmentModel:
    """Unit and global constraints, one on scenarios, on every level, with entities that may be left out."""
    rng = random.Random(seed)
    units, items = 5, 40
    load = [rng.randint(1, 9) for _ in range(items)]
    skills = [set(rng.sample("abc", rng.randint(1, 3))) for _ in range(items)]
    needed = [rng.choice("abc") for _ in range(units)]
    demands = [[rng.uniform(0.5, 2.0) for _ in range(items)] for _ in range(8)]
    model = om.AssignmentModel(items, units, allow_unassigned=True, scenarios=demands)

    @model.constraint(level="hard")
    def fits(unit, members):
        return max(0, sum(load[i] for i in members) - 45)

    @model.constraint(level="medium", weight=2)
    def skilled(unit, members):
        return sum(needed[unit] not in skills[i] for i in members)

    @model.constraint(scope="global", weight=0.5)
    def balance(values):
        counts = [0] * units
        for value in values:
            if value is not None:
                counts[value] += 1
        return max(counts) - min(counts)

    @model.constraint(risk=om.cvar(0.75), weight=0.1)
    def overtime(unit, members, demand):
        return max(0.0, sum(load[i] * demand[i] for i in members) - 40)

    return model


def routing(seed: int = 0) -> om.ListModel:
    """A list model with a distance, elements that may be left out, and a global constraint on scenarios."""
    rng = random.Random(seed)
    lists, elements = 4, 30
    depot = (50.0, 50.0)
    places = [(rng.uniform(0, 100), rng.uniform(0, 100)) for _ in range(elements)]
    demand = [rng.randint(1, 9) for _ in range(elements)]
    delays = [rng.uniform(1.0, 1.5) for _ in range(6)]

    def distance(a, b):
        return math.dist(places[a], places[b])

    model = om.ListModel(
        lists, elements, distance=distance, allow_unassigned=True, unassigned_weight=20, scenarios=delays
    )

    @model.constraint
    def length(route, stops):
        total, last = 0.0, depot
        for stop in stops:
            total += math.dist(last, places[stop])
            last = places[stop]
        return total + math.dist(last, depot)

    @model.constraint(level="hard")
    def capacity(route, stops):
        return max(0, sum(demand[i] for i in stops) - 40)

    @model.constraint(scope="global", risk=om.worst_case())
    def longest(routes, delay):
        return delay * max(len(stops) for stops in routes)

    return model


# -- a solve with copies is the solve in Python ------------------------------------------------


@pytest.mark.parametrize("make", [staffing, routing])
def test_a_compiled_model_solves_as_it_does_in_python(make):
    model = make()
    report = om.compile_report(model)
    assert all(function.native is not None and not function.asked for function in report.functions), str(report)
    found = om.solve(model, config=steps(4000), compile=True)
    assert found == om.solve(model, config=steps(4000), compile=False)
    assert found.score == om.calculate_score(model, found)
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        assert om.solve(model, config=steps(4000)) == found  # what a solve does unasked


@pytest.mark.parametrize("make", [staffing, routing])
def test_the_engine_checks_the_copies_step_by_step(make):
    model = make()
    found = om.solve(model, config=steps(2000), full_assert=True, compile=True)
    assert found.score == om.calculate_score(model, found)


def test_parallel_starts_need_no_word_about_the_compiler():
    model = staffing()
    found = om.solve(model, config=steps(1000), parallel_solver_count=3)
    assert found.score == om.calculate_score(model, found)


def test_parallel_starts_name_the_function_that_keeps_them_from_beginning():
    model = staffing()

    @model.constraint
    def guarded(unit, members):
        try:
            return len(members)
        except TypeError:
            return 0

    with pytest.raises(
        ValueError, match="parallel_solver_count=2 takes a model whose functions are all compiled"
    ) as error:
        om.solve(model, config=steps(1000), parallel_solver_count=2)
    assert f"- guarded: Python: `try` ({HERE}, line {line_of(guarded, 'try:')})" in str(error.value)
    assert "fits" not in str(error.value)


def test_parallel_starts_without_a_compiler_say_so(no_compiler):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 11 * len(members), name="count")
    with pytest.raises(
        ValueError, match="parallel_solver_count=2 takes a model whose functions are all compiled"
    ) as error:
        om.solve(model, config=steps(1000), parallel_solver_count=2)
    assert "no C++ compiler 'no-such-compiler' on this machine" in str(error.value)


def test_a_distance_in_python_does_not_keep_parallel_starts_from_beginning():
    table = {}

    def remembered(a, b):  # what it does besides answering keeps it in Python
        table[a, b] = abs(a - b)
        return table[a, b]

    model = om.ListModel(2, 8, distance=remembered)
    model.constraint(lambda unit, members: sum(abs(a - b) for a, b in zip(members, members[1:])), name="steps")
    found = om.solve(model, config=steps(500), parallel_solver_count=2)
    assert found.score == om.calculate_score(model, found) and table
    with pytest.raises(ValueError, match=r"- distance=: Python: it changes `table`"):
        om.solve(model, config=steps(500), compile=True)


def test_the_time_limit_begins_when_the_copies_are_there(monkeypatch):
    model = staffing()
    compile_model = compiled.compile_model

    def slow(*arguments, **keywords):
        time.sleep(0.6)
        return compile_model(*arguments, **keywords)

    monkeypatch.setattr(compiled, "compile_model", slow)
    began, reported = time.perf_counter(), []
    om.solve(model, time_limit_seconds=0.4, compile=True, on_new_best=lambda step, score: reported.append(step))
    assert time.perf_counter() - began >= 1.0
    assert max(reported) > 0  # it searched


# -- what is compiled, and when ----------------------------------------------------------------


def test_the_report_says_how_every_function_runs():
    model = om.AssignmentModel(10, 3, scenarios=[1, 2])
    weights = list(range(10))

    @model.constraint
    def plain(unit, members):
        return sum(weights[i] for i in members)

    @model.constraint
    def guarded(unit, members):
        try:
            return len(members)
        except TypeError:
            return 0

    @model.constraint(risk=om.expected(), batch=True)
    def batched(unit, members):
        return [1.0, 2.0]

    model.constraint(lambda unit, members: 0, name="kept", native=False)
    report = om.compile_report(model)
    assert [function.name for function in report.functions] == ["plain", "guarded", "batched", "kept"]
    assert str(report) == textwrap.dedent(f"""\
        plain    compiled
        guarded  Python: `try` ({HERE}, line {line_of(guarded, "try:")})
        batched  Python: a batch=True function has no copy
        kept     Python: native=False""")
    assert report["plain"].native.address and list(report.natives) == ["plain"]
    assert (report["guarded"].file, report["guarded"].line) == (__file__, line_of(guarded, "try:"))
    assert "cost_runtime.hpp" in report.source.read_text() and not report.obstacle
    with pytest.raises(KeyError):
        report["other"]


@pytest.mark.parametrize("settings", [{"time_limit_seconds": 0.1}, {"config": steps(500)}])
def test_a_solve_that_is_over_soon_is_not_kept_waiting(settings, monkeypatch):
    monkeypatch.setattr(compiled, "_compiled", lambda *_: pytest.fail("it was compiled"))
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        om.solve(staffing(), **settings)


@pytest.mark.parametrize("compile", [1, "auto", 0])
def test_compile_is_true_false_or_none(compile):
    with pytest.raises(TypeError, match="compile must be True, False or None"):
        om.solve(staffing(), config=steps(1), compile=compile)


def test_other_data_is_another_table_for_the_same_library():
    one, other = om.compile_report(staffing(1)), om.compile_report(staffing(2))
    assert one.source == other.source
    assert [f.native.address for f in one.functions] == [f.native.address for f in other.functions]
    assert not {f.native.data for f in one.functions} & {f.native.data for f in other.functions}


def test_a_solve_reads_the_data_of_its_moment():
    weights = [1] * 12
    model = om.AssignmentModel(12, 2)
    model.constraint(lambda unit, members: sum(weights[i] for i in members) if unit else 5 * len(members), name="load")
    assert om.solve(model, config=steps(2000), compile=True).values == [1] * 12
    weights[3] = 9
    assert om.solve(model, config=steps(2000), compile=True).values == [1, 1, 1, 0] + [1] * 8


def test_a_copy_reads_no_more_of_the_data_than_the_solve_it_was_made_for():
    """Its tables stay as long as somebody has the copy."""
    weights = [1.5] * 12
    model = om.AssignmentModel(12, 2)
    model.constraint(lambda unit, members: sum(weights[i] for i in members), name="load")
    native = om.compile_report(model)["load"].native
    weights[:] = [100.0] * 12
    del model
    copy = compiled._SIGNATURES["unit"](native.address)
    assert copy(0, (ctypes.c_int * 2)(0, 1), 2, 0, native.data) == 3.0


def test_a_process_finds_what_another_one_compiled(native_cache):
    program = textwrap.dedent("""
        import subprocess, sys
        from optimaru import modeling as om
        from optimaru.modeling import _compiled
        runs, run = [], subprocess.run
        subprocess.run = lambda command, **more: (runs.append("-shared" in command), run(command, **more))[1]
        model = om.AssignmentModel(6, 2)
        def spread(unit, members):
            return (unit + 1) * max(members, default=17) - min(members, default=4)
        model.constraint(spread)
        report = om.compile_report(model)
        assert report["spread"].native, report
        print(sum(runs), om.solve(model, random_seed=1, time_limit_seconds=0.5, compile=True).score)
    """)
    program_file = native_cache / "program.py"
    program_file.write_text(program)
    root = Path(om.__file__).parents[2]
    said = [
        subprocess.run(
            [sys.executable, str(program_file)],
            capture_output=True,
            text=True,
            check=True,
            env={**os.environ, "PYTHONPATH": str(root)},
        ).stdout.split(maxsplit=1)
        for _ in range(2)
    ]
    assert [count for count, _ in said] == ["1", "0"]
    assert said[0][1] == said[1][1]


# -- what is said ------------------------------------------------------------------------------


def test_a_function_that_stays_in_python_is_named_with_its_line_once():
    model = om.AssignmentModel(10, 3)

    @model.constraint
    def written(unit, members):
        with open(os.devnull) as nothing:
            return len(members) + len(nothing.read())

    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("default")
        found = om.solve(model, config=steps(3000))
        om.solve(model, config=steps(3000))
        om.solve(model, config=steps(500))
        om.solve(model, config=steps(3000), compile=False)
    assert found.score.soft == -10
    (row,) = [row for row in caught if row.category is om.NotCompiledWarning]
    assert (row.filename, row.lineno) == (__file__, line_of(written, "with open"))
    assert str(row.message) == "`written` runs in Python, many times slower than compiled: `with`"
    with pytest.raises(ValueError) as error:
        om.solve(model, config=steps(3000), compile=True)
    assert str(error.value) == (
        "compile=True takes a model whose functions are all compiled, and these are not:\n"
        f"- written: Python: `with` ({HERE}, line {row.lineno})"
    )


def test_native_false_is_a_word_about_a_function_that_is_meant_to_run_in_python():
    model = om.AssignmentModel(10, 3)

    @model.constraint(native=False)
    def written(unit, members):
        with open(os.devnull) as nothing:
            return len(members) + len(nothing.read())

    model.constraint(lambda unit, members: len(members) ** 2, name="spread")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        automatic = om.solve(model, config=steps(3000))
        assert automatic == om.solve(model, config=steps(3000), compile=True)
    assert automatic.score.soft == -(10 + 9 + 9 + 16)


def test_no_compiler_is_one_warning_at_the_solve(no_compiler):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 3 * len(members), name="count")
    model.constraint(lambda unit, members: 4 * len(members), name="again")
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("default")
        found = om.solve(model, config=steps(3000))
        line = inspect.currentframe().f_lineno - 1
    assert found.score.soft == -70
    (row,) = caught
    assert row.category is om.NotCompiledWarning and (row.filename, row.lineno) == (__file__, line)
    assert "the functions of this model run in Python" in str(row.message)
    assert "no C++ compiler 'no-such-compiler' on this machine" in str(row.message)
    with pytest.raises(ValueError, match="- count: Python: no C\\+\\+ compiler 'no-such-compiler'"):
        om.solve(model, config=steps(3000), compile=True)


def test_a_compiler_that_is_there_later_is_found(monkeypatch):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 5 * len(members), name="count")
    with monkeypatch.context() as patch:
        patch.setenv("CXX", "no-such-compiler")
        assert om.compile_report(model).obstacle
    assert om.compile_report(model)["count"].native


def test_cpp_that_does_not_compile_is_our_fault_and_python_goes_on(monkeypatch):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 6 * len(members), name="count")
    monkeypatch.setattr(compiled, "_FLAGS", ("-DOPTIMARU_NO_SUCH", "--no-such-flag-of-any-compiler"))
    with pytest.warns(om.NotCompiledWarning, match="does not compile, a fault of optimaru's: .*costs-.*cpp"):
        assert om.solve(model, config=steps(3000)).score.soft == -60


def test_a_compiler_that_is_too_slow_is_not_waited_for(monkeypatch):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 7 * len(members), name="count")
    make = compiled._Library._make

    def slowly(self):
        time.sleep(1.5)
        make(self)

    monkeypatch.setattr(compiled._Library, "_make", slowly)
    began = time.perf_counter()
    with pytest.warns(om.NotCompiledWarning, match="takes longer than this solve waits for it; the next solve has"):
        assert om.solve(model, time_limit_seconds=0.6).score.soft == -70
    assert time.perf_counter() - began < 1.4
    libraries = len(compiled._libraries)
    assert om.compile_report(model)["count"].native  # which waits, for the one that was begun
    assert len(compiled._libraries) == libraries


def test_windows_is_told_nothing_it_can_do_nothing_about(monkeypatch):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 8 * len(members), name="count")
    monkeypatch.setattr(compiled.sys, "platform", "win32")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        assert om.solve(model, config=steps(3000)).score.soft == -80
    with pytest.raises(ValueError, match="functions are not compiled on Windows yet"):
        om.solve(model, config=steps(3000), compile=True)


def test_an_installation_without_the_headers_says_so(monkeypatch, tmp_path):
    model = om.AssignmentModel(10, 3)
    model.constraint(lambda unit, members: 9 * len(members), name="count")
    monkeypatch.setattr(compiled, "_INCLUDE", tmp_path)
    with pytest.warns(om.NotCompiledWarning, match="came without its C\\+\\+ headers"):
        om.solve(model, config=steps(3000))


# -- a copy is compared with its Python function -----------------------------------------------


def ctypes_copy(cost):
    """A C function that answers ``cost(unit, members)``."""
    return compiled._SIGNATURES["unit"](lambda unit, members, count, scenario, data: cost(unit, members[:count]))


def test_a_wrong_copy_is_found_and_not_used():
    model = om.AssignmentModel(12, 3)

    def spread(unit, members):
        return len(members) ** 2

    model.constraint(spread, native=ctypes_copy(lambda unit, members: len(members) ** 2 if len(members) < 5 else 25.5))
    model.constraint(lambda unit, members: unit * 0.25, name="other")
    function = om.compile_report(model)["spread"]
    assert function.native is None and function.file == __file__
    assert re.fullmatch(
        r"its copy is wrong: fn\([012], \[.*\]\) is 25\.0 and the copy's answer is 25\.5", function.reason
    ), function.reason
    assert len(re.findall(r"\d+(?=[,\]])", function.reason.partition("[")[2])) == 5  # as few members as it takes
    with pytest.warns(RuntimeWarning, match="spread: its copy is wrong: .* Python is used"):
        found = om.solve(model, config=steps(3000))
    with pytest.warns(RuntimeWarning, match="spread: its copy is wrong"):  # a copy that was given is used unasked
        assert found == om.solve(model, config=steps(3000), compile=False)


def test_a_wrong_copy_of_a_global_function_or_a_distance_is_found():
    model = om.ListModel(3, 12, distance=lambda a, b: abs(a - b))
    INTS = ctypes.POINTER(ctypes.c_int)

    @ctypes.CFUNCTYPE(ctypes.c_double, INTS, INTS, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
    def first_only(members, starts, count, scenario, data):
        return float(starts[1])

    @ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
    def one_way(a, b, data):
        return float(b - a)

    model.native_distance = one_way
    model.constraint(lambda lists: len(lists[0]) + len(lists[1]), name="two", scope="global", native=first_only)
    report = om.compile_report(model)
    assert "is wrong: fn([" in report["two"].reason and "the copy's answer is" in report["two"].reason
    assert re.match(
        r"its copy is wrong: fn\(\d+, \d+\) is \d+\.0 and the copy's answer is -\d+\.0", report["distance="].reason
    )


def test_a_copy_that_answers_where_python_raises_is_wrong():
    model = om.AssignmentModel(12, 3)

    def ratio(unit, members):
        return 10 / len(members)

    model.constraint(ratio, native=ctypes_copy(lambda unit, members: 10 / len(members) if members else 0.0))
    assert "fn(0, []) raises, or has no cost and the copy's answer is 0.0" in om.compile_report(model)["ratio"].reason


def test_a_copy_that_mostly_asks_python_is_no_copy():
    model = om.AssignmentModel(12, 3)
    model.constraint(lambda unit, members: len(members), name="count", native=ctypes_copy(lambda *_: math.nan))
    model.constraint(
        lambda unit, members: len(members), name="at_times", native=ctypes_copy(lambda u, m: len(m) if m else math.nan)
    )
    report = om.compile_report(model)
    assert "its copy has no answer for 100% of the costs" in report["count"].reason
    assert report["at_times"].native and 0 < report["at_times"].asked < 0.5
    assert "(Python is asked for" in str(report["at_times"])
    with pytest.warns(RuntimeWarning, match="count: its copy has no answer"):
        assert om.solve(model, config=steps(2000)).score.soft == -24


def test_an_exception_of_a_compiled_function_is_pythons_own():
    model = om.AssignmentModel(12, 2)

    @model.constraint
    def crowded(unit, members):
        return 1 // (3 - len(members)) if len(members) < 5 else 0

    report = om.compile_report(model)["crowded"]
    assert report.native and not report.asked  # it has an answer wherever Python has one
    with pytest.raises(ZeroDivisionError):
        om.solve(model, config=steps(3000), compile=True)


def test_the_answer_of_a_solve_is_checked_against_python(monkeypatch):
    """What no comparison before the solve has shown is found in its result, and the score is Python's."""
    model = om.AssignmentModel(12, 3)

    def spread(unit, members):
        return len(members) ** 2

    model.constraint(spread, native=ctypes_copy(lambda unit, members: -float(len(members))))
    monkeypatch.setattr(compiled, "_compare", lambda *_: compiled._Comparison())
    with pytest.warns(RuntimeWarning, match=r"spread: fn\(.*\) is \d+\.0, and its compiled copy says -\d+\.0"):
        found = om.solve(model, config=steps(1000))
    assert found.score == om.calculate_score(model, found)


def test_the_comparison_takes_a_small_share_of_the_time():
    model = om.AssignmentModel(200, 4)

    @model.constraint
    def slow(unit, members):
        total = 0
        for _ in range(2000):
            total += len(members)
        return total

    began = time.perf_counter()
    assert compiled.compile_model(model, seconds=60.0)["slow"].native
    compiling = time.perf_counter() - began
    began = time.perf_counter()
    assert compiled.compile_model(model, seconds=2.0)["slow"].native  # it is there already
    assert time.perf_counter() - began < min(1.0, compiling)
