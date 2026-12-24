"""Cost libraries: cost functions in C++, built, loaded and called here (optimaru/modeling/_cost_library.py).

They need a C++ compiler, which a machine that runs these tests has: it built the extension. The
functions are called as the engine calls them, by the two addresses of a `NativeCost`.
"""

import copy
import ctypes
import gc
import json
import math
import os
import random
import re
import subprocess
import sys
import weakref
from concurrent.futures import ThreadPoolExecutor
from enum import IntEnum
from pathlib import Path
from types import SimpleNamespace

import numpy as np
import pytest

from optimaru import _native

from .._build import use_case_module

use_case_module("modeling")

from optimaru.modeling._cost_library import CostLibrary, _header, build_costs, load_costs  # noqa: E402
from optimaru.modeling._native_cost import NativeCost  # noqa: E402

SOURCES = Path(__file__).resolve().parent / "cost_library"

pytestmark = pytest.mark.skipif(sys.platform == "win32", reason="C++ of your own is not supported on Windows yet")

Ints = ctypes.POINTER(ctypes.c_int)
UnitCost = ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, Ints, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
GlobalCost = ctypes.CFUNCTYPE(ctypes.c_double, Ints, Ints, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)
Distance = ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, ctypes.c_int, ctypes.c_void_p)


def ask(cost: NativeCost, unit: int, members=(), scenario: int = 0) -> float:
    """What the cost of a unit is, as the engine asks for it."""
    return UnitCost(cost.address)(unit, (ctypes.c_int * len(members))(*members), len(members), scenario, cost.data)


@pytest.fixture(scope="module", autouse=True)
def native_cache(tmp_path_factory):
    """A cache of this run's own, so that every library is compiled once, and compiled."""
    directory = tmp_path_factory.mktemp("native")
    with pytest.MonkeyPatch.context() as patch:
        patch.setenv(_native.CACHE_VARIABLE, str(directory))
        yield directory


@pytest.fixture
def compiler_runs(monkeypatch):
    """The compiler commands that make a library, one per run."""
    runs = []
    run = subprocess.run

    def recorded(command, **keywords):
        if "-shared" in command:
            runs.append(command)
        return run(command, **keywords)

    monkeypatch.setattr(_native.subprocess, "run", recorded)
    return runs


def build(directory: Path, text: str, *, name: str = "costs", flags=(), **keywords) -> CostLibrary:
    """`build_costs` of a source with this text, without the time the optimizer takes."""
    source = directory / f"{name}.cpp"
    source.write_text(text, encoding="utf-8")
    return build_costs(source, flags=["-O0", *flags], **keywords)


# --- a cost is its Python function ----------------------------------------------------------


def routes_data(seed: int) -> dict:
    """What routes.cpp reads, as plain Python data of a small random problem."""
    draw = random.Random(seed)
    visits, vehicles = draw.randint(5, 30), draw.randint(1, 5)
    places = range(visits + 1)
    return {
        "depot": visits,
        "rate": draw.uniform(0.1, 3),
        "demand": [draw.randint(0, 20) for _ in range(visits)],
        "capacity": [draw.randint(10, 60) for _ in range(vehicles)],
        "urgent": [draw.random() < 0.3 for _ in range(visits)],
        "minutes": [[draw.uniform(0, 50) for _ in places] for _ in places],
        "windows": [(draw.randint(0, 50), draw.randint(50, 200)) for _ in range(visits)],
        "needs": [[draw.randrange(4) for _ in range(draw.randint(0, 3))] for _ in range(visits - 2)] + [[], [1]],
        "skills": [[draw.random() < 0.5 for _ in range(4)] for _ in range(vehicles)],
        "delay": [[draw.gauss(0, 5) for _ in range(visits)] for _ in range(3)],
    }


