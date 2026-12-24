"""Move libraries: moves of a caller's own in C++, built and loaded here (optimaru/moves.py).

They need a C++ compiler, which a machine that runs these tests has: it built the extensions.
"""

import copy
import ctypes
import importlib
import json
import os
import pickle
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

import optimaru
from optimaru import _api, _config, _headers, _native, moves
from optimaru._models import SolveRequest, move_libraries_of

from ._api_server import MODEL_USE_CASES
from ._build import use_case_module
from ._problems import levels_of, score_of, small_problem
from .test_api import model_of, problem_model_of

ROOT = Path(__file__).resolve().parent.parent
ANY_SOLUTION = ROOT / "tests" / "moves" / "any_solution.cpp"
KNAPSACK_MOVES = ROOT / "examples" / "moves" / "knapsack_moves.cpp"

pytestmark = pytest.mark.skipif(sys.platform == "win32", reason="move libraries are not supported on Windows yet")


@pytest.fixture(scope="module", autouse=True)
def native_cache(tmp_path_factory):
    """A cache of this run's own, so that every library is compiled once, and compiled."""
    directory = tmp_path_factory.mktemp("native")
    with pytest.MonkeyPatch.context() as patch:
        patch.setenv(_native.CACHE_VARIABLE, str(directory))
        yield directory


def any_solution(use_case: str, model: "moves._Model | None" = None) -> moves.MoveLibrary:
    """The library of tests/moves/any_solution.cpp for a solution type of `use_case`."""
    model = model or moves._MODELS[use_case][0]
    flags = ["-O0", f'-DMODEL_HEADER="{model.header}"', f"-DMODEL_SOLUTION={model.solution}"]
    return moves.build(ANY_SOLUTION, use_case=use_case, flags=flags)


def counts(library: moves.MoveLibrary) -> tuple[int, int, int]:
    """How many engines asked the library of any_solution.cpp for its moves, how often these were
    drawn, and how often they found a change to propose."""
    read = []
    for name in ("engine_count", "drawn_count", "found_count"):
        function = getattr(library.handle, name)
        function.restype = ctypes.c_long
        read.append(function())
    return tuple(read)


def with_library(config, library, *, steps=400, share=1.0):
    """`config` with one library that takes `share` of the steps, stopped by a step limit."""
    config.stop.time_limit_seconds = 60.0
    config.stop.step_limit = steps
    config.custom_moves.libraries = [library]
    config.custom_moves.library_share = share
    return config


# --- every solution type --------------------------------------------------------------------


def _problem_and_module(use_case: str, model: "moves._Model"):
    """A small compiled problem of this solution type and the module that solves it."""
    if model.solution == "st::Timetable":
        from optimaru.school_timetabling import quickstart

        from .school_timetabling.conftest import demo_problem

        return quickstart.convert_problem(demo_problem()).table, quickstart
    if use_case != "modeling":
        return small_problem(use_case), use_case_module(use_case)
    om = use_case_module("modeling")
    if model.solution == "modeling::AssignmentSolution":
        problem = om.AssignmentModel(entities=6, values=3)
        problem.constraint(lambda value, members: max(0, len(members) - 2), name="room", level="hard")
        problem.constraint(lambda value, members: sum(members) * value, name="late", level="soft")
    else:
        problem = om.ListModel(elements=6, lists=2)
        problem.constraint(lambda index, items: max(0, len(items) - 4), name="room", level="hard")
        problem.constraint(
            lambda index, items: sum(abs(a - b) for a, b in zip(items, items[1:])), name="jumps", level="soft"
        )
    return problem, om


@pytest.mark.parametrize(
    ("use_case", "model"),
    [pytest.param(name, model, id=model.solution) for name, models in moves._MODELS.items() for model in models],
)
def test_a_library_moves_every_solution_type(use_case, model):
    """The same plain move, compiled for each solution type, takes every step of a solve that checks
    the score and the move's contract at each of them; every start asks for the move itself."""
    use_case_module(use_case)
    library = any_solution(use_case, model)
    assert library.solution == model.solution
    problem, module = _problem_and_module(use_case, model)
    starts = 1 if use_case == "modeling" else 2  # Python constraints run in one start
    before = counts(library)

    solved = module.solve(
        problem,
        random_seed=1,
        parallel_solver_count=starts,
        full_assert=True,
        config=with_library(module.SolverConfig(), library),
    )

    engines, drawn, found = (now - then for now, then in zip(counts(library), before))
    assert engines >= starts and drawn >= 200 and found >= 1
    if use_case == "modeling":
        assert module.calculate_score(problem, solved) == solved.score
    else:
        compiled = solved.to_core() if hasattr(solved, "to_core") else solved
        assert levels_of(module.calculate_score(compiled)) == score_of(solved)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_library_goes_with_the_problem_as_a_model(use_case):
    """solve() of the pydantic model, which a request use case solves as a request."""
    module = use_case_module(use_case)
    library = any_solution(use_case)
    slug = use_case.replace("_", "-")
    problem = model_of(slug) if slug in MODEL_USE_CASES else problem_model_of(slug)[0]
    before = counts(library)
    module.solve(problem, random_seed=1, config=with_library(module.SolverConfig(), library))
    assert counts(library)[1] > before[1]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_library_goes_with_a_constraint_list(use_case):
    """Whose starts take another way through the bindings: each asks for the moves there too."""
    module = use_case_module(use_case)
    library = any_solution(use_case)
    picks = importlib.import_module(f"optimaru.{use_case}.constraints").get_constraints()
    before = counts(library)
    module.solve(
        small_problem(use_case),
        random_seed=1,
        parallel_solver_count=3,
        full_assert=True,
        constraints=picks,
        config=with_library(module.SolverConfig(), library),
    )
    engines, drawn, _ = (now - then for now, then in zip(counts(library), before))
    assert engines >= 3 and drawn >= 200


