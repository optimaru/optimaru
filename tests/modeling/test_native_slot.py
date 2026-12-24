"""The native copy of a cost function (`native=`) in the engine: it solves as its Python function does, and hands
over to it.

A native copy here is a ctypes callback around a Python function, so that no compiler is needed:
these tests are about who is asked, on which thread, and what comes back, not about speed. That a copy is
compared with its Python function before the engine gets it is `test_compiled.py`'s: here it is not.
"""

import _thread
import ctypes
import gc
import importlib
import math
import random
import signal
import subprocess
import sys
import threading
import time
import traceback
import weakref

import pytest

from .._build import use_case_module

om = use_case_module("modeling")
compiled = importlib.import_module("optimaru.modeling._compiled")

INTS = ctypes.POINTER(ctypes.c_int)
UNIT = ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, INTS, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
GLOBAL = ctypes.CFUNCTYPE(ctypes.c_double, INTS, INTS, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
DISTANCE = ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)

# A C function that is there without a compiler and runs no Python (a signal's handler would run in
# a callback): a cost of about 0, whatever it is given.
CONSTANT = ctypes.pythonapi.PyFloat_GetMin


@pytest.fixture(autouse=True)
def copies_go_to_the_engine_as_they_are(monkeypatch):
    monkeypatch.setattr(compiled, "_compare", lambda *_: compiled._Comparison())
    monkeypatch.setattr(compiled, "confirm", lambda *_: True)
    monkeypatch.setattr(om, "confirm", lambda *_: True)


def native_copy(model, fn, scope="unit", risk=None, **_):
    """A C function with the answers of ``fn``."""

    def scenario_of(number):
        return () if risk is None else (model.scenarios[number],)

    def unit_cost(unit, members, count, scenario, data):
        return fn(unit, members[:count], *scenario_of(scenario))

    def global_cost(members, starts, count, scenario, data):
        if isinstance(model, om.ListModel):
            solution = [members[starts[i] : starts[i + 1]] for i in range(count)]
        else:
            assert not starts  # a null pointer
            solution = [None if value == -1 else value for value in members[:count]]
        return fn(solution, *scenario_of(scenario))

    return UNIT(unit_cost) if scope == "unit" else GLOBAL(global_cost)


def never(*args):
    raise AssertionError("the Python function was asked")


def steps(count, seed=0, **groups):
    config = om.SolverConfig(**groups)
    config.stop.step_limit = count
    config.stop.time_limit_seconds = 3600.0
    config.run.random_seed = seed
    config.perturbation.unimproved_steps = 300
    config.perturbation.polish_steps = 100
    return config


# -- the models: every kind of constraint on both shapes -------------------------------------

RNG = random.Random(4)
SIZE = [RNG.randint(1, 9) for _ in range(14)]
GAIN = [[RNG.uniform(-3, 5) for _ in range(4)] for _ in SIZE]
POINT = [(RNG.uniform(-9, 9), RNG.uniform(-9, 9)) for _ in SIZE]
SCENARIOS = [0.7, 1.0, 1.6]


def room(unit, members):  # too little for everybody; a fraction, which the hard level rounds up
    return 0.4 * max(0, sum(SIZE[m] for m in members) - 13)


def pay(value, members):
    return sum(GAIN[m][value] for m in members)


def length(route, members):
    stops = [(0.0, 0.0), *(POINT[m] for m in members), (0.0, 0.0)]
    return sum(math.dist(a, b) for a, b in zip(stops, stops[1:]))


def late(unit, members, slow):
    return sum(max(0.0, slow * SIZE[m] * (i + 1) - 9.5) for i, m in enumerate(sorted(members)))


def spread(solution):
    if solution and isinstance(solution[0], list):
        counts = [len(route) for route in solution]
    else:
        counts = [solution.count(value) for value in range(4)]
    return 1.3 * (max(counts) - min(counts)) + 0.5 * solution.count(None)


def total(solution, slow):
    return slow * spread(solution)


def near(a, b):
    return math.dist(POINT[a], POINT[b])


HARD = {"level": "hard"}
BASE = {"assignment": [(room, HARD), (pay, {"weight": 1.5})], "lists": [(room, HARD), (length, {})]}
KINDS = {
    "unit": ([], {}),
    "global": ([(spread, {"scope": "global", "level": "medium"})], {}),
    "scenario unit": ([(late, {"risk": om.cvar(0.5), "weight": 0.3})], {"scenarios": SCENARIOS}),
    "scenario global": ([(total, {"risk": om.worst_case(), "scope": "global"})], {"scenarios": SCENARIOS}),
    "unassigned": ([(spread, {"scope": "global"})], {"allow_unassigned": True, "unassigned_penalties": [0.7] * 14}),
    "distance": ([], {"distance": near}),
}