class Routes:
    """The Python functions that routes.cpp has in C++. (`sum` of floats would round in another way.)"""

    def __init__(self, data: dict) -> None:
        self.data = SimpleNamespace(**data)

    def capacity(self, vehicle, visits):
        return max(0, sum(self.data.demand[v] for v in visits) - self.data.capacity[vehicle])

    def travel(self, vehicle, visits):
        rate, minutes, depot = self.data.rate, self.data.minutes, self.data.depot
        if not visits:
            return 0
        total = rate * minutes[depot][visits[0]] + rate * minutes[visits[-1]][depot]
        for a, b in zip(visits, visits[1:]):
            total += rate * minutes[a][b]
        return total

    def lateness(self, vehicle, visits):
        clock, late, here = 0, 0, self.data.depot
        for visit in visits:
            opens, closes = self.data.windows[visit]
            clock = max(clock + self.data.minutes[here][visit], opens)
            if clock > closes:
                late += (clock - closes) * (10 if self.data.urgent[visit] else 1)
            here = visit
        return late

    def missing_skills(self, vehicle, visits):
        return sum(not self.data.skills[vehicle][skill] for visit in visits for skill in self.data.needs[visit])

    def round(self, vehicle, visits):
        return math.floor(sum({self.data.demand[v] for v in visits}) / 4 + 0.6)

    def time(self, vehicle, visits, scenario):
        total = scenario
        for visit in visits:
            total += self.data.delay[scenario][visit]
        return total


@pytest.fixture(scope="module")
def routes():
    """routes.cpp as a user builds it, optimized."""
    return build_costs(SOURCES / "routes.cpp", data=routes_data(0))


@pytest.mark.parametrize("seed", range(5))
def test_a_cost_is_what_its_python_function_returns(routes, seed):
    """To the last digit."""
    data = routes_data(seed)
    costs, python, draw = load_costs(routes.path, data=data), Routes(data), random.Random(seed)
    for _ in range(300):
        vehicle = draw.randrange(len(data["capacity"]))
        visits = draw.sample(range(data["depot"]), draw.randint(0, data["depot"]))
        for name in ("capacity", "travel", "lateness", "missing_skills", "round"):
            assert ask(costs[name], vehicle, visits) == getattr(python, name)(vehicle, visits), name
        for scenario in range(3):
            assert ask(costs["time"], vehicle, visits, scenario) == python.time(vehicle, visits, scenario)


# --- the data -------------------------------------------------------------------------------


class Level(IntEnum):
    HIGH = 7


#: An entry of every type that data can have, in the order of every_type.cpp: the value, its type in C++ and the
#: numbers that are there.
EVERY_TYPE = {
    "flag": (True, "bool", [1]),
    "whole": (-(2**63), "long long", [-(2**63)]),
    "real": (0.1, "double", [0.1]),
    "flags": ([True, np.False_, True], "Array<bool>", [1, 0, 1]),
    "wholes": ([3, True, np.int8(-4), Level.HIGH, 2**62], "Array<long long>", [3, 1, -4, 7, 2**62]),
    "reals": ((0.1, 2, np.float32(0.5), math.inf), "Array<double>", [0.1, 2, 0.5, math.inf]),
    "stretch": (range(9, 2, -3), "Array<long long>", [9, 6, 3]),
    "codes": (np.array([7, -(2**31)], dtype=np.int32), "Array<int>", [7, -(2**31)]),
    "backwards": (np.array([0.5, 1.5, 2.5, 3.5])[::-2], "Array<double>", [3.5, 1.5]),
    "nothing": ([], "Array<long long>", []),
    "flag_table": (np.array([[True, False], [False, False]]), "Table<bool>", [[1, 0], [0, 0]]),
    "whole_table": (np.array([[1, 2, 3], [4, 5, 6]]), "Table<long long>", [[1, 2, 3], [4, 5, 6]]),
    "real_table": (np.array([[1, 2], [0.5, 4]]), "Table<double>", [[1, 2], [0.5, 4]]),
    "code_table": (np.arange(6, dtype=np.int32).reshape(2, 3).T, "Table<int>", [[0, 3], [1, 4], [2, 5]]),
    "empty_table": (np.empty((0, 4)), "Table<double>", []),
    "flag_rows": ([[True], [False, True]], "Rows<bool>", [[1], [0, 1]]),
    "whole_rows": ([[], range(3), [], (5,)], "Rows<long long>", [[], [0, 1, 2], [], [5]]),
    "real_rows": ([np.array([1, 2]), np.array([0.5]), []], "Rows<double>", [[1, 2], [0.5], []]),
}


def build_reader(*flags: str) -> CostLibrary:
    data = {name: value for name, (value, _, _) in EVERY_TYPE.items()}
    return build_costs(SOURCES / "every_type.cpp", data=data, flags=["-O0", *flags])