@pytest.mark.parametrize("use_case", ["knapsack", "vehicle_routing"])
def test_the_examples_keep_their_promises(use_case):
    module = use_case_module(use_case)
    library = moves.build(ROOT / "examples" / "moves" / f"{use_case}_moves.cpp", flags=["-O0"])
    assert library.solution == moves._MODELS[use_case][0].solution
    module.solve(small_problem(use_case), full_assert=True, config=with_library(module.SolverConfig(), library))


def test_every_use_case_has_its_solution_type():
    assert set(moves._MODELS) == {*optimaru.__all__, "modeling"}
    for use_case, models in moves._MODELS.items():
        for model in models:
            assert (ROOT / "optimaru" / use_case / "cpp" / model.header).is_file()
            namespace = model.header.partition("/")[0]
            assert model.solution.startswith(f"{namespace}::")
            assert namespace == models[0].header.partition("/")[0]


def test_the_guide_lists_every_solution_type():
    guide = (ROOT / "docs" / "move-libraries.md").read_text(encoding="utf-8")
    # "| `knapsack` | `ks::KnapsackProblem` (`<header>`, where it is not the usual one) | ... |"
    row = re.compile(r"^\| `([\w.]+)` \| `([\w:]+)`(?: \(`([\w./]+)`\))? \| .+ \|$", re.MULTILINE)
    listed = {(use_case.partition(".")[0], solution): header for use_case, solution, header in row.findall(guide)}
    assert set(listed) == {(name, model.solution) for name, models in moves._MODELS.items() for model in models}
    for (use_case, solution), header in listed.items():
        usual = f"{solution.partition('::')[0]}/model/domain.hpp"
        assert moves._Model(header or usual, solution) in moves._MODELS[use_case]


# --- the share --------------------------------------------------------------------------------


def _knapsack_library():
    use_case_module("knapsack")
    return any_solution("knapsack")


def test_a_library_takes_its_share_of_the_steps():
    knapsack = use_case_module("knapsack")
    library = _knapsack_library()
    drawn = {}
    for share in (0.0, 0.1, 0.5, 1.0):
        config = with_library(knapsack.SolverConfig(), library, steps=4000, share=share)
        config.perturbation.enabled = False  # every step draws a move
        before = counts(library)
        knapsack.solve(small_problem("knapsack"), random_seed=2, config=config)
        drawn[share] = counts(library)[1] - before[1]
    assert drawn[0.0] == 0 and drawn[1.0] == 4000
    assert 300 < drawn[0.1] < 500 and 1800 < drawn[0.5] < 2200


def test_two_libraries_divide_the_share_and_are_each_checked():
    """By the weights of their moves, one each here; and the one that breaks its contract is named."""
    knapsack = use_case_module("knapsack")
    library = _knapsack_library()
    config = with_library(knapsack.SolverConfig(), library, steps=4000)
    config.perturbation.enabled = False  # every step draws a move
    config.custom_moves.libraries = [library, moves.build(KNAPSACK_MOVES)]
    before = counts(library)
    knapsack.solve(small_problem("knapsack"), random_seed=2, config=config)
    assert 1800 < counts(library)[1] - before[1] < 2200
    failing = moves.build(FAILING, use_case="knapsack", flags=failing_flags("knapsack", 9))
    config.custom_moves.libraries = [library, failing]
    with pytest.raises(RuntimeError, match="the move writing broke its contract: it left entity 0 without a value"):
        knapsack.solve(small_problem("knapsack"), config=config)


def test_a_config_without_a_library_solves_as_if_there_were_none():
    """The share is set aside only when a library has a move, so nothing else hears of it."""
    knapsack = use_case_module("knapsack")

    def steps(share):
        seen = []
        config = knapsack.SolverConfig()
        config.stop.step_limit = 3000
        config.custom_moves.library_share = share
        problem = small_problem("knapsack")
        problem = problem.to_core() if hasattr(problem, "to_core") else problem
        knapsack.solve(problem, random_seed=5, config=config, on_new_best=lambda step, score: seen.append(step))
        return seen, problem.assignment() if hasattr(problem, "assignment") else score_of(problem)

    assert steps(0.1) == steps(1.0) == steps(0.0)


# --- the setting ------------------------------------------------------------------------------


