"""The compiler of Python cost functions (optimaru/modeling/_compiler): a copy answers what its function answers.

The functions are in `cost_functions/`. All of a module are compiled into one library, whose tables are read with
their bounds checked, and every one is asked for the same costs as its Python function: units without members, with
one, with all of them, and random ones. Where Python raises, the copy has to have no answer (NaN).
"""

import ctypes
import importlib
import inspect
import marshal
import math
import random
import re
import sys

import pytest

from optimaru import _native

from .._build import use_case_module
from .cost_functions import MEMBERS, UNITS, Case

use_case_module("modeling")

from optimaru.modeling import _compiled  # noqa: E402
from optimaru.modeling._compiler import Function, Shape, translate, where  # noqa: E402

pytestmark = pytest.mark.skipif(sys.platform == "win32", reason="functions are not compiled on Windows yet")

MODULES = ("everyday", "state", "order", "numbers", "arrays", "library")
CASES = [case for name in MODULES for case in importlib.import_module(f"{__package__}.cost_functions.{name}").cases]
CALLS = 60

#: A table that notes when it is read past its end, in place of the plain pointer of a compiled function.
CHECKED_TABLE = """
#ifndef CHECKED_TABLE
#define CHECKED_TABLE
template <typename T>
struct Table {
    const T* items;
    Int size;
    const T& operator[](Int i) const { return items[known(i, size)]; }
};
extern "C" __attribute__((visibility("default"))) int wrong() { return wrong_places; }
#endif
"""


def translated(case: Case):
    shape = Shape(UNITS, MEMBERS, case.lists, case.unassigned, case.scenarios)
    return translate([Function(case.function, case.kind, bool(case.scenarios))], shape)


def checked(text: str, slots, number: int) -> str:
    """The C++ of one function, with a name of its own and every read of a table checked."""

    def table(found):
        kind, slot = found.groups()
        return (
            f"const Table<{kind}> T{slot}{{static_cast<const {kind}*>(slots[{slot}].table), {len(slots['T' + slot])}}};"
        )

    text = re.sub(r"const ([\w: ]+)\* const T(\d+) = static_cast<[^>]*>\(slots\[\d+\]\.table\);", table, text)
    text = text.replace("using namespace modeling::compiled;", "using namespace modeling::compiled;" + CHECKED_TABLE)
    return text.replace("double cost_0(", f"double case_{number}(")


@pytest.fixture(scope="module")
def libraries(tmp_path_factory):
    """The library of each module, compiled when the first of its functions is asked."""
    directory, made = tmp_path_factory.mktemp("compiled"), {}

    def library(module: str):
        if module not in made:
            copies = {}
            for number, case in enumerate(CASES):
                if case.module == module and not case.reason:
                    copies[number] = translated(case)
            source = directory / f"{module}.cpp"
            source.write_text(
                "\n".join(checked(copy.text, copy.slots, k) for k, copy in copies.items() if copy.names[0])
            )
            path = _native.compile_library(source, [*_compiled._FLAGS, "-O0", "-DOPTIMARU_CHECK_PLACES"])
            made[module] = _native.open_library(path), copies
        return made[module]

    with pytest.MonkeyPatch.context() as patch:
        patch.setenv(_native.CACHE_VARIABLE, str(directory / "cache"))
        yield library