@pytest.fixture(scope="module")
def reader():
    """every_type.cpp, whose costs read any entry of the data, by its number."""
    return build_reader()


@pytest.mark.parametrize("name", EVERY_TYPE)
def test_every_type_arrives_as_it_was(reader, name):
    """Each number, at its place and in the order of the entry, and the sizes."""
    entry = list(EVERY_TYPE).index(name)
    _, kind, numbers = EVERY_TYPE[name]
    assert re.search(rf"^    (optimaru::)?{kind} {name};$", _header(reader._entries).read_text(), re.MULTILINE)

    def number(*place):
        return ask(reader["value_at"], entry, place)

    def extent(which):
        return ask(reader["extent"], entry, [which])

    in_order = numbers
    if kind.startswith(("Table", "Rows")):
        in_order = [value for row in numbers for value in row]
        assert extent(0) == len(numbers)
        assert [[number(r, c) for c in range(len(row))] for r, row in enumerate(numbers)] == numbers
        if kind.startswith("Rows"):
            assert [extent(1 + r) for r in range(len(numbers))] == [len(row) for row in numbers]
        else:
            assert extent(1) == (len(numbers[0]) if numbers else 4)
    elif kind.startswith("Array"):
        assert extent(0) == len(numbers)
        assert [number(i) for i in range(len(numbers))] == numbers
    else:
        assert [number()] == numbers
    assert [ask(reader["number"], entry, [i]) for i in range(len(in_order))] == in_order
    assert math.isnan(ask(reader["number"], entry, [len(in_order)]))  # there are no more


def test_the_struct_is_as_long_as_in_cpp(reader):
    assert reader.handle.size_of_data() == ctypes.sizeof(reader._data)


@pytest.mark.parametrize(
    ("value", "error", "message"),
    [
        (None, TypeError, "data['x'] is None, which is no number for C++: give a number that stands for it"),
        ("north", TypeError, "data['x'] is 'north', which is no number for C++: give a number for each name"),
        ({0: 5}, TypeError, "data['x'] is {0: 5}, which is no number for C++: give a list with the value of 0 first"),
        ({3, 4}, TypeError, "data['x'] is {3, 4}, which is no number for C++: give a list, sorted"),
        (1j, TypeError, "data['x'] is 1j, which is no number for C++: give a bool, an int or a float, a list of"),
        ([1, 2, None], TypeError, "data['x'][2] is None"),
        ([[1, 2], [3, "4"]], TypeError, "data['x'][1][1] is '4'"),
        ([{1, 2}], TypeError, "data['x'][0] is {1, 2}"),
        ([[[1]]], TypeError, "data['x'][0][0] is [1]"),
        ([1, [2, 3]], TypeError, "data['x'][1] is [2, 3]"),
        ([[1, 2], 3], TypeError, "data['x'][1] is 3, among rows: give a list of rows or a list of numbers"),
        (2**63, ValueError, "data['x'] has 9223372036854775808, which does not fit in 64 bits: give a float"),
        ([[0], [1, -(2**63) - 1]], ValueError, "data['x'] has -9223372036854775809, which does not fit in 64 bits"),
        ([0.5, 10**400], ValueError, "data['x'] has 10000"),
        (np.zeros(2, np.float32), TypeError, "data['x'] is of the type ndarray, of float32: give an array of float64"),
        (np.zeros((2, 2), np.uint8), TypeError, "data['x'] is of the type ndarray, of uint8"),
        (np.array([1, None]), TypeError, "data['x'] is of the type ndarray, of object"),
        (np.array(["2027-03-01"], "datetime64[D]"), TypeError, "data['x'] is of the type ndarray, of datetime64[D]"),
        (
            np.zeros((2, 3, 4)),
            ValueError,
            "data['x'] has 3 dimensions, and C++ reads one or two: .reshape(-1, columns)",
        ),
    ],
)
def test_an_entry_that_cpp_cannot_read_is_refused_by_name(value, error, message):
    with pytest.raises(error, match=re.escape(message)):
        build_costs(SOURCES / "routes.cpp", data={"before": 1, "x": value})


@pytest.mark.parametrize("name", ["class", "co_await", "Data", "2nd", "max load", "café", "", 3])
def test_a_name_that_cpp_cannot_have_is_refused(name):
    with pytest.raises(ValueError, match=re.escape(f"data has an entry {name!r}, which is no name in C++")):
        build_costs(SOURCES / "routes.cpp", data={name: 1})