def test_the_setting_holds_the_libraries():
    config = use_case_module("knapsack").SolverConfig()
    library = _knapsack_library()
    assert (config.custom_moves.libraries, config.custom_moves.library_share) == ((), 0.1)
    config.custom_moves.libraries = [library]
    assert config.custom_moves.libraries == (library,)
    for clone in (copy.copy(config), copy.deepcopy(config)):
        assert clone.custom_moves.libraries == (library,)
    other = use_case_module("knapsack").SolverConfig()
    other.custom_moves = config.custom_moves
    assert other.custom_moves.libraries == (library,)
    other.custom_moves.core_repack = False
    other.custom_moves = {"libraries": (), "library_share": 0.3}  # as a request's are put in: the rest stays
    assert (other.custom_moves.libraries, other.custom_moves.library_share) == ((), 0.3)
    assert other.custom_moves.core_repack is False


def test_a_config_shows_its_libraries_and_no_data_has_them():
    """They change the search as any setting does, so a config prints and compares them; they are
    this process's, so no dict of the settings has them and no JSON can name them."""
    knapsack = use_case_module("knapsack")
    config, library = knapsack.SolverConfig(), _knapsack_library()
    assert config == knapsack.SolverConfig() and "libraries=(), library_share=0.1" in repr(config)
    config.custom_moves.libraries = [library]
    assert config != knapsack.SolverConfig() and f"libraries=({library},)" in repr(config)
    assert config == copy.copy(config)
    config.custom_moves.library_share = 0.3
    assert config.to_dict() == knapsack.SolverConfig().to_dict()
    for name in ("libraries", "library_share", "move_libraries"):
        assert name not in config.custom_moves.to_dict()
        with pytest.raises(ValueError, match=f"unknown solver parameter: custom_moves.{name}"):
            _config.set_nested(config, {"custom_moves": {name: 0}})


def test_a_message_keeps_a_path_that_holds_a_setting_s_name(tmp_path):
    """The compiled field is called move_libraries, and so may a folder be."""
    knapsack = use_case_module("knapsack")
    source = tmp_path / "move_libraries" / "wrong.cpp"
    source.parent.mkdir()
    source.write_text(ANY_SOLUTION.read_text())
    model = moves._MODELS["knapsack"][0]
    flags = [*moves.compile_flags("knapsack")[:2], "-DOPTIMARU_HEADERS_ID=knapsack_0123456789abcdef", "-O0"]
    flags += [f'-DMODEL_HEADER="{model.header}"', f"-DMODEL_SOLUTION={model.solution}"]
    library = moves.load(_native.compile_library(source, flags))
    with pytest.raises(ValueError, match=re.escape(str(source))):
        knapsack.SolverConfig().custom_moves.libraries = [library]


def test_a_group_of_another_config_leaves_its_callback_there():
    """A callback is written for one use case's scores and one solve."""
    knapsack = use_case_module("knapsack")
    watched, other = knapsack.SolverConfig(run={"random_seed": 3}), knapsack.SolverConfig()
    watched.run.on_new_best = lambda step, score: None
    other.run = watched.run
    assert (other.run.random_seed, other.run.on_new_best) == (3, None)


@pytest.mark.parametrize(
    ("wrong", "error", "message"),
    [
        (lambda library: library, TypeError, "takes a list of move libraries, not MoveLibrary"),
        (lambda library: "moves.so", TypeError, "takes a list of move libraries, not str"),
        (lambda library: [library.path], TypeError, "takes what optimaru.moves.build and optimaru.moves.load return"),
        (lambda library: [library, library], ValueError, "twice"),
    ],
)
def test_the_setting_refuses_what_is_not_a_library(wrong, error, message):
    config = use_case_module("knapsack").SolverConfig()
    with pytest.raises(error, match=message):
        config.custom_moves.libraries = wrong(_knapsack_library())
    assert config.custom_moves.libraries == ()


@pytest.mark.parametrize("share", [-0.1, 1.1, float("nan"), float("inf")])
def test_the_share_is_a_part_of_the_steps(share):
    config = use_case_module("knapsack").SolverConfig()
    with pytest.raises(ValueError, match="custom_moves.library_share must be from 0 to 1"):
        config.custom_moves.library_share = share


def test_a_library_is_not_sent_to_the_api():
    knapsack = use_case_module("knapsack")
    config = with_library(knapsack.SolverConfig(), _knapsack_library())
    optimaru.use_api("om_test_key", url="http://localhost:9")  # nothing listens there
    with pytest.raises(ValueError, match="custom_moves.libraries holds compiled code.*use_local"):
        knapsack.solve(model_of("knapsack"), config=config)


def test_a_request_with_a_library_is_not_sent_to_the_api():
    routing = use_case_module("vehicle_routing")
    config = with_library(routing.SolverConfig(), any_solution("vehicle_routing"))
    optimaru.use_api("om_test_key", url="http://localhost:9")
    with pytest.raises(ValueError, match="custom_moves.libraries holds compiled code.*use_local"):
        routing.solve(problem_model_of("vehicle-routing")[0], config=config)