def make(shape, kind, native):
    """The model of a shape and a kind, with its Python functions or with native copies and none to fall back on."""
    more, options = KINDS[kind]
    if shape == "assignment":
        model = om.AssignmentModel(entities=len(SIZE), values=4, **options)
    else:
        model = om.ListModel(lists=4, elements=len(SIZE), **options)
    for fn, how in BASE[shape] + more:
        if native:
            model.constraint(never, name=fn.__name__, native=native_copy(model, fn, **how), **how)
        else:
            model.constraint(fn, **how)
    if native and model.distance is not None:
        model.native_distance = DISTANCE(lambda a, b, data: near(a, b))
        model.distance = never
    return model


BOTH = pytest.mark.parametrize("shape", ["assignment", "lists"])
EVERY = pytest.mark.parametrize("kind", list(KINDS))


@BOTH
@EVERY
def test_a_native_copy_gives_the_same_solve(shape, kind):
    in_python, native = make(shape, kind, native=False), make(shape, kind, native=True)
    strategies = {"descent_weight": 0.05, "ruin_recreate_weight": 0.05, "iterated_local_search_weight": 0.02}
    for config in (steps(1500), steps(500, 3, strategies=strategies)):
        config.strategies.iterated_local_search_max_evaluations = 200
        reports = {id(in_python): [], id(native): []}
        solved = [
            om.solve(model, config=config, on_new_best=lambda *report, to=reports[id(model)]: to.append(report))
            for model in (in_python, native)
        ]
        assert solved[0] == solved[1]
        assert bool(solved[0].unassigned) == (kind == "unassigned")
        assert reports[id(in_python)] == reports[id(native)] != []
        assert om.calculate_score(in_python, solved[0]) == solved[0].score


@BOTH
@EVERY
def test_full_assert_checks_a_native_solve(shape, kind):
    om.solve(make(shape, kind, native=True), config=steps(150), full_assert=True)


def test_a_native_solve_keeps_pinned_entities_and_a_warm_start():
    values = [e % 4 for e in range(14)]
    solved = []
    for native in (False, True):
        model = make("assignment", "global", native)
        model.pinned = [0, 5]
        solved.append(om.solve(model, config=steps(600), initial_solution=values))
        assert (solved[-1].values[0], solved[-1].values[5]) == (0, 1)
    assert solved[0] == solved[1]
    start = [[3, 1, 2], [], list(range(4, 14)), [0]]
    kept = om.solve(make("lists", "unassigned", native=True), time_limit_seconds=0, initial_solution=start)
    assert kept.lists == start
    solved = [
        om.solve(make("lists", "unassigned", native), config=steps(600), initial_solution=start)
        for native in (False, True)
    ]
    assert solved[0] == solved[1]


@BOTH
@EVERY
def test_parallel_starts_give_the_best_single_start(shape, kind):
    model = make(shape, kind, native=True)
    single = [om.solve(model, config=steps(400, seed)) for seed in (3, 4, 5)]
    reports = []
    together = om.solve(
        model, config=steps(400, 3), parallel_solver_count=3, on_new_best=lambda *report: reports.append(report)
    )
    assert together == max(single, key=lambda solution: solution.score)  # the lowest start on ties
    first = []
    om.solve(model, config=steps(400, 3), on_new_best=lambda *report: first.append(report))
    assert reports == first  # only the first start reports


def test_parallel_starts_need_a_native_copy_of_every_constraint():
    model = make("lists", "unit", native=True)
    model.constraint(spread, scope="global", native=False)
    model.constraint(pay, name="pay_too", native=False)
    with pytest.raises(ValueError, match="parallel_solver_count must be 1.* single-start: spread, pay_too$"):
        om.solve(model, config=steps(10), parallel_solver_count=2)
    om.solve(model, config=steps(10))  # some native, some Python: one start


# -- where Python is asked -------------------------------------------------------------------


@pytest.mark.parametrize("starts", [1, 3])
@pytest.mark.parametrize("answer", [math.nan, math.inf, -math.inf, -1.0])
def test_python_is_asked_where_the_native_answer_is_no_cost(answer, starts):
    asked = []

    def room_of_some(unit, members):
        asked.append((unit, len(members)))
        return room(unit, members)

    def native_room(unit, members, count, scenario, data):
        return answer if count % 2 else room(unit, members[:count])

    model = om.AssignmentModel(entities=14, values=4)
    model.constraint(room_of_some, level="hard", native=UNIT(native_room))
    model.constraint(never, name="pay", weight=1.5, native=native_copy(model, pay))
    solved = om.solve(model, config=steps(400), parallel_solver_count=starts)
    assert asked and all(count % 2 for _, count in asked)
    in_python = make("assignment", "unit", native=False)
    assert solved == max((om.solve(in_python, config=steps(400, s)) for s in range(starts)), key=lambda s: s.score)