def test_the_data_is_a_dict():
    with pytest.raises(TypeError, match="data takes a dict, .* not list"):
        build_costs(SOURCES / "routes.cpp", data=[1, 2])


def test_the_data_is_a_copy(routes):
    data = routes_data(0) | {"demand": np.arange(50)}
    costs = load_costs(routes.path, data=data)
    before = [ask(costs[name], 0, range(5)) for name in ("round", "travel")]
    data["demand"][:] = 1000
    data["minutes"][0][1] = 1000.0
    assert [ask(costs[name], 0, range(5)) for name in ("round", "travel")] == before


def test_the_data_lives_as_long_as_a_cost_does(routes):
    """The engine holds the cost alone. When it lets go, nothing else keeps the data."""
    data = routes_data(3)
    costs, python, visits = load_costs(routes.path, data=data), Routes(data), range(5)
    travel, lateness, library = costs["travel"], copy.deepcopy(costs["lateness"]), weakref.ref(costs)
    assert (travel.name, lateness.name) == ("travel", "lateness")
    del costs
    gc.collect()
    filled = [np.full(1000, -1.0) for _ in range(1000)]  # any memory that was given back
    assert ask(travel, 0, visits) == python.travel(0, visits)
    del travel, filled
    gc.collect()
    assert ask(lateness, 0, visits) == python.lateness(0, visits)
    del lateness
    gc.collect()
    assert library() is None


# --- no answer ------------------------------------------------------------------------------


@pytest.mark.parametrize(
    ("name", "place", "reason"),
    [
        ("wholes", [5], "index 5, but there are 5"),
        ("wholes", [-1], "index -1, but there are 5"),
        ("nothing", [0], "index 0, but there are 0"),
        ("whole_table", [0, 3], "index 3, but there are 3"),
        ("whole_table", [1, -1], "index -1, but there are 3"),
        ("whole_table", [2, 0], "row 2, but there are 2"),
        ("empty_table", [0, 0], "row 0, but there are 0"),
        ("whole_rows", [1, 3], "index 3, but there are 3"),
        ("whole_rows", [-1, 0], "row -1, but there are 4"),
        ("wholes", [], "index 0, but there are 0"),  # of the members
    ],
)
def test_an_index_out_of_range_is_no_cost(reader, name, place, reason):
    assert math.isnan(ask(reader["value_at"], list(EVERY_TYPE).index(name), place))
    assert reader.last_error() == reason


def test_the_check_of_an_index_can_be_taken_out():
    """The number before the second row of a table is the last one of the first."""
    unchecked = build_reader("-DOPTIMARU_COST_UNCHECKED")
    assert ask(unchecked["value_at"], list(EVERY_TYPE).index("whole_table"), [1, -1]) == 3


def test_a_unit_without_members_has_no_first_one(reader):
    assert (ask(reader["first"], 0, [4, 5]), ask(reader["last"], 0, [4, 5])) == (4, 5)
    assert math.isnan(ask(reader["first"], 0)) and reader.last_error() == "index 0, but there are 0"
    assert math.isnan(ask(reader["last"], 0)) and reader.last_error() == "index -1, but there are 0"


@pytest.mark.parametrize(
    ("how", "reason"),
    [
        (0, "no road to visit 57"),
        (1, "the function threw something that is not a std::exception"),
        (2, "the function returned NaN"),
        (3, "x" * 255),
    ],
)
def test_a_body_that_fails_is_no_cost(reader, how, reason):
    assert math.isnan(ask(reader["fails"], how, [57]))
    assert ask(reader["fails"], 4) == 4 and reader.last_error() == reason


def test_several_threads_ask_at_once(routes, reader):
    """Each gets its own answers, and the reason of its own failure."""
    data = routes_data(1)
    costs, python, draw = load_costs(routes.path, data=data), Routes(data), random.Random(1)
    units = [draw.sample(range(data["depot"]), draw.randint(0, data["depot"])) for _ in range(50)]
    expected = [python.lateness(0, visits) for visits in units]

    def work(thread: int) -> bool:
        for turn in range(thread, 400, 8):
            assert [ask(costs["lateness"], 0, visits) for visits in units] == expected
            assert math.isnan(ask(reader["fails"], 0, [turn]))
            assert reader.last_error() == f"no road to visit {turn}"
        return True

    with ThreadPoolExecutor(8) as pool:
        assert all(pool.map(work, range(8)))