def test_a_request_never_shows_its_libraries():
    """They are the caller's, of this process: no field, no schema, no JSON."""
    assert not any("librar" in name for name in SolveRequest.model_fields)
    routing = use_case_module("vehicle_routing")
    request = problem_model_of("vehicle-routing")[1]
    assert move_libraries_of(request) == {}
    carried = {"libraries": (any_solution("vehicle_routing"),), "library_share": 0.5}
    request._move_libraries = carried
    assert "librar" not in request.model_dump_json() and "librar" not in str(type(request).model_json_schema())
    for copied in (pickle.loads(pickle.dumps(request)), request.model_copy(update={"random_seed": 3})):
        assert move_libraries_of(copied) == carried
    # A request that a version without the attribute pickled.
    object.__setattr__(request, "__pydantic_private__", None)
    earlier = pickle.loads(pickle.dumps(request)).model_copy(update={"time_limit_seconds": 0})
    assert move_libraries_of(earlier) == {} and routing.solve_request(earlier).routes


def test_a_request_takes_the_share_along_with_the_libraries():
    routing = use_case_module("vehicle_routing")
    library = any_solution("vehicle_routing")
    drawn = {}
    for share in (0.0, 1.0):
        config = with_library(routing.SolverConfig(), library, share=share)
        config.perturbation.enabled = False  # every step draws a move
        before = counts(library)
        routing.solve(problem_model_of("vehicle-routing")[0], config=config)
        drawn[share] = counts(library)[1] - before[1]
    assert drawn == {0.0: 0, 1.0: 400}


def test_a_library_reaches_starts_in_processes_of_their_own():
    """Employee scheduling runs a request's starts in forked processes: what the library throws there comes back."""
    employees = use_case_module("employee_scheduling")
    library = moves.build(FAILING, use_case="employee_scheduling", flags=failing_flags("employee_scheduling", 1))
    config = with_library(employees.SolverConfig(), library)
    with pytest.raises(ValueError, match="did not add its moves: no such setting"):
        employees.solve(problem_model_of("employee-scheduling")[0], parallel_solver_count=2, config=config)


# --- what goes wrong in a library ---------------------------------------------------------------

FAILING = ROOT / "tests" / "moves" / "failing.cpp"


def failing_flags(use_case: str, failure: int) -> list[str]:
    model = moves._MODELS[use_case][0]
    header = f'-DMODEL_HEADER="{model.header}"'
    return ["-O0", header, f"-DMODEL_SOLUTION={model.solution}", f"-DFAILURE={failure}"]


@pytest.mark.parametrize(
    ("failure", "error", "message"),
    [
        (1, ValueError, "the move library .*failing.cpp did not add its moves: no such setting"),
        (2, RuntimeError, "the move library .*failing.cpp did not add its moves: out of luck"),
        (3, ValueError, "the move library .*failing.cpp did not add its moves: add_move_operator needs a move"),
        (4, ValueError, "failing.cpp did not add its moves: the weight of the move failing must be a finite number"),
        (5, RuntimeError, "the move failing broke its contract: it proposed entity 0 twice"),
        (6, RuntimeError, "the move failing broke its contract: it proposed entity -1 of"),
        (7, RuntimeError, "a move gave up"),
        (8, RuntimeError, r"the move writing broke its contract: it wrote value 2 of 2 \(numbered from 0\)"),
        (9, RuntimeError, "the move writing broke its contract: it left entity 0 without a value"),
    ],
)
@pytest.mark.parametrize("starts", [1, 2])
def test_what_a_library_does_wrong_ends_the_solve_with_its_reason(failure, error, message, starts):
    """Also without full_assert: what a library proposes and writes is checked in every step, and
    the whole of a move's contract in its first ones."""
    knapsack = use_case_module("knapsack")
    library = moves.build(FAILING, use_case="knapsack", flags=failing_flags("knapsack", failure))
    config = with_library(knapsack.SolverConfig(), library)
    for full_assert in (False, True):
        with pytest.raises(error, match=message):
            knapsack.solve(
                small_problem("knapsack"), full_assert=full_assert, parallel_solver_count=starts, config=config
            )


# --- building -----------------------------------------------------------------------------------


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


def tiny_library(directory: Path, name: str = "tiny", body: str = "return 42;") -> Path:
    """A source with one exported function, answer(): no move library, and quick to compile."""
    source = directory / f"{name}.cpp"
    source.write_text(f'extern "C" __attribute__((visibility("default"))) int answer() {{ {body} }}\n')
    return source