def questions(case: Case):
    """What a function is called with, and what its copy is."""
    draw = random.Random(1)

    def ints(values):
        return (ctypes.c_int * max(len(values), 1))(*values)

    sizes = [0, 0, 1, 1, 2, 2, 3, MEMBERS]
    for turn in range(CALLS):
        number = draw.randrange(len(case.scenarios)) if case.scenarios else 0
        scenario = case.scenarios[number : number + 1]
        unit = turn % UNITS
        members = draw.sample(range(MEMBERS), sizes[turn] if turn < len(sizes) else draw.randint(0, MEMBERS // 2))
        if case.kind == "distance":
            a, b = draw.randrange(MEMBERS), draw.randrange(MEMBERS)
            yield (a, b), (a, b)
        elif case.kind == "unit":
            members = members if case.lists else sorted(members)
            yield (unit, members, *scenario), (unit, ints(members), len(members), number)
        else:
            used = draw.randint(1, UNITS)
            values = [draw.randrange(used) for _ in range(MEMBERS)]
            if case.lists:
                lists = [[] for _ in range(UNITS)]
                for member in draw.sample(range(MEMBERS), MEMBERS):
                    lists[values[member]].append(member)
                starts = [sum(map(len, lists[:k])) for k in range(UNITS + 1)]
                yield (lists, *scenario), (ints([m for row in lists for m in row]), ints(starts), UNITS, number)
            else:
                if case.unassigned:
                    values = [None if draw.random() < 0.3 else value for value in values]
                codes = [-1 if value is None else value for value in values]
                yield (values, *scenario), (ints(codes), None, MEMBERS, number)


@pytest.mark.parametrize("case", [case for case in CASES if not case.reason], ids=str)
def test_a_copy_answers_what_the_function_answers(libraries, case):
    library, copies = libraries(case.module)
    number = CASES.index(case)
    copy = copies[number]
    assert copy.names[0], f"{copy.refused[0].message} (line {where(copy.refused[0])})"
    block = copy.data.block()
    ask = _compiled._SIGNATURES[case.kind]((f"case_{number}", library))
    library.wrong.restype = ctypes.c_int
    answered = 0
    for arguments, given in questions(case):
        shown = f"{arguments}"[:200]
        cost = _compiled._cost(case.function, arguments)
        before = library.wrong()
        value = ask(*given, block.buffer_info()[0])
        assert library.wrong() == before, f"it reads past the end of a table for {shown}"
        if not math.isfinite(value):
            assert cost is None or case.asks, f"it has no answer for {shown}, and Python has {cost}"
        elif case.close:
            assert cost is not None and _compiled._same(cost, value), shown
        else:
            assert cost == value, shown
        answered += math.isfinite(value)
    assert answered, "it never has an answer"


@pytest.mark.parametrize("case", [case for case in CASES if case.reason], ids=str)
def test_a_function_that_cannot_be_compiled_says_why_and_where(case):
    copy = translated(case)
    assert copy.names == [None], "it is compiled"
    refused = copy.refused[0]
    assert case.reason in refused.message
    assert "a fault of optimaru's" not in refused.message
    assert where(refused) == case.line


def test_the_text_depends_on_code_and_types_only():
    """So that a solve with other numbers finds the library that is there."""

    def made(weights):
        function = Function(lambda unit, members: sum(weights[i] for i in members) + weights[unit])
        return translate([function], Shape(UNITS, MEMBERS, True))

    one, other = made([1] * MEMBERS), made(list(range(MEMBERS)))
    assert one.text == other.text and one.names == ["cost_0"]
    assert made([0.5] * MEMBERS).text != one.text


def test_a_set_that_a_pyc_gives_in_another_order():
    """The function is compiled where that changes nothing, and stays in Python where it loops over the set."""

    def looked_in(unit, members):
        return len(members) in {8, 0}

    def looped_over(unit, members):
        return [x for x in {8, 0}][0]

    for function, name in (looked_in, "cost_0"), (looped_over, None):
        function.__code__ = marshal.loads(marshal.dumps(function.__code__))
        assert translate([Function(function)], Shape(UNITS, MEMBERS, True)).names == [name]


def test_every_function_of_these_modules_is_a_case():
    for name in MODULES:
        module = importlib.import_module(f"{__package__}.cost_functions.{name}")
        cased = {getattr(case.function, "__name__", None) for case in module.cases}
        for found, function in inspect.getmembers(module, inspect.isfunction):
            parameters = [*inspect.signature(function).parameters]
            if function.__module__ == module.__name__ and parameters[:2] == ["unit", "members"]:
                assert found in cased, f"{name}.{found}"