# --- building -------------------------------------------------------------------------------


def test_only_another_type_is_compiled_again(tmp_path, compiler_runs):
    text = """
    OPTIMARU_COST(load, unit, members, data) {
        double load = 0;
        for (int member : members) load += data.weight[member] * data.factor[unit][0];
        return load + data.factor[unit].size();
    }
    """
    data = {"weight": [1, 2, 3], "factor": [[2], [3]]}
    first = build(tmp_path, text, data=data)
    assert ask(first["load"], 1, [0, 2]) == 13 and len(compiler_runs) == 1

    again = build(tmp_path, text, data={"weight": [5] * 9, "factor": [[1, 1], [4, 0], [7, 7]]})
    assert ask(again["load"], 2, [8]) == 37 and ask(first["load"], 1, [0, 2]) == 13
    assert again.path == first.path and len(compiler_runs) == 1

    floats = build(tmp_path, text, data=data | {"weight": [0.5, 2, 3]})
    assert ask(floats["load"], 1, [0, 2]) == 11.5 and len(compiler_runs) == 2
    # The length of a row is no type: the next day's rows may have other ones.
    ragged = build(tmp_path, text, data=data | {"factor": [[2, 9], [3]]})
    assert (ask(ragged["load"], 0, [0]), ask(ragged["load"], 1, [0])) == (4, 4) and len(compiler_runs) == 2


def test_what_the_compiler_says_is_about_the_lines_of_the_source(tmp_path):
    typo = "OPTIMARU_COST(load, unit, members, data) {\n    return data.wieght[unit];\n}\n"
    with pytest.raises(_native.CompileError, match=r"/costs\.cpp:2:\d+: error: .*wieght"):
        build(tmp_path, typo, data={"weight": [1, 2]})
    # Without this error the function would run on into whatever follows it.
    no_return = "OPTIMARU_COST(load, unit, members, data) {\n    if (unit > 2) return 1;\n}\n"
    with pytest.raises(_native.CompileError, match=r"/costs\.cpp:3:\d+: error: .*non-void function"):
        build(tmp_path, no_return)
    with pytest.raises(_native.CompilerNotFoundError, match="no-such-compiler"):
        build(tmp_path, typo, compiler="no-such-compiler")


def test_flags_add_to_the_package_s_own(tmp_path):
    costs = build(
        tmp_path,
        "OPTIMARU_COST(limit, unit, members, data) { return LIMIT + (__cplusplus > 201703 ? 0.5 : 0); }",
        flags=["-DLIMIT=7", "-std=c++20"],
    )
    assert ask(costs["limit"], 0) == 7.5


def test_a_sum_that_would_drop_fractions_does_not_compile(tmp_path):
    """With whole numbers in the data it would be right, and wrong without a word once they are floats."""
    text = """OPTIMARU_COST(load, unit, members, data) {
        long long load = 0;
        for (int member : members) load += data.weight[member];
        return load;
    }"""
    assert ask(build(tmp_path, text, data={"weight": [1, 2]})["load"], 0, [0, 1]) == 3
    with pytest.raises(_native.CompileError, match=r"/costs\.cpp:3:\d+: error: .*conversion"):
        build(tmp_path, text, data={"weight": [0.5, 0.7]})


def test_windows_is_refused_and_not_tried(routes, monkeypatch):
    monkeypatch.setattr(sys, "platform", "win32")
    for attempt in (lambda: build_costs(SOURCES / "routes.cpp"), lambda: load_costs(routes.path)):
        with pytest.raises(NotImplementedError, match="not supported on Windows yet"):
            attempt()


# --- a library ------------------------------------------------------------------------------


@pytest.mark.parametrize("name", ["capacty", "wait", "floor"])
def test_a_cost_that_is_not_there(routes, name):
    """Not even one that the C library has, whose functions are found through any library."""
    with pytest.raises(
        KeyError, match=rf"has no cost '{name}': in C\+\+, OPTIMARU_COST\({name}, unit, members, data\)"
    ):
        routes[name]


def test_a_library_does_not_list_its_costs(routes):
    with pytest.raises(TypeError, match="not iterable"):
        list(routes)