def test_a_library_is_compiled_only_when_something_changed(tmp_path, compiler_runs):
    use_case_module("knapsack")
    source = tmp_path / "mine.cpp"
    (tmp_path / "size.hpp").write_text("inline constexpr int kSize = 1;\n")
    text = f'#include "size.hpp"\n{KNAPSACK_MOVES.read_text()}'
    source.write_text(text)
    first = moves.build(source, flags=["-O0"])
    assert len(compiler_runs) == 1
    assert moves.build(source, flags=["-O0"]) is first
    assert len(compiler_runs) == 1
    changes = ["source", "header", "lines", "flag"]
    for change in changes:
        if change == "source":
            source.write_text(text.replace('"put_in_bundle"', '"put_in"'))
        elif change == "header":
            (tmp_path / "size.hpp").write_text("inline constexpr int kSize = 2;\n")
        elif change == "lines":  # a debugger shows them, and __LINE__ says them
            source.write_text(f"// one more\n{source.read_text()}")
        assert moves.build(source, flags=["-O1" if change == "flag" else "-O0"]) is not first
        assert len(compiler_runs) == 2 + changes.index(change)


def test_a_library_can_be_linked_with_another(tmp_path, compiler_runs):
    """A static library among the flags: it stands behind the source, where every linker looks for what the
    source needs, and another content of it is another build."""
    source = tiny_library(tmp_path, body="extern int given(); return given();")
    archive = tmp_path / "libgiven.a"

    def answer(value):
        given = tmp_path / "given.cpp"
        given.write_text(f'extern "C" int given() {{ return {value}; }}\n')
        subprocess.run(["c++", "-fPIC", "-c", "-o", str(tmp_path / "given.o"), str(given)], check=True)
        archive.unlink(missing_ok=True)
        subprocess.run(["ar", "rcs", str(archive), str(tmp_path / "given.o")], check=True)
        return _native.open_library(_native.compile_library(source, [str(archive), "-Werror"])).answer()

    assert (answer(7), answer(8), len(compiler_runs)) == (7, 8, 2)


def test_processes_that_build_the_same_source_at_once_all_get_it(tmp_path):
    """None of them replaces a file that another has loaded already."""
    source = tiny_library(tmp_path)
    script = (
        "import sys\n"
        "from pathlib import Path\n"
        "from optimaru import _native\n"
        "for _ in range(2):\n"
        "    library = _native.compile_library(Path(sys.argv[1]), [])\n"
        "    assert _native.open_library(library).answer() == 42\n"
        "print(library)\n"
    )
    environment = os.environ | {_native.CACHE_VARIABLE: str(tmp_path / "cache")}
    command = [sys.executable, "-c", script, str(source)]
    processes = [subprocess.Popen(command, env=environment, stdout=subprocess.PIPE, text=True) for _ in range(4)]
    printed = {process.communicate()[0] for process in processes}
    assert [process.returncode for process in processes] == [0] * 4 and len(printed) == 1


#: clang writes the second one into the preprocessor's output byte by byte.
FOLDERS = pytest.mark.parametrize("folder", ['a "plain" one', "caf\u00e9"])


@FOLDERS
def test_the_headers_can_be_in_any_directory(tmp_path, folder):
    headers = tmp_path / folder
    (headers / "mine").mkdir(parents=True)
    (headers / "mine" / "answer.hpp").write_text("inline constexpr int kAnswer = 42;\n")
    source = tiny_library(tmp_path, body="return kAnswer;")
    source.write_text(f'#include "mine/answer.hpp"\n{source.read_text()}')
    library = _native.compile_library(source, [f"-I{headers}"], headers=[headers])
    assert _native.open_library(library).answer() == 42


def test_a_source_does_not_have_to_be_utf8(tmp_path):
    """Two that differ in one byte are two libraries, also where that byte is no UTF-8."""
    answers = []
    for byte in (0xE8, 0xE9):
        source = tiny_library(tmp_path, body='return static_cast<unsigned char>("?"[0]);')
        source.write_bytes(source.read_bytes().replace(b"?", bytes([byte])))
        answers.append(_native.open_library(_native.compile_library(source, [])).answer())
    assert answers == [0xE8, 0xE9]


@FOLDERS
def test_other_copies_of_the_headers_are_refused(tmp_path, folder):
    """The library would claim the installed headers and be laid out by the copy."""
    use_case_module("knapsack")
    source = tmp_path / folder / "mine.cpp"
    model = moves._include_directories("knapsack")[1] / "ks" / "model"
    copy_of_model = tmp_path / folder / "ks" / "model"
    shutil.copytree(model, copy_of_model)
    source.write_text(KNAPSACK_MOVES.read_text())
    with pytest.raises(ValueError, match="the source includes .*ks/model/domain.hpp in place of .*ks/model/domain.hpp"):
        moves.build(source)
    # Angle brackets do not look beside the source.
    source.write_text(source.read_text().replace('"ks/model/domain.hpp"', "<ks/model/domain.hpp>"))
    assert moves.build(source, flags=["-O0"]).solution == "ks::KnapsackProblem"