@BOTH
@pytest.mark.parametrize("scope", ["unit", "global"])
def test_python_is_asked_for_one_scenario(shape, scope):
    asked = set()
    fn = late if scope == "unit" else total

    def recorded(*args):
        asked.add(args[-1])
        return fn(*args)

    solved = []
    for native in (False, True):
        model = make(shape, "unit", native=False)
        model.scenarios = SCENARIOS
        how = {"scope": scope, "risk": om.expected()}
        if native:
            copy = native_copy(model, fn, **how)

            def some(*args, copy=copy):
                return math.nan if args[-2] == 1 else copy(*args)

            model.constraint(recorded, name="c", native=(UNIT if scope == "unit" else GLOBAL)(some), **how)
        else:
            model.constraint(fn, name="c", **how)
        solved.append(om.solve(model, config=steps(150)))
    assert solved[0] == solved[1]
    assert asked == {SCENARIOS[1]}


@pytest.mark.parametrize("starts", [1, 3])
def test_the_python_exception_ends_the_solve_as_it_is(starts):
    error = KeyError("no such item")

    def broken(unit, members):
        raise error

    model = om.AssignmentModel(entities=6, values=2)
    model.constraint(broken, native=UNIT(lambda unit, members, count, scenario, data: math.nan if count > 2 else 0.0))
    with pytest.raises(KeyError, match="no such item") as raised:
        om.solve(model, config=steps(500), parallel_solver_count=starts)
    assert raised.value is error
    assert "in broken" in "".join(traceback.format_exception(raised.value))


@pytest.mark.parametrize("starts", [1, 3])
def test_the_python_answer_is_checked(starts):
    def solve(answer, **how):
        model = om.AssignmentModel(entities=6, values=2)
        model.constraint(lambda unit, members: answer, name="c", native=UNIT(lambda *_: math.nan), **how)
        om.solve(model, config=steps(50), parallel_solver_count=starts)

    with pytest.raises(ValueError, match="constraint 'c' returned nan: a cost must be finite"):
        solve(math.nan)
    with pytest.raises(ValueError, match="constraint 'c' returned -2 on the hard level: a hard cost must be 0 or more"):
        solve(-2, level="hard")
    with pytest.raises(TypeError, match="constraint 'c' returned a str: a cost is a number"):
        solve("cheap")
    solve(-2)  # a reward


# -- the distance ----------------------------------------------------------------------------


@BOTH
@pytest.mark.parametrize("starts", [1, 3])
def test_a_python_distance_is_asked_once_on_the_calling_thread(shape, starts):
    asked = []

    def distance(a, b):
        asked.append((threading.get_ident(), a, b))
        return near(a, b)

    model = make(shape, "unit", native=True)
    model.distance = distance
    config = steps(400)
    config.selection.nearby_size = 5
    solved = om.solve(model, config=config, parallel_solver_count=starts)
    pairs = {(threading.get_ident(), a, b) for a in range(14) for b in range(14) if a != b}
    assert len(asked) == len(pairs) and set(asked) == pairs
    model = make(shape, "distance", native=True)
    assert om.solve(model, config=config, parallel_solver_count=starts) == solved


def test_equal_distances_and_a_long_nearby_list_keep_their_order():
    for size in (1, 3, 13, 40):
        config = steps(300)
        config.selection.nearby_size = size
        solved = []
        for native in (False, True):
            model = make("lists", "unit", native=True)
            model.distance = lambda a, b: abs(a - b) % 3  # many ties
            if native:
                model.native_distance = DISTANCE(lambda a, b, data: math.nan if a == 2 else abs(a - b) % 3)
            solved.append(om.solve(model, config=config))
        assert solved[0] == solved[1]


# -- the GIL, on_new_best and Ctrl-C ---------------------------------------------------------


@pytest.mark.parametrize("starts", [1, 2])
def test_another_thread_runs_during_a_native_solve_and_can_end_it(starts):
    model = om.AssignmentModel(entities=30, values=3)
    model.constraint(never, name="constant", native=CONSTANT)

    def interrupt():
        time.sleep(0.05)  # on_new_best has returned: this goes on only if the solve holds no GIL
        _thread.interrupt_main()

    previous = signal.signal(signal.SIGINT, signal.default_int_handler)
    try:
        started = time.monotonic()
        with pytest.raises(KeyboardInterrupt):
            om.solve(
                model,
                time_limit_seconds=60,
                parallel_solver_count=starts,
                on_new_best=lambda *_: threading.Thread(target=interrupt).start(),
            )
        assert time.monotonic() - started < 30
    finally:
        signal.signal(signal.SIGINT, previous)