def test_a_cost_knows_what_it_is_called_with(routes, tmp_path):
    from optimaru import modeling as om

    model = om.ListModel(2, 5, distance=lambda a, b: 0)
    model.constraint(lambda lists: 0, name="longest", scope="global", native=routes["capacity"])
    with pytest.raises(ValueError, match="longest: capacity is the copy of a unit function, and this is a global one"):
        om.compile_report(model)
    model = om.ListModel(2, 5, distance=lambda a, b: 0, native_distance=routes["travel"])
    with pytest.raises(ValueError, match="distance=: travel is the copy of a unit function, and this is a distance"):
        om.solve(model, time_limit_seconds=0.1)
    assert load_costs(plain_library(tmp_path), data=PLAIN)["metres"].form is None


def test_two_libraries_have_a_cost_of_the_same_name(tmp_path, reader):
    text = "OPTIMARU_COST(size, unit, members, data) { return %d * members.size() + data.more; }"
    one = build(tmp_path, text % 1, name="one", data={"more": 0.25})
    ten = build(tmp_path, text % 10, name="ten", data={"more": 0.5})
    assert (ask(one["size"], 0, [1, 2]), ask(ten["size"], 0, [1, 2])) == (2.25, 20.5)
    assert math.isnan(ask(reader["fails"], 1))
    assert one.last_error() == ten.last_error() == ""


def test_an_output_is_loaded_where_there_is_no_compiler(tmp_path):
    """In a process that has the file, data as JSON gives it, and neither a compiler, a cache nor numpy."""
    output, data = tmp_path / "shipped" / "routes.costs", routes_data(4)
    build_costs(SOURCES / "routes.cpp", data=data, output=output)
    script = (
        "import ctypes, json, sys\n"
        "from optimaru.modeling._cost_library import load_costs\n"
        "travel = load_costs(sys.argv[1], data=json.load(sys.stdin))['travel']\n"
        "ask = ctypes.CFUNCTYPE(ctypes.c_double, ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.c_int,\n"
        "                       ctypes.c_int, ctypes.c_void_p)(travel.address)\n"
        "print(ask(0, (ctypes.c_int * 3)(2, 0, 1), 3, 0, travel.data), 'numpy' in sys.modules)\n"
    )
    environment = os.environ | {"CXX": "no-such-compiler", _native.CACHE_VARIABLE: str(output / "no directory")}
    command = [sys.executable, "-c", script, str(output)]
    ran = subprocess.run(command, input=json.dumps(data), env=environment, capture_output=True, text=True, check=True)
    assert ran.stdout.split() == [str(Routes(data).travel(0, [2, 0, 1])), "False"]


@pytest.mark.parametrize(
    ("changed", "reason"),
    [
        ({"load": 1}, "it has no load"),
        ({"demand": [0.5]}, "demand is Array<long long> in it and Array<double> in data="),
        ({"windows": [1, 2]}, "windows is Rows<long long> in it and Array<long long> in data="),
        ({"skills": [[1, 0]]}, "skills is Rows<bool> in it and Rows<long long> in data="),
        ({"demand": 5, "x": 1}, "it has no x, demand is Array<long long> in it and long long in data="),
        ({"depot": None, "rate": None}, "it reads depot, long long, it reads rate, double"),
    ],
)
def test_a_library_for_other_data_is_refused(routes, changed, reason):
    data = {name: value for name, value in (routes_data(0) | changed).items() if value is not None}
    with pytest.raises(ValueError, match=re.escape(f"was built for other data: {reason}. Build it again with this")):
        load_costs(routes.path, data=data)


def test_a_library_takes_data_that_its_types_hold(routes):
    """What is a float or a row of its own length in one problem may not be in the next. Nor does the order matter."""
    data = routes_data(2)
    data |= {"rate": 2, "minutes": [[round(m) for m in row] for row in data["minutes"]], "needs": [[1]] * data["depot"]}
    costs, python = load_costs(routes.path, data=dict(reversed(data.items()))), Routes(data)
    for name in ("travel", "lateness", "missing_skills"):
        assert ask(costs[name], 0, [3, 1, 2]) == getattr(python, name)(0, [3, 1, 2])
    # An empty list is one of any type.
    empty = {name: [] if isinstance(value, list) else value for name, value in data.items()}
    costs = load_costs(routes.path, data=empty | {"depot": 0})
    for name, what in (("capacity", "index"), ("travel", "row"), ("lateness", "row"), ("missing_skills", "row")):
        assert math.isnan(ask(costs[name], 0, [0])) and costs.last_error() == f"{what} 0, but there are 0"