def test_the_use_case_is_read_from_the_model_header(tmp_path):
    use_case_module("knapsack")
    source = tmp_path / "mine.cpp"
    source.write_text("int nothing;\n")
    with pytest.raises(
        ValueError, match='includes no use case\'s model header, such as #include "ks/model/domain.hpp"'
    ):
        moves.build(source)
    left_out = '//* #include "vrp/model/domain.hpp"\n/*\n#include "alb/model/domain.hpp"\n*/\n'
    source.write_text(f'{left_out}#include "ks/model/domain.hpp"  /* the model */\n')
    assert moves._use_case_of(source) == "knapsack"
    source.write_text('#include "ks/model/domain.hpp"\n#include <vrp/model/domain.hpp>\n')
    with pytest.raises(ValueError, match="headers of knapsack and vehicle_routing: say which one with use_case="):
        moves.build(source)
    with pytest.raises(ValueError, match="no use case 'backpack'; there are assembly_line_balancing, "):
        moves.build(source, use_case="backpack")
    with pytest.raises(FileNotFoundError):
        moves.build(tmp_path / "missing.cpp")


def test_a_source_the_compiler_refuses(tmp_path):
    use_case_module("knapsack")
    source = tmp_path / "wrong.cpp"
    source.write_text('#include "ks/model/domain.hpp"\nint wrong = nothing_of_that_name;\n')
    with pytest.raises(moves.CompileError, match="wrong.cpp does not compile:\n.*nothing_of_that_name") as refused:
        moves.build(source)
    assert "wrong.cpp:2" in refused.value.output and str(source) in refused.value.command


def test_a_library_needs_a_compiler(tmp_path, monkeypatch):
    use_case_module("knapsack")
    with pytest.raises(moves.CompilerNotFoundError, match=r"no C\+\+ compiler 'no-such-compiler' on this machine"):
        moves.build(KNAPSACK_MOVES, compiler="no-such-compiler")
    monkeypatch.setenv("CXX", "another-one -v")
    with pytest.raises(moves.CompilerNotFoundError, match="'another-one -v'.*xcode-select.*g\\+\\+ or clang"):
        moves.build(KNAPSACK_MOVES)
    # macOS has one from the start that only asks for the developer tools.
    stub = tmp_path / "c++"
    stub.write_text("#!/bin/sh\necho no developer tools were found >&2\nexit 1\n")
    stub.chmod(0o755)
    with pytest.raises(
        moves.CompilerNotFoundError, match=r"on this machine \(no developer tools were found\): install"
    ):
        moves.build(KNAPSACK_MOVES, compiler=str(stub))


def test_windows_is_refused_and_not_tried(monkeypatch):
    use_case_module("knapsack")
    library = _knapsack_library()
    monkeypatch.setattr(sys, "platform", "win32")
    for attempt in (lambda: moves.build(KNAPSACK_MOVES), lambda: moves.load(library.path)):
        with pytest.raises(NotImplementedError, match="not supported on Windows yet"):
            attempt()


def test_an_install_without_headers_is_refused_before_anything_is_compiled(tmp_path, monkeypatch):
    """The prebuilt wheel for musl Linux has none (setup.py, SHIPS_HEADERS)."""
    use_case_module("knapsack")
    monkeypatch.setattr(moves, "__file__", str(tmp_path / "optimaru" / "moves.py"))
    for attempt in (
        lambda: moves.build(KNAPSACK_MOVES, compiler="no-compiler"),
        lambda: moves.compile_flags("knapsack"),
    ):
        with pytest.raises(NotImplementedError, match="Install optimaru from source"):
            attempt()


def test_an_output_is_a_library_to_ship(tmp_path):
    use_case_module("knapsack")
    output = tmp_path / "shipped" / "knapsack.moves"
    library = moves.build(KNAPSACK_MOVES, output=output, flags=["-O0"])
    assert list(output.parent.iterdir()) == [output]
    assert moves.load(output) is library and moves.load(str(output)) is library  # known by its content
    # Another process has only the file.
    script = (
        "import sys\n"
        "from optimaru import knapsack, moves\n"
        "library = moves.load(sys.argv[1])\n"
        "config = knapsack.SolverConfig()\n"
        "config.custom_moves.libraries = [library]\n"
        "print(library.solution)\n"
    )
    ran = subprocess.run([sys.executable, "-c", script, str(output)], capture_output=True, text=True, check=True)
    assert ran.stdout.strip() == "ks::KnapsackProblem"
    # Edited and built again to the same place, in one session.
    changed = moves.build(KNAPSACK_MOVES, output=output, flags=["-O1"])
    assert changed is not library and moves.load(output) is changed


def test_a_file_that_replaced_a_loaded_one_is_refused(tmp_path):
    """The loader knows a library by its path, and would go on with the first without a word."""
    first = _native.compile_library(tiny_library(tmp_path, "first", "return 1;"), [])
    second = _native.compile_library(tiny_library(tmp_path, "second", "return 2;"), [])
    place = tmp_path / "answers.so"
    shutil.copyfile(first, place)
    assert _native.open_library(place).answer() == 1
    place.unlink()
    shutil.copyfile(second, place)
    with pytest.raises(RuntimeError, match="answers.so is not the library this process loaded from there"):
        _native.open_library(place)
    assert _native.open_library(second).answer() == 2 and _native.open_library(place).answer() == 2