@pytest.mark.parametrize("starts", [1, 3])
def test_an_exception_of_on_new_best_ends_the_solve_as_it_is(starts):
    error = RuntimeError("seen enough")

    def report(step, score):
        assert isinstance(score, om.Score)
        if step > 0:
            raise error

    with pytest.raises(RuntimeError) as raised:
        om.solve(
            make("lists", "unit", native=True),
            time_limit_seconds=600,
            parallel_solver_count=starts,
            on_new_best=report,
        )
    assert raised.value is error


INTERRUPTED = """
import ctypes, signal, sys
from optimaru import modeling as om

signal.signal(signal.SIGINT, signal.default_int_handler)
starts, entities, values = map(int, sys.argv[1:])
model = om.AssignmentModel(entities=entities, values=values)
model.constraint(lambda value, members: 0, name="constant", native=ctypes.pythonapi.PyFloat_GetMin)
print("solving", flush=True)
try:
    om.solve(model, time_limit_seconds=60, parallel_solver_count=starts, on_new_best=lambda *_: print("searching", flush=True))
except KeyboardInterrupt:
    print("interrupted", flush=True)
"""


@pytest.mark.skipif(sys.platform == "win32", reason="no SIGINT to a child process")
@pytest.mark.parametrize("starts", [1, 3])
@pytest.mark.parametrize("stage, entities, values", [("searching", 50, 4), ("solving", 200_000, 5_000)])
def test_ctrl_c_ends_a_native_solve(starts, stage, entities, values):
    # The large model is still in its construction when the signal comes.
    command = [sys.executable, "-c", INTERRUPTED, str(starts), str(entities), str(values)]
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as child:
        try:
            while child.stdout.readline().strip() != stage:
                assert child.poll() is None
            time.sleep(0.3)
            sent = time.monotonic()
            child.send_signal(signal.SIGINT)
            assert [line.strip() for line in child.stdout][-1] == "interrupted"
            assert time.monotonic() - sent < 30  # about 0.1 s where nothing else runs
        finally:
            child.kill()


# -- what a native copy can be ---------------------------------------------------------------


def test_the_data_of_a_native_copy_is_handed_over():
    prices = (ctypes.c_double * 3)(5.0, 7.0, 11.0)

    def cost(unit, members, count, scenario, data):
        assert scenario == 0
        table = ctypes.cast(data, ctypes.POINTER(ctypes.c_double))
        return sum(table[m] for m in members[:count]) if unit == 1 else 0.0

    function = UNIT(cost)
    address = ctypes.cast(function, ctypes.c_void_p).value
    native = om.NativeCost("cost", address, ctypes.addressof(prices), keep=(function, prices))
    model = om.AssignmentModel(entities=3, values=2)
    model.constraint(never, name="cost", native=native)
    assert model.constraints[0].native is native
    assert om.solve(model, time_limit_seconds=0, initial_solution=[1, 0, 1]).score.soft == -16.0


def test_a_solve_keeps_what_its_native_copies_point_into():
    model = make("assignment", "distance", native=True)
    expected = om.solve(model, config=steps(600))
    kept = [weakref.ref(c.native.keep) for c in model.constraints] + [weakref.ref(model.native_distance)]

    def drop(*_):  # the model lets go of its functions during the solve
        model.constraints.clear()
        model.distance = model.native_distance = None
        gc.collect()

    assert om.solve(model, config=steps(600), parallel_solver_count=2, on_new_best=drop).score >= expected.score
    gc.collect()
    assert [ref() for ref in kept] == [None] * len(kept)


def test_what_is_no_native_copy_is_refused():
    model = om.AssignmentModel(entities=2, values=2, scenarios=[1, 2])
    copy = UNIT(lambda *_: 0.0)
    with pytest.raises(ValueError, match="b: a batch=True function has no compiled copy"):
        model.constraint(never, name="b", risk=om.expected(), batch=True, native=copy)
    with pytest.raises(TypeError, match="b: native must be 'auto', False, a NativeCost or a ctypes function"):
        model.constraint(never, name="b", native=lambda unit, members: 0.0)
    with pytest.raises(ValueError, match="b: the native function's address is null"):
        model.constraint(never, name="b", native=UNIT())
    assert model.constraints == []
    model.constraint(never, name="automatic")
    model.constraint(never, name="python", native=False)
    model.constraint(never, name="given", native=copy)
    assert [c.native for c in model.constraints[:2]] == ["auto", False]
    assert (model.constraints[2].native.name, model.constraints[2].native.keep) == ("given", copy)
    model.constraint(lambda unit, members: [0.0, 0.0], name="batched", risk=om.expected(), batch=True, native=False)
    model.native_distance = DISTANCE(lambda a, b, data: 0.0)
    with pytest.raises(ValueError, match="the model has no distance"):
        om.solve(model, config=steps(10))