def test_what_is_not_a_library_is_refused(tmp_path):
    with pytest.raises(FileNotFoundError):
        load_costs(tmp_path / "missing.so")
    with pytest.raises(ValueError, match=r"routes\.cpp is C\+\+ source: build_costs compiles it"):
        load_costs(SOURCES / "routes.cpp")
    text = tmp_path / "text.so"
    text.write_text("not a library")
    with pytest.raises(OSError):
        load_costs(text)


# --- functions without the macros -----------------------------------------------------------

PLAIN = {"limit": 4.0, "weights": [1, 2, 3], "road": [[0.5, 1], [2, 3]], "groups": [[1], [2, 3]]}


def plain_library(directory: Path, *flags: str) -> Path:
    """plain.c, compiled without anything of optimaru."""
    library = directory / "plain.so"
    subprocess.run(["cc", "-shared", "-fPIC", *flags, "-o", str(library), str(SOURCES / "plain.c"), "-lm"], check=True)
    return library


def test_a_plain_c_library_has_costs_under_their_own_names(tmp_path):
    costs = load_costs(plain_library(tmp_path), data=PLAIN)
    assert ask(costs["heavy"], 1, [0, 1, 2], scenario=10) == 14
    assert math.isnan(ask(costs["heavy"], 1, [3])) and costs.last_error() == ""
    distance = Distance(costs["metres"].address)
    assert [distance(a, b, costs["metres"].data) for a in (0, 1) for b in (0, 1)] == [0.5, 1, 2, 3]
    balance = GlobalCost(costs["balance"].address)
    assert balance((ctypes.c_int * 4)(0, -1, 2, -1), None, 4, 0, costs["balance"].data) == 2
    assert balance((ctypes.c_int * 4)(3, 1, 0, 2), (ctypes.c_int * 3)(0, 3, 4), 2, 0, costs["balance"].data) == 3
    with pytest.raises(KeyError, match="another tool exports a C function of that name"):
        costs["floor"]


def test_a_plain_c_library_can_say_what_it_reads(tmp_path):
    layout = r"double limit; Array<long long> weights;\nTable<double> road; Rows<long long> groups;"
    library = plain_library(tmp_path, f'-DLAYOUT="{layout}"')
    costs = load_costs(library, data={"groups": [[1], [2]], "road": [], "weights": [1, 2, 3], "limit": 4})
    assert ask(costs["heavy"], 1, [0, 1, 2], scenario=10) == 13
    with pytest.raises(ValueError, match="weights is Array<long long> in it and Array<double> in data="):
        load_costs(library, data=PLAIN | {"weights": [0.5]})


@pytest.mark.parametrize("member", ["double lat, lon", "double lat[3]", "double"])
def test_a_layout_that_is_not_understood_is_not_taken(tmp_path, member):
    library = plain_library(tmp_path, f'-DLAYOUT="{member}"')
    with pytest.raises(ValueError, match="was built for other data"):
        load_costs(library, data={"lat": 1.0})


def test_a_table_is_rows_of_one_length(tmp_path):
    library = plain_library(tmp_path, '-DLAYOUT="double limit; Array<long long> weights; Table<double> road; int more"')
    data = {"limit": 1.0, "weights": [1], "road": [[1, 2], [3, 4]], "more": True}
    metres = load_costs(library, data=data)["metres"]
    assert Distance(metres.address)(1, 0, metres.data) == 3
    with pytest.raises(ValueError, match="road is Table<double> in it and Rows<long long> in data="):
        load_costs(library, data=data | {"road": [[1, 2], [3]]})


def test_a_function_without_a_macro_reads_the_same_data(tmp_path):
    text = """
    extern "C" OPTIMARU_COST_EXPORT double metres(int a, int b, const void* data) {
        return optimaru::cost_or_nan([&] { return static_cast<const Data*>(data)->road[a][b]; });
    }
    """
    costs = build(tmp_path, text, data=PLAIN)
    distance = Distance(costs["metres"].address)
    assert distance(1, 0, costs["metres"].data) == 2
    assert math.isnan(distance(1, 2, costs["metres"].data)) and costs.last_error() == "index 2, but there are 2"