def test_a_build_system_of_its_own(tmp_path):
    """compile_flags() is all a build needs beside a shared library."""
    knapsack = use_case_module("knapsack")
    built = tmp_path / "own.so"
    command = ["c++", "-std=c++17", "-shared", "-fPIC"]
    subprocess.run([*command, *moves.compile_flags("knapsack"), "-o", str(built), str(KNAPSACK_MOVES)], check=True)
    library = moves.load(built)
    assert knapsack.solve(small_problem("knapsack"), config=with_library(knapsack.SolverConfig(), library))


def test_the_cache_is_this_user_s_alone(tmp_path, monkeypatch):
    source = tiny_library(tmp_path)
    cache = tmp_path / "cache"
    monkeypatch.setenv(_native.CACHE_VARIABLE, str(cache))
    library = _native.compile_library(source, [])
    assert library.parent.parent == cache.resolve() and cache.stat().st_mode & 0o777 == 0o700
    assert list(cache.resolve().rglob("*")) == [library.parent, library]  # nothing else is left there
    shared = tmp_path / "shared"
    shared.mkdir()
    monkeypatch.setenv(_native.CACHE_VARIABLE, str(shared))
    for mode in (0o777, 0o770, 0o702):
        shared.chmod(mode)
        with pytest.raises(PermissionError, match="can be written by others"):
            _native.compile_library(source, [])
    monkeypatch.setenv(_native.CACHE_VARIABLE, str(source / "under a file"))
    with pytest.raises(OSError, match=r"no place to keep a compiled library .*: name a directory in \$OPTIMARU_NATIVE"):
        _native.compile_library(source, [])


def test_an_entry_of_the_cache_that_lost_its_library_is_filled_again(tmp_path):
    source = tiny_library(tmp_path)
    library = _native.compile_library(source, [])
    for beside in ([], ["a file of the system's"]):
        library.unlink()
        for name in beside:
            (library.parent / name).touch()
        assert _native.compile_library(source, []) == library and library.is_file()


# --- loading --------------------------------------------------------------------------------------


def test_load_refuses_what_is_not_a_move_library(tmp_path):
    knapsack = use_case_module("knapsack")
    with pytest.raises(FileNotFoundError):
        moves.load(tmp_path / "missing.so")
    with pytest.raises(FileNotFoundError, match=re.escape(str(Path.home()))):
        moves.load("~/no such library.so")
    with pytest.raises(ValueError, match="knapsack_moves.cpp is C\\+\\+ source: optimaru.moves.build compiles it"):
        moves.load(KNAPSACK_MOVES)
    with pytest.raises(ValueError, match="MOVES.CPP is C\\+\\+ source"):
        moves.load("MOVES.CPP")
    text = tmp_path / "text.so"
    text.write_text("not a library")
    with pytest.raises(OSError):
        moves.load(text)
    with pytest.raises(ValueError, match="is not a move library: its source has no OPTIMARU_MOVE_LIBRARY"):
        moves.load(knapsack._core.__file__)


@pytest.mark.parametrize(
    ("said", "hint"),
    [
        ("/lib/libstdc++.so.6: version `GLIBCXX_3.4.32' not found (required by a.so)", "older C\\+\\+ runtime"),
        ("a.so: failed to map segment from shared object", "no program may run from that file system"),
        ("a.so: undefined symbol: nothing", "undefined symbol: nothing$"),
    ],
)
def test_what_the_loader_says_comes_with_what_helps(tmp_path, monkeypatch, said, hint):
    def refuse(path):
        raise OSError(said)

    monkeypatch.setattr(_native.ctypes, "CDLL", refuse)
    library = tmp_path / "a.so"
    library.write_bytes(b"")
    with pytest.raises(OSError, match=hint):
        moves.load(library)


def test_a_library_is_one_object_whatever_becomes_of_its_file(tmp_path, compiler_runs):
    use_case_module("knapsack")
    source = shutil.copy(KNAPSACK_MOVES, tmp_path)  # another file, so that no other test has loaded the same library
    library = moves.build(source, flags=["-O0"])
    assert repr(library) == f"<MoveLibrary {library.path} for ks::KnapsackProblem>"
    assert moves.load(library.path) is library
    shutil.rmtree(library.path.parent)
    assert copy.copy(library) is copy.deepcopy(library) is pickle.loads(pickle.dumps(library)) is library
    # Compiled again, to a file that need not be the same to the byte.
    assert moves.build(source, flags=["-O0"]) is library and len(compiler_runs) == 2


def test_a_library_of_another_use_case_or_version_is_refused():
    knapsack = use_case_module("knapsack")
    use_case_module("vehicle_routing")
    config = knapsack.SolverConfig()
    with pytest.raises(ValueError, match="its moves are for vehicle_routing and this is knapsack"):
        config.custom_moves.libraries = [any_solution("vehicle_routing")]
    flags = [flag for flag in moves.compile_flags("knapsack") if "HEADERS_ID" not in flag]
    path = _native.compile_library(KNAPSACK_MOVES, [*flags, "-DOPTIMARU_HEADERS_ID=knapsack_0123456789abcdef"])
    with pytest.raises(
        ValueError, match="built as .*knapsack_0123456789abcdef.*: build it again for this installation"
    ):
        config.custom_moves.libraries = [moves.load(path)]
    assert config.custom_moves.libraries == ()


def test_the_moves_of_a_mode_are_refused_in_the_other():
    """School timetabling has two solution types behind one set of headers: the solve tells them apart."""
    timetabling = use_case_module("school_timetabling")
    quickstart = any_solution("school_timetabling", moves._MODELS["school_timetabling"][1])
    config = with_library(timetabling.SolverConfig(), quickstart)
    with pytest.raises(ValueError, match="st::Timetable.*this solve searches a st::canon::Timetable"):
        timetabling.solve(small_problem("school_timetabling"), config=config)


# --- the two sides of the interface -----------------------------------------------------------------


def test_the_descriptor_is_read_as_the_engine_writes_it():
    header = (ROOT / "core" / "optimaru" / "move" / "custom" / "move_library.hpp").read_text(encoding="utf-8")
    magic = re.search(r"kMoveLibraryMagic = (\w+);", header).group(1)
    version = re.search(r"kMoveLibraryVersion = (\w+);", header).group(1)
    assert (int(magic, 16), int(version)) == (moves._MAGIC, moves._VERSION)
    fields = re.search(r"struct MoveLibrary \{\n(.*?)\n\};", header, re.DOTALL).group(1)
    names = re.findall(r"^    (?:std::uint32_t|const char\*) (\w+);", fields, re.MULTILINE)
    assert names[: len(moves._Descriptor._fields_)] == [name for name, _ in moves._Descriptor._fields_]


def test_the_id_of_the_headers_follows_their_content(tmp_path):
    for place in ("a", "b"):
        (tmp_path / place / "sub").mkdir(parents=True)
        (tmp_path / place / "one.hpp").write_text("1")
        (tmp_path / place / "sub" / "two.hpp").write_text("2")
        (tmp_path / place / "notes.txt").write_text(place)
    ids = {_headers.headers_id("ks", [tmp_path / place]) for place in ("a", "b")}
    assert len(ids) == 1 and re.fullmatch(r"ks_[0-9a-f]{16}", next(iter(ids)))
    (tmp_path / "a" / ".#one.hpp").symlink_to(tmp_path / "nowhere")  # an editor's lock on a header
    for directory in ("ext", "python", "testing"):
        (tmp_path / "a" / directory).mkdir()
        (tmp_path / "a" / directory / "moves.hpp").write_text("no library's, so no wheel carries it")
    assert _headers.headers_id("ks", [tmp_path / "a"]) in ids
    (tmp_path / "b" / "sub" / "two.hpp").write_text("3")
    assert _headers.headers_id("ks", [tmp_path / "b"]) not in ids
    (tmp_path / "a" / "sub" / "two.hpp").rename(tmp_path / "a" / "two.hpp")
    assert _headers.headers_id("ks", [tmp_path / "a"]) not in ids


def test_a_wheel_carries_every_header_a_library_includes():
    """The engine's and the models' (setup.py), and they include no other header of this repository."""
    patterns = re.search(r"^MODEL_HEADERS = (\[.*\])$", (ROOT / "setup.py").read_text(encoding="utf-8"), re.MULTILINE)
    models = {
        header for pattern in json.loads(patterns.group(1)) for header in (ROOT / "optimaru").glob(f"*/{pattern}")
    }
    engine = set(_headers.headers(ROOT / "core"))
    for use_case, kinds in moves._MODELS.items():
        cpp = ROOT / "optimaru" / use_case / "cpp"
        in_the_id = set(_headers.headers((cpp / kinds[0].header).parent))
        assert in_the_id <= models
        included = {ROOT / "core" / "optimaru" / "move" / "custom" / "move_library.hpp"}
        included |= {cpp / kind.header for kind in kinds}
        unread = list(included)
        while unread:
            text = unread.pop().read_text(encoding="utf-8")
            for name in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.MULTILINE):
                found = {base / name for base in (ROOT / "core", cpp) if (base / name).is_file()} - included
                included |= found
                unread += found
        assert included <= engine | in_the_id


def test_headers_that_changed_since_the_build_are_refused(monkeypatch):
    use_case_module("knapsack")
    monkeypatch.setattr(moves, "headers_id", lambda name, roots: f"{name}_0123456789abcdef")
    with pytest.raises(RuntimeError, match="are not the ones optimaru.knapsack was built from"):
        moves.compile_flags("knapsack")


@pytest.mark.parametrize("use_case", ["knapsack", "vehicle_routing"])
def test_the_settings_of_this_process_stay_out_of_data(use_case):
    config = use_case_module(use_case).SolverConfig(custom_moves={"library_share": 0.5})
    data = config.to_dict()
    named = {f"{group}.{name}" for group, settings in data.items() for name in settings}
    every = {f"{group}.{name}" for group in config.GROUPS for name in dir(getattr(config, group))}
    assert every - named == _config.LOCAL_SETTINGS
    assert ("custom_moves" in data) == (use_case == "knapsack")  # vehicle routing has no other custom move
    assert _api._config_json(config) == {}  # the share says nothing without a library
